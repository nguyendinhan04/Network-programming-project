#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../../server/game_state.h"
#include "../../server/member4/combat_data.h"
#include "../../common/member4_radar.h"
#include "../../server/modules/combat.h"
#include "../../server/modules/economy.h"
#include "../../server/net_helpers.h"

/* This binary owns the shared state in place of server/main.c. Fixture setup
 * mirrors the inputs TV3 supplies immediately before combat preparation. */
enum { FIXTURE_LOBBY_ID = 7 };
static Lobby fixture_lobby = {.lobby_id = FIXTURE_LOBBY_ID};
static Team fixture_teams[2];

GameState g_game_state = {
    .lobbies = &fixture_lobby, .lobby_count = 1, .teams = fixture_teams,
    .state_mutex = PTHREAD_MUTEX_INITIALIZER,
};

static ClientSession players[2];
static _Thread_local int response_status;
static _Thread_local const char *response_message;
static _Thread_local cJSON *response_data;
static _Thread_local cJSON *event_data;
static _Thread_local const char *event_name;
static _Thread_local ClientSession *concurrent_session;
static int owner_changes;
static int trace_enabled;

static void require(int condition, const char *message) {
    if (!condition) {
        fprintf(stderr, "Combat test failed: %s\n", message);
        exit(EXIT_FAILURE);
    }
    if (trace_enabled) printf("[CHECK] %s\n", message);
}

/* Match the transport helper's ownership of data. The incoming request still
 * belongs to the test caller. Check that the handler releases the state mutex
 * before sending, so a slow network write cannot hold up game operations. */
void send_response(ClientSession *session, int status, const char *msg, cJSON *data) {
    require(msg && msg[0], "a response must have a message");
    require(session == (concurrent_session ? concurrent_session : &players[0]),
            "response must go to the requesting session");
    if (!concurrent_session) {
        require(pthread_mutex_trylock(&g_game_state.state_mutex) == 0,
                "the state mutex must be available when sending a response");
        pthread_mutex_unlock(&g_game_state.state_mutex);
    }
    require(response_status == 0, "each castle request must receive one response");
    response_status = status;
    response_message = msg;
    response_data = data;
    if (trace_enabled) {
        char *payload = cJSON_PrintUnformatted(data);
        printf("[OUT] response team=%d status=%d msg=%s data=%s\n",
               session->team_id, status, msg, payload ? payload : "null");
        free(payload);
    }
}

void broadcast_to_lobby(int lobby_id, const char *event, cJSON *payload) {
    require(lobby_id == FIXTURE_LOBBY_ID, "castle events stay in the caller's lobby");
    require(strcmp(event, MEMBER4_EVENT_CASTLE_UPDATED) == 0 || strcmp(event, EVENT_CASTLE_OCCUPIED) == 0,
            "expected castle update or occupation event");
    require(cJSON_IsObject(payload) && !event_data, "one payload per successful update");
    /* During the concurrency test, the other handler may already own the lock. */
    if (!concurrent_session) {
        require(pthread_mutex_trylock(&g_game_state.state_mutex) == 0,
                "the state mutex must be available when broadcasting");
        pthread_mutex_unlock(&g_game_state.state_mutex);
    }
    event_data = payload;
    event_name = event;
    if (trace_enabled) {
        char *json = cJSON_PrintUnformatted(payload);
        printf("[OUT] event=%s payload=%s\n", event, json ? json : "null");
        free(json);
    }
}

/* The isolated target replaces this dependency. The economy integration
 * target links the original hook and checks its gold scheduling separately. */
void economy_on_castle_owner(int lobby_id, int castle_id, int new_owner) {
    require(lobby_id == FIXTURE_LOBBY_ID, "capture must update gold in the caller's lobby");
    if (!concurrent_session) {
        int result = pthread_mutex_trylock(&g_game_state.state_mutex);
        if (!result) pthread_mutex_unlock(&g_game_state.state_mutex);
        require(result != 0, "capture must call the economy hook while holding state_mutex");
    }
    Castle *castle = &fixture_lobby.castles[castle_id - 1];
    castle->owner_team_id = new_owner;
    castle->gold_owner_id = new_owner;
    castle->next_gold_at = time(NULL) + TICK_INTERVAL_SEC;
    ++owner_changes;
}

static void start_fixture_match(void) {
    pthread_mutex_lock(&g_game_state.state_mutex);
    g_game_state.team_count = 2;

    for (int i = 0; i < g_game_state.team_count; ++i) {
        Team *team = &g_game_state.teams[i];
        ClientSession *player = &players[i];
        *team = (Team){0};

        /* Use non-index team IDs and keep the session username in the roster,
         * so tests can exercise the same membership checks as real requests. */
        team->lobby_id = FIXTURE_LOBBY_ID;
        team->team_id = 10 + i;
        snprintf(team->team_name, sizeof(team->team_name), "Test Team %d", i + 1);
        snprintf(player->username, sizeof(player->username), "test_player_%d", i + 1);
        strcpy(team->members[0], player->username);
        team->member_count = 1;
        team->leader_idx = 0;
        team->stock[ITEM_FENCE] = 1;
        team->stock[ITEM_BALLISTA] = 1;
        player->lobby_id = FIXTURE_LOBBY_ID;
        player->team_id = team->team_id;
        player->role = ROLE_LEADER;
        player->socket_fd = -1;
    }

    /* TV3 calls this with state_mutex held before publishing the running match. */
    combat_prepare_castles(fixture_lobby.castles);
    fixture_lobby.start_time = time(NULL);
    fixture_lobby.end_time = fixture_lobby.start_time + GAME_DURATION_SEC;
    fixture_lobby.is_running = 1;
    for (int i = 0; i < g_game_state.team_count; ++i) {
        players[i].state = STATE_IN_GAME;
    }
    pthread_mutex_unlock(&g_game_state.state_mutex);
}

static const cJSON *call_radar(const char *json, int expected_status) {
    if (trace_enabled) printf("[IN] GET_CASTLE_INFO data=%s\n", json);
    response_status = 0;
    cJSON_Delete(response_data);
    response_data = NULL;
    cJSON *request = cJSON_ParseWithOpts(json, NULL, true);
    require(request != NULL, "test request must parse");
    handle_get_castle_info(&players[0], request);
    cJSON_Delete(request);
    require(response_status == expected_status, json);
    require(cJSON_IsObject(response_data), "response data must be an object");
    return response_data;
}

static void expect_reason(const char *json, int status, const char *reason, const char *field) {
    const cJSON *data = call_radar(json, status);
    const char *actual = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(data, "reason"));
    require(actual && strcmp(actual, reason) == 0, reason);
    if (field) {
        actual = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(data, "field"));
        require(actual && strcmp(actual, field) == 0, field);
    }
}

