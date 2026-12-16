#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "combat_data.h"
#include "../../common/member4_radar.h"
#include "../game_state.h"
#include "combat.h"
#include "economy.h"
#include "../net_helpers.h"

#define QUESTION_LIMIT 32
#define BANK_FILE_LIMIT 16384

typedef struct {
    char prompt[MEMBER4_PROMPT_CAPACITY];
    char choices[MEMBER4_CHOICE_COUNT][MEMBER4_CHOICE_CAPACITY];
    int answer;
} CastleQuestion;

static const CombatItem combat_items[ITEM_COUNT] = {
    [ITEM_FENCE]       = {"fence",        200,    0},
    [ITEM_WOOD_WALL]   = {"wood_wall",   1000,    0},
    [ITEM_STONE_WALL]  = {"stone_wall",  3000,    0},
    [ITEM_LEGEND_WALL] = {"legend_wall", 8000,    0},
    [ITEM_BALLISTA]    = {"ballista",        0, 1000},
    [ITEM_CATAPULT]    = {"catapult",        0, 3000},
    [ITEM_CANNON]      = {"cannon",          0, 8000},
};

/* The bank becomes immutable at startup. TV4 keeps the match-dependent
 * cursor and revisions under state_mutex alongside the shared Castle array. */
static CastleQuestion question_bank[QUESTION_LIMIT];
static int question_count;
static int next_question;
static uint64_t last_revision;


const CombatItem *member4_combat_item(ItemId item) {
    if ((unsigned int)item >= ITEM_COUNT) return NULL;
    return &combat_items[item];
}

/* Check the range before the conversion: cJSON saturates valueint and accepts
 * fractional numbers, so valueint alone cannot validate a wire integer. */
static bool integer_in_range(const cJSON *value, int minimum, int maximum) {
    if (!cJSON_IsNumber(value)) return false;
    double number = value->valuedouble;
    return number >= minimum && number <= maximum && number == (int)number;
}

static bool copy_question_text(const cJSON *value, char *out, size_t capacity) {
    const char *text = cJSON_GetStringValue(value);
    if (!text || strlen(text) >= capacity || text[strspn(text, " ")] == '\0') {
        return false;
    }
    /* Keep prompts and choices printable by the client's default ASCII font. */
    for (const unsigned char *byte = (const unsigned char *)text; *byte; ++byte) {
        if (*byte < ' ' || *byte > '~') return false;
    }
    strcpy(out, text);
    return true;
}

static bool read_question(const cJSON *entry, CastleQuestion *question) {
    const cJSON *choices = cJSON_GetObjectItemCaseSensitive(entry, "choices");
    const cJSON *answer = cJSON_GetObjectItemCaseSensitive(entry, "answer");
    if (!cJSON_IsObject(entry) ||
        !copy_question_text(cJSON_GetObjectItemCaseSensitive(entry, "prompt"),
                            question->prompt, sizeof(question->prompt)) ||
        !cJSON_IsArray(choices) || cJSON_GetArraySize(choices) != MEMBER4_CHOICE_COUNT ||
        !integer_in_range(answer, 0, MEMBER4_CHOICE_COUNT - 1)) {
        return false;
    }

    for (int i = 0; i < MEMBER4_CHOICE_COUNT; ++i) {
        if (!copy_question_text(cJSON_GetArrayItem(choices, i),
                                question->choices[i], sizeof(question->choices[i]))) {
            return false;
        }
        for (int previous = 0; previous < i; ++previous) {
            if (strcmp(question->choices[i], question->choices[previous]) == 0) return false;
        }
    }
    question->answer = answer->valueint;
    return true;
}

bool member4_load_questions(const char *path) {
    FILE *file = fopen(path, "rb");
    if (!file) return false;

    char input[BANK_FILE_LIMIT + 1];
    size_t size = fread(input, 1, sizeof(input), file);
    bool complete = feof(file) && !ferror(file) && size < sizeof(input);
    fclose(file);
    if (!complete || memchr(input, '\0', size)) return false;
    input[size] = '\0';

    cJSON *root = cJSON_ParseWithLengthOpts(input, size + 1, NULL, true);
    const cJSON *entries = cJSON_GetObjectItemCaseSensitive(root, "castles");
    int count = cJSON_GetArraySize(entries);
    bool valid = cJSON_IsArray(entries) && count >= 2 && count <= QUESTION_LIMIT;
    CastleQuestion pending[QUESTION_LIMIT] = {0};
    for (int i = 0; valid && i < count; ++i) {
        valid = read_question(cJSON_GetArrayItem(entries, i), &pending[i]);
        for (int previous = 0; valid && previous < i; ++previous) {
            /* Distinct prompts let capture rotate to a genuinely new question. */
            valid = strcmp(pending[i].prompt, pending[previous].prompt) != 0;
        }
    }
    cJSON_Delete(root);
    if (!valid) return false;

    /* Commit the bank only after validating every entry. Start performs no I/O
     * or allocations while TV3 holds the match lock. */
    memcpy(question_bank, pending, (size_t)count * sizeof(*pending));
    question_count = count;
    next_question = 0;
    return true;
}

void combat_prepare_castles(Castle castles[CASTLE_COUNT]) {
    /* TV3 has already taken state_mutex and reset the castles. Reset the
     * TV4 fields in the same critical section before the match becomes visible. */
    if (!castles) return;
    bool ready = question_count >= 2 && last_revision <= MEMBER4_MAX_REVISION - CASTLE_COUNT;
    for (int i = 0; i < CASTLE_COUNT; ++i) {
        castles[i] = (Castle){
            .castle_id = i + 1,
            .owner_team_id = -1,
            .active_question_id = -1,
            .gold_owner_id = -1,
        };
        if (ready) {
            /* Rotate through the preloaded bank across castles and matches. */
            castles[i].active_question_id = next_question;
            next_question = (next_question + 1) % question_count;
            castles[i].revision = ++last_revision;
        }
    }
}

static bool on_roster(const Team *team, const ClientSession *session) {
    if (!team || !session->username[0]) return false;
    for (int i = 0; i < team->member_count; ++i) {
        if (strcmp(team->members[i], session->username) == 0) return true;
    }
    return false;
}

static const char *team_label(int team_id, char fallback[16]) {
    const Team *team = game_state_find_team(team_id);
    if (team && team->team_name[0]) return team->team_name;
    snprintf(fallback, 16, "#%d", team_id);
    return fallback;
}

/* Snapshot only includes public fields. Push order is oldest to newest in
 * Castle.def_layers, so walk backward to publish the outside wall first. */
static bool write_snapshot(cJSON *snapshot, const Castle *castle, uint64_t revision) {
    const Team *owner = game_state_find_team(castle->owner_team_id);

    cJSON *layers = cJSON_AddArrayToObject(snapshot, "def_layers");
    if (!layers || !cJSON_AddNumberToObject(snapshot, "castle_id", castle->castle_id) ||
        !cJSON_AddNumberToObject(snapshot, "owner_team_id", castle->owner_team_id) ||
        !cJSON_AddStringToObject(snapshot, "owner_name", owner ? owner->team_name : "") ||
        !cJSON_AddNumberToObject(snapshot, "def_total", castle->def_total) ||
        !cJSON_AddNumberToObject(snapshot, "def_layer_count", castle->def_layer_count) ||
        !cJSON_AddBoolToObject(snapshot, "question_open", castle->def_layer_count == 0) ||
        !cJSON_AddNumberToObject(snapshot, "revision", (double)revision)) {
        return false;
    }

    for (int i = castle->def_layer_count - 1; i >= 0; --i) {
        const DefLayer *source = &castle->def_layers[i];
        cJSON *layer = cJSON_CreateObject();
        if (!layer || !cJSON_AddItemToArray(layers, layer)) {
            cJSON_Delete(layer);
            return false;
        }
        if (!cJSON_AddStringToObject(layer, "item", source->item_name) ||
            !cJSON_AddNumberToObject(layer, "def", source->def_value)) {
            return false;
        }
    }
    return true;
}

typedef struct {
    int status;
    const char *reason;
    const char *message;
} CastleError;

/* Match and roster checks share the same lock as stock and castle mutations.
 * The team pointer may only be used before releasing that lock. */