static void test_items(void) {
    static const CombatItem expected[] = {
        {"fence", 200, 0}, {"wood_wall", 1000, 0}, {"stone_wall", 3000, 0},
        {"legend_wall", 8000, 0}, {"ballista", 0, 1000}, {"catapult", 0, 3000}, {"cannon", 0, 8000},
    };
    for (int i = 0; i < ITEM_COUNT; ++i) {
        const CombatItem *item = member4_combat_item((ItemId)i);
        require(item && strcmp(item->name, expected[i].name) == 0 &&
                item->defense == expected[i].defense && item->attack == expected[i].attack,
                "item metadata must match the shared stock slot");
        if (trace_enabled) printf("[OUT] %s DEF=%d ATK=%d\n", item->name, item->defense, item->attack);
    }
    require(member4_combat_item((ItemId)-1) == NULL && member4_combat_item(ITEM_COUNT) == NULL,
            "out-of-range item IDs must be refused");
    if (trace_enabled) printf("[OUT] item IDs -1 and %d returned NULL\n", ITEM_COUNT);
}

static void reject_bank(const char *path, const char *text) {
    FILE *file = fopen(path, "wb");
    require(file != NULL, "could not create the isolated question fixture");
    int written = fputs(text, file);
    int closed = fclose(file);
    require(written != EOF && closed == 0, "could not write the isolated question fixture");
    bool accepted = member4_load_questions(path);
    require(remove(path) == 0, "could not remove the isolated question fixture");
    require(!accepted, "invalid bank must be rejected");
    if (trace_enabled) printf("[OUT] bank accepted=%d input=%s\n", accepted, text);
}

static void test_bank(const char *binary_path) {
    char path[1024];
    int size = snprintf(path, sizeof(path), "%s.bank-test.json", binary_path);
    require(size > 0 && (size_t)size < sizeof(path), "bank test path too long");
    require(!member4_load_questions("tests/member4/nonexistent-castle-bank.json"),
            "missing bank must fail preflight");
    if (trace_enabled) puts("[OUT] missing bank accepted=0");
    reject_bank(path, "{\"castles\":[");
    reject_bank(path, "{\"castles\":[{\"prompt\":\"1 + 2?\",\"choices\":[\"3\",\"4\",\"5\",\"6\"],\"answer\":0}]}");
    reject_bank(path, "{\"castles\":["
                      "{\"prompt\":\"1 + 2?\",\"choices\":[\"3\",\"4\",\"5\",\"6\"],\"answer\":0},"
                      "{\"prompt\":\"2 + 2?\",\"choices\":[\"3\",\"4\",\"5\"],\"answer\":1}]}");
    reject_bank(path, "{\"castles\":["
                      "{\"prompt\":\"1 + 2?\",\"choices\":[\"3\",\"4\",\"5\",\"6\"],\"answer\":0},"
                      "{\"prompt\":\"2 + 2?\",\"choices\":[\"3\",\"4\",\"5\",\"6\"],\"answer\":1.5}]}");
    require(member4_load_questions(MEMBER4_QUESTION_FILE), "real math question bank must validate");
    if (trace_enabled) puts("[OUT] real question bank accepted=1");
    reject_bank(path, "{\"castles\":["
                      "{\"prompt\":\"1 + 2?\",\"choices\":[\"3\",\"4\",\"5\",\"6\"],\"answer\":0},"
                      "{\"prompt\":\"1 + 2?\",\"choices\":[\"3\",\"4\",\"5\",\"6\"],\"answer\":0}]}");
}

static const cJSON *castles_from(const cJSON *payload, int count) {
    const cJSON *castles = cJSON_GetObjectItemCaseSensitive(payload, "castles");
    require(cJSON_IsArray(castles) && cJSON_GetArraySize(castles) == count,
            "radar must return the requested number of castles in an array");
    require(cJSON_GetArraySize(payload) == 1, "radar payload must only contain castles");
    return castles;
}

static double number_field(const cJSON *object, const char *key) {
    return cJSON_GetNumberValue(cJSON_GetObjectItemCaseSensitive(object, key));
}

static void require_text(const cJSON *object, const char *key, const char *expected) {
    const char *actual = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(object, key));
    require(actual && strcmp(actual, expected) == 0, key);
}

static void test_neutral_and_reset(void) {
    start_fixture_match();
    const cJSON *castles = castles_from(call_radar("{}", STATUS_OK), CASTLE_COUNT);
    double revisions[CASTLE_COUNT];

    /* An exact public schema also catches accidental leaks of prompt, choices,
     * private answer indices, stock, or the internal gold schedule. */
    for (int i = 0; i < CASTLE_COUNT; ++i) {
        const cJSON *snapshot = cJSON_GetArrayItem(castles, i);
        const Castle *state = &fixture_lobby.castles[i];
        require(cJSON_IsObject(snapshot) && cJSON_GetArraySize(snapshot) == 8, "public snapshot schema");
        require(number_field(snapshot, "castle_id") == i + 1, "castle IDs must start at one");
        require(number_field(snapshot, "owner_team_id") == -1, "castles must start neutral");
        require_text(snapshot, "owner_name", "");
        const cJSON *layers = cJSON_GetObjectItemCaseSensitive(snapshot, "def_layers");
        require(cJSON_IsArray(layers) && cJSON_GetArraySize(layers) == 0, "neutral layers must be empty");
        require(number_field(snapshot, "def_layer_count") == 0 && number_field(snapshot, "def_total") == 0,
                "castles must start with zero defense");
        require(cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(snapshot, "question_open")), "opening question");
        require(state->active_question_id >= 0, "each castle must have a question");
        require(state->gold_owner_id == -1 && state->next_gold_at == 0,
                "neutral castles must start without a gold schedule");
        revisions[i] = number_field(snapshot, "revision");
        require(revisions[i] > 0, "revision must be positive");
    }

    pthread_mutex_lock(&g_game_state.state_mutex);
    fixture_lobby.castles[1].owner_team_id = players[0].team_id;
    fixture_lobby.castles[1].gold_owner_id = players[0].team_id;
    fixture_lobby.castles[1].next_gold_at = time(NULL) + TICK_INTERVAL_SEC;
    fixture_lobby.castles[1].def_layer_count = 2;
    fixture_lobby.castles[1].def_layers[0] = (DefLayer){"stone_wall", 3000};
    fixture_lobby.castles[1].def_layers[1] = (DefLayer){"fence", 200};
    fixture_lobby.castles[1].def_total = 3200;
    time_t gold_due = fixture_lobby.castles[1].next_gold_at;
    pthread_mutex_unlock(&g_game_state.state_mutex);

    castles = castles_from(call_radar("{\"castle_id\":2}", STATUS_OK), 1);
    const cJSON *castle = cJSON_GetArrayItem(castles, 0);
    require(number_field(castle, "castle_id") == 2, "single castle response ID");
    require_text(castle, "owner_name", "Test Team 1");
    require(number_field(castle, "owner_team_id") == players[0].team_id, "owner ID");
    require(number_field(castle, "def_total") == 3200, "total defense");
    require(number_field(castle, "def_layer_count") == 2, "defense layer count");
    require(cJSON_IsFalse(cJSON_GetObjectItemCaseSensitive(castle, "question_open")), "walls cover the question");
    const cJSON *layers = cJSON_GetObjectItemCaseSensitive(castle, "def_layers");
    require(cJSON_IsArray(layers) && cJSON_GetArraySize(layers) == 2, "two defense layers");
    require_text(cJSON_GetArrayItem(layers, 0), "item", "fence");
    require(number_field(cJSON_GetArrayItem(layers, 0), "def") == 200, "outer defense value");
    require_text(cJSON_GetArrayItem(layers, 1), "item", "stone_wall");
    require(number_field(cJSON_GetArrayItem(layers, 1), "def") == 3000, "inner defense value");
    require(fixture_lobby.castles[1].next_gold_at == gold_due &&
            g_game_state.teams[0].stock[ITEM_FENCE] == 1, "radar must not mutate rewards or stock");

    start_fixture_match();
    castles = castles_from(call_radar("{}", STATUS_OK), CASTLE_COUNT);
    for (int i = 0; i < CASTLE_COUNT; ++i) {
        require(number_field(cJSON_GetArrayItem(castles, i), "revision") > revisions[i],
                "new match revisions must be newer than the previous match");
    }
    require(fixture_lobby.castles[1].owner_team_id == -1 &&
            fixture_lobby.castles[1].def_layers[0].item_name[0] == '\0' &&
            fixture_lobby.castles[1].next_gold_at == 0, "reset must clear previous walls, owner and gold");
}