static Team *participating_team(const ClientSession *session, Lobby **lobby,
                                CastleError *error, const char *join_message) {
    *lobby = session ? game_state_find_lobby(session->lobby_id) : NULL;
    if (!*lobby || !(*lobby)->is_running) {
        *error = (CastleError){STATUS_BAD_REQUEST, "MATCH_NOT_RUNNING", "The match is not running."};
    } else if (time(NULL) >= (*lobby)->end_time) {
        *error = (CastleError){STATUS_BAD_REQUEST, "MATCH_ENDED", "The match has ended."};
    } else if (!session || session->state != STATE_IN_GAME) {
        *error = (CastleError){STATUS_FORBIDDEN, "PLAYER_NOT_IN_GAME", join_message};
    } else {
        Team *team = game_state_find_team(session->team_id);
        if (team && team->lobby_id == (*lobby)->lobby_id && on_roster(team, session)) return team;
        *error = (CastleError){STATUS_FORBIDDEN, "NOT_TEAM_MEMBER", "You are not on a participating team."};
    }
    return NULL;
}

static void castle_error(ClientSession *session, int status, const char *message,
                         const char *reason, const char *field) {
    cJSON *data = field ? cJSON_CreateObject() : NULL;
    if (data && !cJSON_AddStringToObject(data, "field", field)) {
        cJSON_Delete(data);
        data = NULL;
    }
    /* The network helper consumes the payload, even if sending fails. */
    send_error(session, status, reason, message, data);
}

void handle_get_castle_info(ClientSession *session, cJSON *data) {
    const cJSON *id = cJSON_GetObjectItemCaseSensitive(data, "castle_id");
    if (!cJSON_IsObject(data) || (id && !integer_in_range(id, 1, CASTLE_COUNT))) {
        castle_error(session, STATUS_BAD_REQUEST, "Invalid castle radar request.",
                     "INVALID_FIELD", cJSON_IsObject(data) ? "castle_id" : "data");
        return;
    }

    int first = id ? id->valueint - 1 : 0;
    int limit = id ? first + 1 : CASTLE_COUNT;
    CastleError error = {0};
    cJSON *payload = NULL;

    pthread_mutex_lock(&g_game_state.state_mutex);
    Lobby *lobby;
    if (participating_team(session, &lobby, &error, "Join the match to view the castle radar.")) {
        payload = cJSON_CreateObject();
        cJSON *castles = payload ? cJSON_AddArrayToObject(payload, "castles") : NULL;
        for (int i = first; castles && i < limit; ++i) {
            const Castle *castle = &lobby->castles[i];
            if (castle->revision == 0 || castle->active_question_id < 0 ||
                castle->active_question_id >= question_count) {
                error = (CastleError){STATUS_ERROR, "CASTLE_UNAVAILABLE", "The castle question bank is not ready."};
                castles = NULL;
            } else {
                cJSON *snapshot = cJSON_CreateObject();
                if (!snapshot || !cJSON_AddItemToArray(castles, snapshot)) {
                    cJSON_Delete(snapshot);
                    castles = NULL;
                } else if (castle->def_layer_count < 0 || castle->def_layer_count > MAX_DEF_LAYERS ||
                           !write_snapshot(snapshot, castle, castle->revision)) {
                    castles = NULL;
                }
            }
        }
        if (!castles && !error.status) {
            error = (CastleError){STATUS_ERROR, "INTERNAL_ERROR", "Could not build the castle snapshot."};
        }
    }
    pthread_mutex_unlock(&g_game_state.state_mutex);

    /* At this point the response owns copied fields, never pointers to state.
     * Sending after unlocking keeps socket work out of the game lock. */
    if (!error.status) {
        send_response(session, STATUS_OK, "Castle information ready.", payload);
    } else {
        cJSON_Delete(payload);
        castle_error(session, error.status, error.message, error.reason, NULL);
    }
}

static ItemId mutation_item_id(const char *name, bool attack) {
    if (name) {
        for (int i = 0; i < ITEM_COUNT; ++i) {
            const CombatItem *item = &combat_items[i];
            if ((attack ? item->attack : item->defense) > 0 && strcmp(item->name, name) == 0) {
                return (ItemId)i;
            }
        }
    }
    return ITEM_COUNT;
}

/* Both mutations address a specific revision and validate wire fields in the
 * same order. Resolve the item category before it can index a team's stock. */
static const char *read_mutation(cJSON *data, bool attack, int *index, ItemId *item, uint64_t *revision) {
    const cJSON *id = cJSON_GetObjectItemCaseSensitive(data, "castle_id");
    const cJSON *number = cJSON_GetObjectItemCaseSensitive(data, "expected_revision");
    double expected = cJSON_GetNumberValue(number);
    if (!cJSON_IsObject(data)) return "data";
    if (!integer_in_range(id, 1, CASTLE_COUNT)) return "castle_id";
    *item = mutation_item_id(cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(data, "item")), attack);
    if (*item == ITEM_COUNT) return "item";
    if (!(expected >= 1 && expected <= MEMBER4_MAX_REVISION) || expected != (uint64_t)expected) {
        return "expected_revision";
    }
    *index = id->valueint - 1;
    *revision = (uint64_t)expected;
    return NULL;
}

/* Both payloads own independent copies of the public snapshot. Stock is
 * private, and the optional destroyed layer is only part of the attack reply. */
static bool write_mutation_payloads(cJSON *reply, cJSON *event, const Castle *castle, uint64_t revision,
                                    int remaining, const char *action, int actor, const char *item,
                                    const DefLayer *destroyed, const char *message) {
    if (!reply || !event ||
        !write_snapshot(cJSON_AddObjectToObject(reply, "castle"), castle, revision) ||
        !cJSON_AddStringToObject(reply, "item", item) ||
        !cJSON_AddNumberToObject(reply, "stock_remaining", remaining) ||
        !cJSON_AddStringToObject(event, "action", action) ||
        !cJSON_AddNumberToObject(event, "actor_team_id", actor) ||
        !cJSON_AddStringToObject(event, "item", item) ||
        !cJSON_AddStringToObject(event, "msg", message) ||
        !write_snapshot(cJSON_AddObjectToObject(event, "castle"), castle, revision)) {
        return false;
    }
    if (!destroyed) return true;
    cJSON *layer = cJSON_AddObjectToObject(reply, "destroyed_layer");
    return layer && cJSON_AddStringToObject(layer, "item", destroyed->item_name) &&
           cJSON_AddNumberToObject(layer, "def", destroyed->def_value);
}

static void send_castle_update(ClientSession *session, int lobby_id, const char *event_name,
                               cJSON *reply, cJSON *event) {
    const char *message = cJSON_GetStringValue(cJSON_GetObjectItem(event, "msg"));
    send_response(session, STATUS_OK, message, reply);
    broadcast_to_lobby(lobby_id, event_name, event);
}