static void test_invalid_radar_requests(void) {
    static const char *invalid_ids[] = {
        "{\"castle_id\":0}", "{\"castle_id\":4}", "{\"castle_id\":1.5}",
        "{\"castle_id\":\"1\"}", "{\"castle_id\":null}", "{\"castle_id\":1e300}",
    };
    expect_reason("[]", STATUS_BAD_REQUEST, "INVALID_FIELD", "data");
    for (size_t i = 0; i < sizeof(invalid_ids) / sizeof(invalid_ids[0]); ++i) {
        expect_reason(invalid_ids[i], STATUS_BAD_REQUEST, "INVALID_FIELD", "castle_id");
    }

    /* Fixture mutations are serial. The real handler still acquires its lock. */
    fixture_lobby.is_running = 0;
    expect_reason("{}", STATUS_BAD_REQUEST, "MATCH_NOT_RUNNING", NULL);
    fixture_lobby.is_running = 1;
    fixture_lobby.end_time = time(NULL);
    expect_reason("{}", STATUS_BAD_REQUEST, "MATCH_ENDED", NULL);
    fixture_lobby.end_time += GAME_DURATION_SEC;
    players[0].state = STATE_IN_TEAM;
    expect_reason("{}", STATUS_FORBIDDEN, "PLAYER_NOT_IN_GAME", NULL);
    players[0].state = STATE_IN_GAME;
    players[0].team_id = -1;
    expect_reason("{}", STATUS_FORBIDDEN, "NOT_TEAM_MEMBER", NULL);
    players[0].team_id = g_game_state.teams[1].team_id;
    expect_reason("{}", STATUS_FORBIDDEN, "NOT_TEAM_MEMBER", NULL);
    players[0].team_id = g_game_state.teams[0].team_id;
    castles_from(call_radar("{}", STATUS_OK), CASTLE_COUNT);
}

static double current_revision(int id) {
    char json[32];
    snprintf(json, sizeof(json), "{\"castle_id\":%d}", id);
    const cJSON *castles = castles_from(call_radar(json, STATUS_OK), 1);
    return number_field(cJSON_GetArrayItem(castles, 0), "revision");
}

static void invoke_mutation(const char *json, bool attack) {
    if (trace_enabled) printf("[IN] %s data=%s\n", attack ? "ATTACK_CASTLE" : "EQUIP_DEFENSE", json);
    response_status = 0;
    cJSON_Delete(response_data);
    cJSON_Delete(event_data);
    response_data = event_data = NULL;
    cJSON *request = cJSON_ParseWithOpts(json, NULL, true);
    require(request != NULL, "castle mutation request must parse");
    if (attack) handle_attack_castle(&players[0], request);
    else handle_equip_defense(&players[0], request);
    cJSON_Delete(request);
}

static void mutate_castle(int id, const char *item, double revision, bool attack) {
    char json[160];
    snprintf(json, sizeof(json), "{\"castle_id\":%d,\"item\":\"%s\",\"expected_revision\":%.0f}",
             id, item, revision);
    invoke_mutation(json, attack);
}

static void equip_wall(int id, const char *item, double revision) {
    mutate_castle(id, item, revision, false);
}

static void require_mutation_error(int status, const char *reason) {
    require(response_status == status, reason);
    require_text(response_data, "reason", reason);
    require(!event_data, "rejected castle mutation must not broadcast");
}

static double require_equip_success(const char *item, int layers, int def, int total, int stock) {
    require(response_status == STATUS_OK && event_data, "successful equip must reply and broadcast");
    require(number_field(response_data, "stock_remaining") == stock, "private stock remainder");
    const cJSON *castle = cJSON_GetObjectItemCaseSensitive(response_data, "castle");
    const cJSON *event_castle = cJSON_GetObjectItemCaseSensitive(event_data, "castle");
    require(cJSON_Compare(castle, event_castle, true), "event must carry the same public snapshot");
    require(cJSON_GetArraySize(event_data) == 4 && cJSON_GetArraySize(event_castle) == 8,
            "the update event must only expose public fields");
    require_text(event_data, "action", "equip");
    require_text(event_data, "item", item);
    require(number_field(event_data, "actor_team_id") == players[0].team_id, "actor ID");
    require(number_field(castle, "def_layer_count") == layers &&
            number_field(castle, "def_total") == total, "wall count and total DEF");
    require(cJSON_IsFalse(cJSON_GetObjectItemCaseSensitive(castle, "question_open")),
            "a wall must close the question");
    const cJSON *outer = cJSON_GetArrayItem(cJSON_GetObjectItemCaseSensitive(castle, "def_layers"), 0);
    require_text(outer, "item", item);
    require(number_field(outer, "def") == def, "new wall must be the outer layer");
    return number_field(castle, "revision");
}