void handle_equip_defense(ClientSession *session, cJSON *data) {
    int index;
    ItemId item;
    uint64_t expected;
    const char *field = read_mutation(data, false, &index, &item, &expected);
    if (field) {
        castle_error(session, STATUS_BAD_REQUEST, "Invalid wall equip request.", "INVALID_FIELD", field);
        return;
    }

    CastleError error = {0};
    cJSON *reply = NULL;
    cJSON *event = NULL;
    const CombatItem *wall = &combat_items[item];

    pthread_mutex_lock(&g_game_state.state_mutex);
    Lobby *lobby;
    Team *team = participating_team(session, &lobby, &error, "Join the match to equip castle walls.");
    Castle *castle = team ? &lobby->castles[index] : NULL;
    if (team && castle->owner_team_id != team->team_id) {
        error = (CastleError){STATUS_FORBIDDEN, "NOT_CASTLE_OWNER", "Only the castle owner can equip walls."};
    } else if (team && castle->revision != expected) {
        error = (CastleError){STATUS_CONFLICT, "STALE_CASTLE", "The castle changed. Refresh its defenses and try again."};
    } else if (team && castle->def_layer_count >= MAX_DEF_LAYERS) {
        error = (CastleError){STATUS_CONFLICT, "DEFENSE_LIMIT", "The castle already has the maximum number of walls."};
    } else if (team && team->stock[item] <= 0) {
        error = (CastleError){STATUS_CONFLICT, "OUT_OF_STOCK", "Your team has no walls of that type in stock."};
    } else if (team) {
        /* The snapshot derives question_open from the wall count, so the first
         * wall closes access while retaining the underlying question. Copying
         * the castle also preserves ownership and the existing gold schedule. */
        if (last_revision == MEMBER4_MAX_REVISION || castle->def_layer_count < 0) {
            error = (CastleError){STATUS_ERROR, "INTERNAL_ERROR", "Could not update the castle defenses."};
        } else {
            Castle updated = *castle;
            DefLayer *layer = &updated.def_layers[updated.def_layer_count++];
            strcpy(layer->item_name, wall->name);
            layer->def_value = wall->defense;
            updated.def_total += wall->defense;
            uint64_t revision = last_revision + 1;
            int remaining = team->stock[item] - 1;
            char actor_fallback[16];
            char message[160];
            snprintf(message, sizeof(message), "Team %s added a wall to Castle %d.",
                     team_label(team->team_id, actor_fallback), castle->castle_id);

            /* Build independent payloads before committing so an allocation
             * failure cannot consume stock. Only the private reply has stock. */
            reply = cJSON_CreateObject();
            event = cJSON_CreateObject();
            if (!write_mutation_payloads(reply, event, &updated, revision, remaining,
                                         "equip", team->team_id, wall->name, NULL, message)) {
                error = (CastleError){STATUS_ERROR, "INTERNAL_ERROR", "Could not build the castle update."};
            } else {
                *castle = updated;
                last_revision = castle->revision = revision;
                team->stock[item] = remaining;
            }
        }
    }
    int lobby_id = lobby ? lobby->lobby_id : -1;
    pthread_mutex_unlock(&g_game_state.state_mutex);

    /* Both transport helpers take ownership, and neither runs under the match lock. */
    if (error.status) {
        cJSON_Delete(reply);
        cJSON_Delete(event);
        castle_error(session, error.status, error.message, error.reason, NULL);
        return;
    }
    send_castle_update(session, lobby_id, MEMBER4_EVENT_CASTLE_UPDATED, reply, event);
}

void handle_attack_castle(ClientSession *session, cJSON *data) {
    int index;
    ItemId item;
    uint64_t expected;
    const char *field = read_mutation(data, true, &index, &item, &expected);
    if (field) {
        castle_error(session, STATUS_BAD_REQUEST, "Invalid castle attack request.", "INVALID_FIELD", field);
        return;
    }

    const CombatItem *weapon = &combat_items[item];
    CastleError error = {0};
    cJSON *reply = NULL;
    cJSON *event = NULL;
    int weak_wall_def = 0;

    pthread_mutex_lock(&g_game_state.state_mutex);
    Lobby *lobby;
    Team *team = participating_team(session, &lobby, &error, "Join the match to attack castles.");
    Castle *castle = team ? &lobby->castles[index] : NULL;
    if (team && castle->owner_team_id == team->team_id) {
        error = (CastleError){STATUS_FORBIDDEN, "OWN_CASTLE", "You cannot attack your own castle."};
    } else if (team && castle->revision != expected) {
        error = (CastleError){STATUS_CONFLICT, "STALE_CASTLE", "The castle changed. Refresh its defenses and try again."};
    } else if (team && castle->def_layer_count == 0) {
        error = (CastleError){STATUS_CONFLICT, "NO_DEFENSE", "This castle has no defensive walls."};
    } else if (team && team->stock[item] <= 0) {
        error = (CastleError){STATUS_CONFLICT, "OUT_OF_STOCK", "Your team has no weapons of that type in stock."};
    } else if (team && (castle->def_layer_count < 0 || castle->def_layer_count > MAX_DEF_LAYERS)) {
        error = (CastleError){STATUS_ERROR, "INTERNAL_ERROR", "Could not read the castle defenses."};
    } else if (team) {
        /* Equip appends at the end, so the last slot is the only target.
         * Compare against that wall's DEF even if the total is much higher. */
        const DefLayer *outer = &castle->def_layers[castle->def_layer_count - 1];
        if (weapon->attack < outer->def_value) {
            weak_wall_def = outer->def_value;
            error = (CastleError){STATUS_CONFLICT, "INSUFFICIENT_ATK",
                                  "Your weapon is too weak to destroy the outer wall."};
        } else if (last_revision == MEMBER4_MAX_REVISION) {
            error = (CastleError){STATUS_ERROR, "INTERNAL_ERROR", "Could not update the castle defenses."};
        } else {
            Castle updated = *castle;
            updated.def_total -= outer->def_value;
            updated.def_layers[--updated.def_layer_count] = (DefLayer){0};
            uint64_t revision = last_revision + 1;
            int remaining = team->stock[item] - 1;
            char actor_fallback[16];
            char owner_fallback[16];
            char message[160];
            const char *actor = team_label(team->team_id, actor_fallback);
            if (castle->owner_team_id < 0) {
                snprintf(message, sizeof(message), "Team %s broke the outer wall of neutral Castle %d.",
                         actor, castle->castle_id);
            } else {
                snprintf(message, sizeof(message), "Team %s broke the outer wall of Team %s's Castle %d.",
                         actor, team_label(castle->owner_team_id, owner_fallback), castle->castle_id);
            }

            /* The last wall's removal exposes the stored question through
             * the snapshot. Copying Castle preserves its owner and gold timer.
             * Stage both payloads before applying the stock and revision change. */
            reply = cJSON_CreateObject();
            event = cJSON_CreateObject();
            if (!write_mutation_payloads(reply, event, &updated, revision, remaining,
                                         "attack", team->team_id, weapon->name, outer, message)) {
                error = (CastleError){STATUS_ERROR, "INTERNAL_ERROR", "Could not build the castle update."};
            } else {
                *castle = updated;
                last_revision = castle->revision = revision;
                team->stock[item] = remaining;
            }
        }
    }
    int lobby_id = lobby ? lobby->lobby_id : -1;
    pthread_mutex_unlock(&g_game_state.state_mutex);

    /* Use only captured values after unlocking. The transport owns any
     * payload it receives, and rejected requests never publish an event. */
    if (weak_wall_def) {
        cJSON *details = cJSON_CreateObject();
        if (details && cJSON_AddNumberToObject(details, "castle_id", index + 1) &&
            cJSON_AddStringToObject(details, "item", weapon->name) &&
            cJSON_AddNumberToObject(details, "attack", weapon->attack) &&
            cJSON_AddNumberToObject(details, "outer_layer_def", weak_wall_def)) {
            send_error(session, error.status, error.reason, error.message, details);
            return;
        }
        cJSON_Delete(details);
    }
    if (error.status) {
        cJSON_Delete(reply);
        cJSON_Delete(event);
        castle_error(session, error.status, error.message, error.reason, NULL);
        return;
    }
    send_castle_update(session, lobby_id, MEMBER4_EVENT_CASTLE_UPDATED, reply, event);
}

/* The current revision also identifies the question opening: match setup and
 * removal of the last wall both assign a new revision. While any wall stands,
 * no ID is active. A capture must likewise advance the revision before the
 * next question is exposed. The bank index follows its own rotation. */
static bool write_question(cJSON *reply, int castle_id, uint64_t revision, const CastleQuestion *question) {
    char id[MEMBER4_QUESTION_ID_CAPACITY];
    member4_question_id(id, castle_id, revision);
    if (!reply || !cJSON_AddStringToObject(reply, "scope", MEMBER4_CASTLE_SCOPE) ||
        !cJSON_AddNumberToObject(reply, "castle_id", castle_id) ||
        !cJSON_AddStringToObject(reply, "question_id", id) ||
        !cJSON_AddStringToObject(reply, "prompt", question->prompt)) {
        return false;
    }
    cJSON *choices = cJSON_AddArrayToObject(reply, "choices");
    if (!choices) return false;
    for (int i = 0; i < MEMBER4_CHOICE_COUNT; ++i) {
        cJSON *choice = cJSON_CreateString(question->choices[i]);
        if (!choice || !cJSON_AddItemToArray(choices, choice)) {
            cJSON_Delete(choice);
            return false;
        }
    }
    return true;
}