static void test_equip_defense(void) {
    start_fixture_match();
    Castle *castle = &fixture_lobby.castles[0];
    Team *team = &g_game_state.teams[0];
    double revision = current_revision(1);
    equip_wall(1, "fence", revision);
    require_mutation_error(MEMBER4_STATUS_CASTLE_PERMISSION, "NOT_CASTLE_OWNER");
    castle->owner_team_id = team->team_id;
    castle->gold_owner_id = team->team_id;
    castle->next_gold_at = time(NULL) + TICK_INTERVAL_SEC;
    time_t gold_due = castle->next_gold_at;
    int question = castle->active_question_id;

    const char *invalid[] = {
        "[]",
        "{\"castle_id\":1.5}",
        "{\"castle_id\":1,\"item\":\"ballista\"}",
        "{\"castle_id\":1,\"item\":\"fence\"}",
        "{\"castle_id\":1,\"item\":\"fence\",\"expected_revision\":2.5}",
        "{\"castle_id\":1,\"item\":\"fence\",\"expected_revision\":9007199254740992}",
    };
    const char *fields[] = {"data", "castle_id", "item", "expected_revision", "expected_revision", "expected_revision"};
    for (size_t i = 0; i < sizeof(invalid) / sizeof(*invalid); ++i) {
        invoke_mutation(invalid[i], false);
        require_mutation_error(STATUS_BAD_REQUEST, "INVALID_FIELD");
        require_text(response_data, "field", fields[i]);
    }
    players[0].state = STATE_IN_TEAM;
    equip_wall(1, "fence", revision);
    require_mutation_error(STATUS_FORBIDDEN, "PLAYER_NOT_IN_GAME");
    players[0].state = STATE_IN_GAME;
    players[0].team_id = g_game_state.teams[1].team_id;
    equip_wall(1, "fence", revision);
    require_mutation_error(STATUS_FORBIDDEN, "NOT_TEAM_MEMBER");
    players[0].team_id = team->team_id;
    time_t original_end = fixture_lobby.end_time;
    fixture_lobby.end_time = time(NULL);
    equip_wall(1, "fence", revision);
    require_mutation_error(STATUS_BAD_REQUEST, "MATCH_ENDED");
    fixture_lobby.end_time = original_end;
    require(castle->def_layer_count == 0 && castle->def_total == 0 &&
            team->stock[ITEM_FENCE] == 1 && current_revision(1) == revision,
            "validation errors must leave the open castle and stock intact");

    equip_wall(1, "fence", revision);
    double equipped = require_equip_success("fence", 1, 200, 200, 0);
    require(equipped > revision, "an equip must advance revision");
    equip_wall(1, "fence", revision);
    require_mutation_error(MEMBER4_STATUS_STALE, "STALE_CASTLE");
    equip_wall(1, "fence", equipped);
    require_mutation_error(MEMBER4_STATUS_OUT_OF_STOCK, "OUT_OF_STOCK");

    team->stock[ITEM_STONE_WALL] = MAX_DEF_LAYERS - 1;
    for (int count = 2; count <= MAX_DEF_LAYERS; ++count) {
        equip_wall(1, "stone_wall", equipped);
        equipped = require_equip_success("stone_wall", count, 3000, 200 + (count - 1) * 3000,
                                         MAX_DEF_LAYERS - count);
    }
    equip_wall(1, "stone_wall", equipped);
    require_mutation_error(MEMBER4_STATUS_DEFENSE_LIMIT, "DEFENSE_LIMIT");
    require(team->stock[ITEM_FENCE] == 0 && team->stock[ITEM_STONE_WALL] == 0 &&
            castle->def_layer_count == MAX_DEF_LAYERS && castle->def_layers[0].def_value == 200 &&
            castle->def_total == 200 + 7 * 3000 && current_revision(1) == equipped &&
            castle->owner_team_id == team->team_id && castle->gold_owner_id == team->team_id &&
            castle->next_gold_at == gold_due && castle->active_question_id == question,
            "equip must preserve inner walls, owner, question and gold schedule");
}

static double require_attack_success(const char *weapon, const char *destroyed, int destroyed_def,
                                     int layers, int total, int stock) {
    require(response_status == STATUS_OK && event_data, "successful attack must reply and broadcast");
    require(number_field(response_data, "stock_remaining") == stock, "attack must report private stock");
    const cJSON *wall = cJSON_GetObjectItemCaseSensitive(response_data, "destroyed_layer");
    require_text(wall, "item", destroyed);
    require(number_field(wall, "def") == destroyed_def, "attack must report the wall that was removed");
    const cJSON *castle = cJSON_GetObjectItemCaseSensitive(response_data, "castle");
    const cJSON *event_castle = cJSON_GetObjectItemCaseSensitive(event_data, "castle");
    require(cJSON_Compare(castle, event_castle, true) && cJSON_GetArraySize(event_data) == 4,
            "attack event must carry the same public snapshot and omit private data");
    require_text(event_data, "action", "attack");
    require_text(event_data, "item", weapon);
    require(number_field(event_data, "actor_team_id") == players[0].team_id, "attack actor ID");
    require(number_field(castle, "def_layer_count") == layers &&
            number_field(castle, "def_total") == total, "attack must update layer count and DEF");
    require(cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(castle, "question_open")) == (layers == 0),
            "only the final wall's removal must open the question");
    if (layers == 1) {
        const cJSON *outer = cJSON_GetArrayItem(cJSON_GetObjectItemCaseSensitive(castle, "def_layers"), 0);
        require_text(outer, "item", "wood_wall");
        require(number_field(outer, "def") == 1000, "attack must expose the untouched inner wall");
    }
    return number_field(castle, "revision");
}

static void defend_for_attack(Castle *castle) {
    castle->owner_team_id = g_game_state.teams[1].team_id;
    castle->gold_owner_id = castle->owner_team_id;
    castle->next_gold_at = time(NULL) + TICK_INTERVAL_SEC;
    castle->def_layers[0] = (DefLayer){"wood_wall", 1000};
    castle->def_layers[1] = (DefLayer){"stone_wall", 3000};
    castle->def_layer_count = 2;
    castle->def_total = 4000;
}

static void test_attack_castle(void) {
    start_fixture_match();
    Castle *castle = &fixture_lobby.castles[0];
    Team *team = &g_game_state.teams[0];
    defend_for_attack(castle);
    double revision = current_revision(1);
    Castle original = *castle;
    team->stock[ITEM_CATAPULT] = 1;

    const char *invalid[] = {
        "[]",
        "{\"castle_id\":4}",
        "{\"castle_id\":1,\"item\":\"stone_wall\"}",
        "{\"castle_id\":1,\"item\":\"ballista\",\"expected_revision\":2.5}",
    };
    const char *fields[] = {"data", "castle_id", "item", "expected_revision"};
    for (size_t i = 0; i < sizeof(invalid) / sizeof(*invalid); ++i) {
        invoke_mutation(invalid[i], true);
        require_mutation_error(STATUS_BAD_REQUEST, "INVALID_FIELD");
        require_text(response_data, "field", fields[i]);
    }
    players[0].state = STATE_IN_TEAM;
    mutate_castle(1, "ballista", revision, true);
    require_mutation_error(STATUS_FORBIDDEN, "PLAYER_NOT_IN_GAME");
    players[0].state = STATE_IN_GAME;
    players[0].team_id = original.owner_team_id;
    mutate_castle(1, "ballista", revision, true);
    require_mutation_error(STATUS_FORBIDDEN, "NOT_TEAM_MEMBER");
    players[0].team_id = team->team_id;
    castle->owner_team_id = team->team_id;
    mutate_castle(1, "ballista", revision + 1, true);
    require_mutation_error(MEMBER4_STATUS_CASTLE_PERMISSION, "OWN_CASTLE");
    castle->owner_team_id = original.owner_team_id;
    time_t end = fixture_lobby.end_time;
    fixture_lobby.end_time = time(NULL);
    mutate_castle(1, "ballista", revision, true);
    require_mutation_error(STATUS_BAD_REQUEST, "MATCH_ENDED");
    fixture_lobby.end_time = end;

    mutate_castle(1, "cannon", revision + 1, true);
    require_mutation_error(MEMBER4_STATUS_STALE, "STALE_CASTLE");
    mutate_castle(1, "cannon", revision, true);
    require_mutation_error(MEMBER4_STATUS_OUT_OF_STOCK, "OUT_OF_STOCK");
    mutate_castle(1, "ballista", revision, true);
    require_mutation_error(MEMBER4_STATUS_INSUFFICIENT_ATK, "INSUFFICIENT_ATK");
    require(number_field(response_data, "castle_id") == 1 &&
            number_field(response_data, "attack") == 1000 &&
            number_field(response_data, "outer_layer_def") == 3000, "weak attack must explain both values");
    require_text(response_data, "item", "ballista");
    require(team->stock[ITEM_BALLISTA] == 1 && team->stock[ITEM_CATAPULT] == 1 &&
            castle->def_layer_count == 2 && castle->def_total == 4000 &&
            castle->def_layers[0].def_value == 1000 && castle->def_layers[1].def_value == 3000 &&
            current_revision(1) == revision, "refused attacks must preserve the castle, revision and weapons");

    mutate_castle(1, "catapult", revision, true);
    double breached = require_attack_success("catapult", "stone_wall", 3000, 1, 1000, 0);
    require(breached > revision, "equal ATK must destroy exactly the outer wall and advance revision");
    mutate_castle(1, "ballista", revision, true);
    require_mutation_error(MEMBER4_STATUS_STALE, "STALE_CASTLE");
    require(team->stock[ITEM_BALLISTA] == 1 && castle->def_layer_count == 1 &&
            current_revision(1) == breached, "stale attack must not spend the next weapon");
    mutate_castle(1, "ballista", breached, true);
    double opened = require_attack_success("ballista", "wood_wall", 1000, 0, 0, 0);
    require(opened > breached, "removing the last wall must advance revision");
    mutate_castle(1, "catapult", opened, true);
    require_mutation_error(MEMBER4_STATUS_WALL_STATE, "NO_DEFENSE");
    require(team->stock[ITEM_CATAPULT] == 0 && team->stock[ITEM_BALLISTA] == 0 &&
            castle->def_layer_count == 0 && castle->def_total == 0 && current_revision(1) == opened &&
            castle->owner_team_id == original.owner_team_id && castle->gold_owner_id == original.gold_owner_id &&
            castle->next_gold_at == original.next_gold_at && castle->active_question_id == original.active_question_id,
            "successful attacks must preserve the owner, question and gold schedule");
}

typedef struct {
    int id;
    double revision;
    ClientSession *session;
    cJSON *request;
    int status;
} MutationAttempt;

static void *try_last_wall(void *arg) {
    MutationAttempt *attempt = arg;
    concurrent_session = attempt->session;
    handle_equip_defense(attempt->session, attempt->request);
    attempt->status = response_status;
    if (response_status == STATUS_OK) require_equip_success("fence", 1, 200, 200, 0);
    else require_mutation_error(MEMBER4_STATUS_OUT_OF_STOCK, "OUT_OF_STOCK");
    cJSON_Delete(response_data);
    cJSON_Delete(event_data);
    return NULL;
}

static void test_competing_equip(void) {
    start_fixture_match();
    MutationAttempt attempts[2] = {
        {.id = 1, .revision = current_revision(1), .session = &players[0]},
        {.id = 2, .revision = current_revision(2), .session = &players[1]},
    };
    Team *team = &g_game_state.teams[0];
    players[1].team_id = team->team_id;
    strcpy(team->members[team->member_count++], players[1].username);
    /* Parse on the main thread because the shared cJSON parser writes global
     * error state. The race should exercise only the two combat handlers. */
    for (int i = 0; i < 2; ++i) {
        char json[160];
        snprintf(json, sizeof(json), "{\"castle_id\":%d,\"item\":\"fence\",\"expected_revision\":%.0f}",
                 attempts[i].id, attempts[i].revision);
        attempts[i].request = cJSON_ParseWithOpts(json, NULL, true);
        require(attempts[i].request != NULL, "parse concurrent equip request");
    }
    pthread_t threads[2];
    /* Start both handlers against current revisions and a single shared stock
     * slot, so a stock check outside the lock would allow a double spend. */
    pthread_mutex_lock(&g_game_state.state_mutex);
    for (int i = 0; i < 2; ++i) {
        fixture_lobby.castles[i].owner_team_id = players[0].team_id;
        require(pthread_create(&threads[i], NULL, try_last_wall, &attempts[i]) == 0, "start concurrent equip");
    }
    pthread_mutex_unlock(&g_game_state.state_mutex);
    for (int i = 0; i < 2; ++i) {
        require(pthread_join(threads[i], NULL) == 0, "join concurrent equip");
        cJSON_Delete(attempts[i].request);
    }
    require((attempts[0].status == STATUS_OK) + (attempts[1].status == STATUS_OK) == 1 &&
            g_game_state.teams[0].stock[ITEM_FENCE] == 0, "only one handler can spend the last wall");
    for (int i = 0; i < 2; ++i) {
        bool won = attempts[i].status == STATUS_OK;
        require(fixture_lobby.castles[i].def_layer_count == (int)won &&
                (current_revision(i + 1) > attempts[i].revision) == won,
                "only the winning castle gets a new wall and revision");
    }
}

static void *try_same_revision(void *arg) {
    MutationAttempt *attempt = arg;
    concurrent_session = attempt->session;
    handle_attack_castle(attempt->session, attempt->request);
    attempt->status = response_status;
    if (response_status == STATUS_OK) require_attack_success("cannon", "stone_wall", 3000, 1, 1000, 1);
    else require_mutation_error(MEMBER4_STATUS_STALE, "STALE_CASTLE");
    cJSON_Delete(response_data);
    cJSON_Delete(event_data);
    return NULL;
}

static void test_competing_attack(void) {
    start_fixture_match();
    Castle *castle = &fixture_lobby.castles[0];
    Team *team = &g_game_state.teams[0];
    defend_for_attack(castle);
    players[1].team_id = team->team_id;
    strcpy(team->members[team->member_count++], players[1].username);
    team->stock[ITEM_CANNON] = 2;
    double revision = current_revision(1);
    char json[160];
    snprintf(json, sizeof(json), "{\"castle_id\":1,\"item\":\"cannon\",\"expected_revision\":%.0f}", revision);
    cJSON *request = cJSON_ParseWithOpts(json, NULL, true);
    require(request != NULL, "parse concurrent attack request");
    MutationAttempt attempts[2] = {
        {.session = &players[0], .request = request},
        {.session = &players[1], .request = request},
    };
    pthread_t threads[2];
    /* Both weapons could clear either wall. Only the revision guard should
     * prevent the second request from spending the other weapon. */
    pthread_mutex_lock(&g_game_state.state_mutex);
    for (int i = 0; i < 2; ++i) {
        require(pthread_create(&threads[i], NULL, try_same_revision, &attempts[i]) == 0, "start concurrent attack");
    }
    pthread_mutex_unlock(&g_game_state.state_mutex);
    for (int i = 0; i < 2; ++i) {
        require(pthread_join(threads[i], NULL) == 0, "join concurrent attack");
    }
    cJSON_Delete(request);
    require((attempts[0].status == STATUS_OK) + (attempts[1].status == STATUS_OK) == 1 &&
            team->stock[ITEM_CANNON] == 1 && castle->def_layer_count == 1 &&
            castle->def_total == 1000 && current_revision(1) > revision,
            "competing attacks must consume only one weapon and remove only one wall");
}