static const char *read_question_target(cJSON *data, int *index) {
    const char *scope = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(data, "scope"));
    const cJSON *id = cJSON_GetObjectItemCaseSensitive(data, "castle_id");
    if (!cJSON_IsObject(data)) return "data";
    if (!scope || strcmp(scope, MEMBER4_CASTLE_SCOPE) != 0) return "scope";
    if (!integer_in_range(id, 1, CASTLE_COUNT)) return "castle_id";
    *index = id->valueint - 1;
    return NULL;
}

/* Called under state_mutex after the caller has verified participation. */
static bool can_challenge_castle(const Team *team, const Castle *castle, CastleError *error) {
    if (castle->owner_team_id == team->team_id) {
        *error = (CastleError){STATUS_FORBIDDEN, "OWN_CASTLE", "You cannot answer your own castle's question."};
    } else if (castle->def_layer_count > 0) {
        *error = (CastleError){STATUS_CONFLICT, "CASTLE_DEFENDED", "Destroy the remaining walls to open the question."};
    } else if (castle->revision == 0 || castle->active_question_id < 0 ||
               castle->active_question_id >= question_count) {
        *error = (CastleError){STATUS_ERROR, "CASTLE_UNAVAILABLE", "The castle question is not available."};
    } else {
        return true;
    }
    return false;
}

void handle_castle_question(ClientSession *session, cJSON *data) {
    int index;
    const char *field = read_question_target(data, &index);
    if (field) {
        castle_error(session, STATUS_BAD_REQUEST, "Invalid castle question request.", "INVALID_FIELD", field);
        return;
    }

    CastleError error = {0};
    cJSON *reply = NULL;
    /* Keep the eligibility check and copied question in one critical section
     * so a concurrent equip or attack cannot mix two opening states. */
    pthread_mutex_lock(&g_game_state.state_mutex);
    Lobby *lobby;
    const Team *team = participating_team(session, &lobby, &error, "Join the match to use castle questions.");
    const Castle *castle = team ? &lobby->castles[index] : NULL;
    if (team && can_challenge_castle(team, castle, &error)) {
        reply = cJSON_CreateObject();
        if (!write_question(reply, index + 1, castle->revision, &question_bank[castle->active_question_id])) {
            error = (CastleError){STATUS_ERROR, "INTERNAL_ERROR", "Could not build the castle question."};
        }
    }
    pthread_mutex_unlock(&g_game_state.state_mutex);

    /* The response owns its copied strings. Fetching a question does not
     * mutate the castle, change the opening ID, or emit a public event. */
    if (error.status) {
        cJSON_Delete(reply);
        castle_error(session, error.status, error.message, error.reason, NULL);
        return;
    }
    send_response(session, STATUS_OK, "Castle question ready.", reply);
}

/* A well-formed ID from another castle is stale, so validate its syntax
 * independently of the target. Stop before the decimal value can overflow. */
static bool read_question_id(const char *id, int *castle_id, uint64_t *revision) {
    if (!id || strncmp(id, "castle:", 7) != 0 || id[7] < '1' || id[7] > '0' + CASTLE_COUNT ||
        id[8] != ':' || id[9] < '1' || id[9] > '9') return false;
    uint64_t sequence = 0;
    for (const char *digit = id + 9; *digit; ++digit) {
        if (*digit < '0' || *digit > '9') return false;
        sequence = sequence * 10 + (uint64_t)(*digit - '0');
        if (sequence > MEMBER4_MAX_REVISION) return false;
    }
    *castle_id = id[7] - '0';
    *revision = sequence;
    return true;
}

/* Caller holds state_mutex. Stage both snapshots before the economy helper
 * changes the owner and its gold deadline. Each transport owns its own JSON. */