static const cJSON *call_question(const char *json, int status, const char *reason, const char *field) {
    if (trace_enabled) printf("[IN] GET_QUESTION data=%s\n", json);
    response_status = 0;
    cJSON_Delete(response_data);
    cJSON_Delete(event_data);
    response_data = event_data = NULL;
    cJSON *request = cJSON_ParseWithOpts(json, NULL, true);
    require(request != NULL, "parse castle question request");
    handle_castle_question(&players[0], request);
    cJSON_Delete(request);
    require(response_status == status && !event_data, "question fetch must reply without broadcasting");
    if (reason) require_text(response_data, "reason", reason);
    if (field) require_text(response_data, "field", field);
    return response_data;
}

static cJSON *answer_request(int castle_id, const char *id, int answer) {
    cJSON *data = cJSON_CreateObject();
    require(data && cJSON_AddStringToObject(data, "scope", "castle") &&
            cJSON_AddNumberToObject(data, "castle_id", castle_id) &&
            cJSON_AddStringToObject(data, "question_id", id) && cJSON_AddNumberToObject(data, "answer", answer),
            "build answer request");
    return data;
}

/* The caller owns the request. The captured response remains available for
 * assertions until the next handler invocation on this thread. */
static void submit_answer(cJSON *request) {
    if (trace_enabled) {
        char *json = cJSON_PrintUnformatted(request);
        printf("[IN] SUBMIT_ANSWER data=%s\n", json ? json : "null");
        free(json);
    }
    response_status = 0;
    cJSON_Delete(response_data);
    cJSON_Delete(event_data);
    response_data = event_data = NULL;
    handle_castle_answer(&players[0], request);
    cJSON_Delete(request);
}

static void require_answer_error(int castle_id, const char *id, int answer, int status, const char *reason) {
    submit_answer(answer_request(castle_id, id, answer));
    require_mutation_error(status, reason);
}

static cJSON *fetch_question(int castle_id, double revision) {
    char json[64];
    snprintf(json, sizeof(json), "{\"scope\":\"castle\",\"castle_id\":%d}", castle_id);
    const cJSON *payload = call_question(json, STATUS_OK, NULL, NULL);
    char id[MEMBER4_QUESTION_ID_CAPACITY];
    snprintf(id, sizeof(id), "castle:%d:%.0f", castle_id, revision);
    require_text(payload, "scope", "castle");
    require_text(payload, "question_id", id);
    const cJSON *choices = cJSON_GetObjectItemCaseSensitive(payload, "choices");
    require(number_field(payload, "castle_id") == castle_id && cJSON_GetArraySize(payload) == 5 &&
            cJSON_IsString(cJSON_GetObjectItemCaseSensitive(payload, "prompt")) &&
            cJSON_IsArray(choices) && cJSON_GetArraySize(choices) == MEMBER4_CHOICE_COUNT,
            "question response must include only its public question fields");
    for (int i = 0; i < MEMBER4_CHOICE_COUNT; ++i) {
        require(cJSON_IsString(cJSON_GetArrayItem(choices, i)), "each choice must be text");
    }
    cJSON *copy = cJSON_Duplicate(payload, true);
    require(copy != NULL, "keep an independent copy of the served question");
    return copy;
}

static void test_question_openings(void) {
    const char *one = "{\"scope\":\"castle\",\"castle_id\":1}";
    start_fixture_match();
    Castle *castle = &fixture_lobby.castles[0];
    int bank_index = castle->active_question_id;
    double original_revision = current_revision(1);
    cJSON *original = fetch_question(1, original_revision);
    cJSON *repeated = fetch_question(1, original_revision);
    require(cJSON_Compare(original, repeated, true), "fetching twice must return the same opening");
    cJSON_Delete(repeated);
    cJSON_Delete(fetch_question(2, current_revision(2)));

    call_question("[]", STATUS_BAD_REQUEST, "INVALID_FIELD", "data");
    call_question("{\"scope\":\"mine\",\"castle_id\":4}", STATUS_BAD_REQUEST, "INVALID_FIELD", "scope");
    call_question("{\"scope\":\"castle\",\"castle_id\":1.5}", STATUS_BAD_REQUEST, "INVALID_FIELD", "castle_id");
    players[0].state = STATE_IN_TEAM;
    call_question(one, STATUS_FORBIDDEN, "PLAYER_NOT_IN_GAME", NULL);
    players[0].state = STATE_IN_GAME;
    players[0].team_id = g_game_state.teams[1].team_id;
    call_question(one, STATUS_FORBIDDEN, "NOT_TEAM_MEMBER", NULL);
    players[0].team_id = g_game_state.teams[0].team_id;
    time_t end = fixture_lobby.end_time;
    fixture_lobby.end_time = time(NULL);
    call_question(one, STATUS_BAD_REQUEST, "MATCH_ENDED", NULL);
    fixture_lobby.end_time = end;
    castle->active_question_id = -1;
    call_question(one, MEMBER4_STATUS_CASTLE_UNAVAILABLE, "CASTLE_UNAVAILABLE", NULL);
    castle->active_question_id = bank_index;

    /* Switch perspectives between the legitimate owner equipping and a
     * challenger fetching or attacking, without replacing either roster. */
    Team *owner = &g_game_state.teams[0];
    castle->owner_team_id = owner->team_id;
    call_question(one, MEMBER4_STATUS_CASTLE_PERMISSION, "OWN_CASTLE", NULL);
    equip_wall(1, "fence", original_revision);
    double first_wall = require_equip_success("fence", 1, 200, 200, 0);
    owner->stock[ITEM_WOOD_WALL] = 1;
    equip_wall(1, "wood_wall", first_wall);
    double defended = require_equip_success("wood_wall", 2, 1000, 1200, 0);
    call_question(one, MEMBER4_STATUS_CASTLE_PERMISSION, "OWN_CASTLE", NULL);
    ClientSession owner_session = players[0];
    players[0] = players[1];
    g_game_state.teams[1].stock[ITEM_BALLISTA] = 2;
    call_question(one, MEMBER4_STATUS_WALL_STATE, "CASTLE_DEFENDED", NULL);
    mutate_castle(1, "ballista", defended, true);
    require(response_status == STATUS_OK, "challenger must remove the outer wall");
    double remaining = current_revision(1);
    call_question(one, MEMBER4_STATUS_WALL_STATE, "CASTLE_DEFENDED", NULL);
    mutate_castle(1, "ballista", remaining, true);
    require(response_status == STATUS_OK, "challenger must remove the final wall");
    double opened = current_revision(1);
    cJSON *reopened = fetch_question(1, opened);
    require(opened > original_revision &&
            !cJSON_Compare(cJSON_GetObjectItemCaseSensitive(original, "question_id"),
                           cJSON_GetObjectItemCaseSensitive(reopened, "question_id"), true) &&
            cJSON_Compare(cJSON_GetObjectItemCaseSensitive(original, "prompt"),
                          cJSON_GetObjectItemCaseSensitive(reopened, "prompt"), true) &&
            cJSON_Compare(cJSON_GetObjectItemCaseSensitive(original, "choices"),
                          cJSON_GetObjectItemCaseSensitive(reopened, "choices"), true),
            "last wall removal must replace the opening ID and preserve question content");
    require(castle->owner_team_id == owner->team_id && castle->active_question_id == bank_index &&
            current_revision(1) == opened, "reading an opening must leave the castle state intact");
    require_answer_error(1, cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(original, "question_id")),
                         0, MEMBER4_STATUS_STALE, "STALE_QUESTION");
    players[0] = owner_session;
    start_fixture_match();
    double new_match = current_revision(1);
    cJSON_Delete(fetch_question(1, new_match));
    require(new_match > opened, "the new match must never reuse an opening ID");
    require_answer_error(1, cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(reopened, "question_id")),
                         0, MEMBER4_STATUS_STALE, "STALE_QUESTION");
    cJSON_Delete(original);
    cJSON_Delete(reopened);
}

static double require_capture(int castle_id, int owner, int previous) {
    require(response_status == STATUS_OK && event_data && strcmp(event_name, EVENT_CASTLE_OCCUPIED) == 0,
            "correct answer must respond and broadcast one occupation event");
    require(cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(response_data, "correct")) &&
            cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(response_data, "captured")), "correct answer flags");
    const cJSON *castle = cJSON_GetObjectItemCaseSensitive(response_data, "castle");
    require(cJSON_Compare(castle, cJSON_GetObjectItemCaseSensitive(event_data, "castle"), true) &&
            cJSON_GetArraySize(event_data) == 2 && cJSON_GetArraySize(castle) == 8 &&
            number_field(event_data, "previous_owner_team_id") == previous, "public occupation event schema");
    require(number_field(castle, "castle_id") == castle_id && number_field(castle, "owner_team_id") == owner &&
            number_field(castle, "def_total") == 0 && number_field(castle, "def_layer_count") == 0 &&
            cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(castle, "question_open")),
            "captured castle must be open with zero defense");
    return number_field(castle, "revision");
}

static void load_fresh_answer_bank(void) {
    /* Reload the fixture bank before setup so the first castle is known to
     * start with `What is 17 + 25?` and choice C is correct. */
    require(member4_load_questions(MEMBER4_QUESTION_FILE), "reload castle fixture bank");
    start_fixture_match();
}

static void test_castle_answer(void) {
    load_fresh_answer_bank();
    Castle *castle = &fixture_lobby.castles[0];
    Team *team = &g_game_state.teams[0];
    int original_question = castle->active_question_id;
    castle->owner_team_id = g_game_state.teams[1].team_id;
    castle->gold_owner_id = castle->owner_team_id;
    castle->next_gold_at = time(NULL) - 1;
    int previous = castle->owner_team_id;
    time_t due = castle->next_gold_at;
    double revision = current_revision(1);
    cJSON *question = fetch_question(1, revision);
    const char *id = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(question, "question_id"));
    const char *invalid_ids[] = {"mine:1:wood", "castle:1:01", "castle:1:0", "castle:1:+1",
                                 "castle:1", "castle:1:", "castle:4:1", "castle:1:9007199254740992"};
    for (size_t i = 0; i < sizeof(invalid_ids) / sizeof(*invalid_ids); ++i) {
        require_answer_error(1, invalid_ids[i], 2, STATUS_BAD_REQUEST, "INVALID_FIELD");
        require_text(response_data, "field", "question_id");
    }
    require_answer_error(1, id, 4, STATUS_BAD_REQUEST, "INVALID_FIELD");
    require_text(response_data, "field", "answer");
    require_answer_error(1, "castle:2:9007199254740991", 2, MEMBER4_STATUS_STALE, "STALE_QUESTION");
    time_t end = fixture_lobby.end_time;
    fixture_lobby.end_time = time(NULL);
    require_answer_error(1, id, 2, STATUS_BAD_REQUEST, "MATCH_ENDED");
    fixture_lobby.end_time = end;

    int prior_changes = owner_changes;
    submit_answer(answer_request(1, id, 0));
    require(response_status == STATUS_OK && !event_data && cJSON_GetArraySize(response_data) == 2 &&
            cJSON_IsFalse(cJSON_GetObjectItemCaseSensitive(response_data, "correct")) &&
            cJSON_IsFalse(cJSON_GetObjectItemCaseSensitive(response_data, "captured")), "wrong answer is a valid response");
    require(owner_changes == prior_changes && castle->owner_team_id == previous &&
            castle->gold_owner_id == previous && castle->next_gold_at == due &&
            castle->active_question_id == original_question && castle->def_layer_count == 0 &&
            team->resources.gold == 0 && team->stock[ITEM_FENCE] == 1 && current_revision(1) == revision,
            "wrong, expired and invalid answers must leave castle, schedule and inventory unchanged");

    submit_answer(answer_request(1, id, 2));
    double captured = require_capture(1, team->team_id, previous);
    require(captured > revision && owner_changes == prior_changes + 1 &&
            castle->active_question_id != original_question && castle->owner_team_id == team->team_id &&
            castle->gold_owner_id == team->team_id && castle->next_gold_at > due, "capture commits owner and question once");
    require_answer_error(1, id, 2, MEMBER4_STATUS_CASTLE_PERMISSION, "OWN_CASTLE");
    ClientSession winner = players[0];
    players[0] = players[1];
    require_answer_error(1, id, 2, MEMBER4_STATUS_ALREADY_CAPTURED, MEMBER4_REASON_CASTLE_ALREADY_CAPTURED);
    require(strcmp(response_message, "Another team already captured the castle this round. Open the new question.") == 0,
            "the losing team should see why the displayed round ended");
    require_answer_error(2, id, 2, MEMBER4_STATUS_STALE, "STALE_QUESTION");
    cJSON *next = fetch_question(1, captured);
    require(!cJSON_Compare(cJSON_GetObjectItemCaseSensitive(question, "prompt"),
                           cJSON_GetObjectItemCaseSensitive(next, "prompt"), true),
            "opposing team can immediately read a different question");
    players[0] = winner;
    equip_wall(1, "fence", captured);
    require_equip_success("fence", 1, 200, 200, 0);
    players[0] = players[1];
    require_answer_error(1, id, 2, MEMBER4_STATUS_ALREADY_CAPTURED, MEMBER4_REASON_CASTLE_ALREADY_CAPTURED);
    const char *new_id = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(next, "question_id"));
    require_answer_error(1, new_id, 0, MEMBER4_STATUS_WALL_STATE, "CASTLE_DEFENDED");
    players[0] = winner;
    start_fixture_match();
    require_answer_error(1, id, 2, MEMBER4_STATUS_STALE, "STALE_QUESTION");
    cJSON_Delete(question);
    cJSON_Delete(next);
}