static bool capture_castle(Lobby *lobby, Castle *castle, int team_id, cJSON *reply, cJSON *event) {
    if (!event || last_revision == MEMBER4_MAX_REVISION || question_count < 2) return false;
    Castle captured = *castle;
    captured.owner_team_id = team_id;
    captured.active_question_id = (castle->active_question_id + 1) % question_count;
    uint64_t revision = last_revision + 1;
    char actor_fallback[16];
    char owner_fallback[16];
    char message[160];
    const char *actor = team_label(team_id, actor_fallback);
    if (castle->owner_team_id < 0) {
        snprintf(message, sizeof(message), "Team %s captured neutral Castle %d.", actor, castle->castle_id);
    } else {
        snprintf(message, sizeof(message), "Team %s captured Castle %d from Team %s.",
                 actor, castle->castle_id, team_label(castle->owner_team_id, owner_fallback));
    }
    if (!write_snapshot(cJSON_AddObjectToObject(reply, "castle"), &captured, revision) ||
        !cJSON_AddNumberToObject(event, "previous_owner_team_id", castle->owner_team_id) ||
        !cJSON_AddStringToObject(event, "msg", message) ||
        !write_snapshot(cJSON_AddObjectToObject(event, "castle"), &captured, revision)) return false;

    economy_on_castle_owner(lobby->lobby_id, castle->castle_id, team_id);
    castle->active_question_id = captured.active_question_id;
    castle->captured_revision = castle->revision;
    castle->capturing_team_id = team_id;
    last_revision = castle->revision = revision;
    return true;
}

void handle_castle_answer(ClientSession *session, cJSON *data) {
    int index;
    const char *field = read_question_target(data, &index);
    const char *id = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(data, "question_id"));
    const cJSON *answer = cJSON_GetObjectItemCaseSensitive(data, "answer");
    int question_castle;
    uint64_t question_revision;
    if (!field && !read_question_id(id, &question_castle, &question_revision)) field = "question_id";
    if (!field && !integer_in_range(answer, 0, MEMBER4_CHOICE_COUNT - 1)) field = "answer";
    if (field) {
        castle_error(session, STATUS_BAD_REQUEST, "Invalid castle answer request.", "INVALID_FIELD", field);
        return;
    }

    CastleError error = {0};
    cJSON *reply = NULL;
    cJSON *event = NULL;
    bool correct = false;
    /* Validate the opening and grade it under the same lock as equip, attack,
     * and the ticker. The first accepted correct answer invalidates this ID
     * before any other contender can grade it. */
    pthread_mutex_lock(&g_game_state.state_mutex);
    Lobby *lobby;
    const Team *team = participating_team(session, &lobby, &error, "Join the match to use castle questions.");
    Castle *castle = team ? &lobby->castles[index] : NULL;
    bool same_castle = question_castle == index + 1;
    if (team && same_castle && question_revision == castle->captured_revision && team->team_id != castle->capturing_team_id) {
        error = (CastleError){STATUS_CONFLICT, MEMBER4_REASON_CASTLE_ALREADY_CAPTURED,
                              "Another team already captured the castle this round. Open the new question."};
    } else if (team && can_challenge_castle(team, castle, &error)) {
        if (!same_castle || question_revision != castle->revision) {
            error = (CastleError){STATUS_CONFLICT, "STALE_QUESTION", "The castle question changed. Open the current question."};
        } else {
            correct = answer->valueint == question_bank[castle->active_question_id].answer;
            reply = cJSON_CreateObject();
            if (correct) event = cJSON_CreateObject();
            if (!reply || !cJSON_AddBoolToObject(reply, "correct", correct) ||
                !cJSON_AddBoolToObject(reply, "captured", correct) ||
                (correct && !capture_castle(lobby, castle, team->team_id, reply, event))) {
                error = (CastleError){STATUS_ERROR, "INTERNAL_ERROR", "Could not process the castle answer."};
            }
        }
    }
    int lobby_id = lobby ? lobby->lobby_id : -1;
    pthread_mutex_unlock(&g_game_state.state_mutex);

    if (error.status) {
        cJSON_Delete(reply);
        cJSON_Delete(event);
        castle_error(session, error.status, error.message, error.reason, NULL);
        return;
    }
    if (event) {
        send_castle_update(session, lobby_id, EVENT_CASTLE_OCCUPIED, reply, event);
    } else {
        send_response(session, STATUS_OK, "Incorrect answer. Try again.", reply);
    }
}

/* Legacy symbol retained for callers compiled against the shared header.
 * Occupation is adjudicated through the same question and answer checks. */
void handle_occupy_castle(ClientSession *session, cJSON *data) {
    handle_castle_answer(session, data);
}