typedef struct {
    ClientSession *session;
    cJSON *request;
    int previous_owner;
    bool equip;
    int status;
} OccupationAttempt;

static void *try_occupation(void *arg) {
    OccupationAttempt *attempt = arg;
    concurrent_session = attempt->session;
    if (attempt->equip) {
        handle_equip_defense(attempt->session, attempt->request);
        if (response_status == STATUS_OK) require_equip_success("fence", 1, 200, 200, 0);
        else require_mutation_error(MEMBER4_STATUS_CASTLE_PERMISSION, "NOT_CASTLE_OWNER");
    } else {
        handle_castle_answer(attempt->session, attempt->request);
        if (response_status == STATUS_OK) require_capture(1, attempt->session->team_id, attempt->previous_owner);
        else if (attempt->previous_owner < 0) {
            require_mutation_error(MEMBER4_STATUS_ALREADY_CAPTURED, MEMBER4_REASON_CASTLE_ALREADY_CAPTURED);
        } else {
            require_mutation_error(MEMBER4_STATUS_WALL_STATE, "CASTLE_DEFENDED");
        }
    }
    attempt->status = response_status;
    cJSON_Delete(response_data);
    cJSON_Delete(event_data);
    return NULL;
}

static void test_competing_occupation(bool equip) {
    load_fresh_answer_bank();
    Castle *castle = &fixture_lobby.castles[0];
    int owner = equip ? players[0].team_id : -1;
    castle->owner_team_id = owner;
    double revision = current_revision(1);
    double last = current_revision(CASTLE_COUNT);
    char id[MEMBER4_QUESTION_ID_CAPACITY];
    member4_question_id(id, 1, (uint64_t)revision);
    char wall[128];
    snprintf(wall, sizeof(wall), "{\"castle_id\":1,\"item\":\"fence\",\"expected_revision\":%.0f}", revision);
    OccupationAttempt attempts[2] = {
        {.previous_owner = owner, .equip = equip, .session = &players[0],
         .request = equip ? cJSON_Parse(wall) : answer_request(1, id, 2)},
        {.previous_owner = owner, .session = &players[1], .request = answer_request(1, id, 2)},
    };
    require(attempts[0].request != NULL, "prepare race requests before starting threads");
    int prior_changes = owner_changes;
    pthread_t threads[2];
    pthread_mutex_lock(&g_game_state.state_mutex);
    for (int i = 0; i < 2; ++i) {
        require(pthread_create(&threads[i], NULL, try_occupation, &attempts[i]) == 0, "start occupation race");
    }
    pthread_mutex_unlock(&g_game_state.state_mutex);
    for (int i = 0; i < 2; ++i) {
        require(pthread_join(threads[i], NULL) == 0, "join occupation race");
        cJSON_Delete(attempts[i].request);
    }
    require((attempts[0].status == STATUS_OK) + (attempts[1].status == STATUS_OK) == 1 &&
            current_revision(1) == last + 1, "only one of the competing commands may change the castle");
    bool wall_won = equip && attempts[0].status == STATUS_OK;
    int winner = attempts[1].status == STATUS_OK ? players[1].team_id : players[0].team_id;
    require(castle->owner_team_id == winner && castle->def_layer_count == (int)wall_won &&
            owner_changes == prior_changes + !wall_won, "the castle and economy must reflect the same winner");
}

static void test_lobby_isolation(void) {
    start_fixture_match();
    double first_revision = current_revision(1);
    int other_lobby_id = FIXTURE_LOBBY_ID + 1;

    pthread_mutex_lock(&g_game_state.state_mutex);
    Lobby lobbies[] = {fixture_lobby, {.lobby_id = other_lobby_id,
                                      .is_running = 1, .end_time = fixture_lobby.end_time}};
    g_game_state.lobbies = lobbies;
    g_game_state.lobby_count = 2;
    combat_prepare_castles(lobbies[1].castles);
    pthread_mutex_unlock(&g_game_state.state_mutex);

    require(current_revision(1) == first_revision, "starting a second lobby must preserve the first radar revision");
    players[0].lobby_id = other_lobby_id;
    expect_reason("{}", STATUS_FORBIDDEN, "NOT_TEAM_MEMBER", NULL);
    fixture_teams[0].lobby_id = other_lobby_id;
    require(current_revision(1) == (double)lobbies[1].castles[0].revision,
            "radar must report the caller's lobby even when both have the same castle ID");

    players[0].lobby_id = FIXTURE_LOBBY_ID;
    fixture_teams[0].lobby_id = FIXTURE_LOBBY_ID;
    g_game_state.lobbies = &fixture_lobby;
    g_game_state.lobby_count = 1;
}

#define RUN_CASE(label, action) do { \
    if (trace_enabled) puts("[CASE] " label); \
    action; \
    if (trace_enabled) puts("[PASS] " label); \
} while (0)

int main(int argc, char **argv) {
    (void)argc;
    trace_enabled = getenv("TV4_TRACE") != NULL;
    if (trace_enabled) setvbuf(stdout, NULL, _IOLBF, 0);
    start_fixture_match();
    RUN_CASE("Castle data unavailable", expect_reason("{}", MEMBER4_STATUS_CASTLE_UNAVAILABLE, "CASTLE_UNAVAILABLE", NULL));
    RUN_CASE("Wall defense and weapon attack values", test_items());
    RUN_CASE("Missing, invalid and duplicate question bank entries", test_bank(argv[0]));
    RUN_CASE("Neutral castles and new match reset", test_neutral_and_reset());
    RUN_CASE("Invalid castle IDs, permissions and match deadline", test_invalid_radar_requests());
    RUN_CASE("Equip: ownership, revision, stock, and eighth/ninth wall", test_equip_defense());
    RUN_CASE("Two equip requests for the last item", test_competing_equip());
    RUN_CASE("Attack: ownership, revision, stock, ATK thresholds and last wall", test_attack_castle());
    RUN_CASE("Two attacks using the same revision", test_competing_attack());
    RUN_CASE("Quiz opens, closes and changes opening ID", test_question_openings());
    RUN_CASE("Quiz answer validation, stale ID, wrong answer and already captured", test_castle_answer());
    RUN_CASE("Two teams submit the correct answer in one opening", test_competing_occupation(false));
    RUN_CASE("Equip first wall races a correct answer", test_competing_occupation(true));
    RUN_CASE("Separate lobbies reuse castle IDs without sharing state", test_lobby_isolation());

    cJSON_Delete(response_data);
    cJSON_Delete(event_data);
    pthread_mutex_destroy(&g_game_state.state_mutex);
    puts("Combat radar, wall, attack and castle quiz tests passed.");
    return EXIT_SUCCESS;
}
