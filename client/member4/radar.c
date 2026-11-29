#include <limits.h>
#include <errno.h>
#include <poll.h>
#include <pthread.h>
#include <signal.h>
#include <stdio.h>
#include <string.h>
#include <sys/socket.h>
#include <time.h>

#include "../../common/member4_radar.h"
#include "../../server/game_state.h"
#include "../net_client.h"
#include "../ui/widgets.h"

#define RADAR_WIDTH 1000
#define RADAR_HEIGHT 665
#define REPLY_TIMEOUT_SEC 5

typedef struct {
    uint64_t revision; /* Zero until the first validated snapshot. */
    int owner_team_id;
    char owner_name[32];
    int defense;
    int layer_count;
    DefLayer layers[MAX_DEF_LAYERS];
    bool question_open;
} RadarCastle;

typedef struct {
    int castle_id;
    uint64_t revision;
    char prompt[MEMBER4_PROMPT_CAPACITY];
    char choices[MEMBER4_CHOICE_COUNT][MEMBER4_CHOICE_CAPACITY];
} RadarQuestion;

typedef struct {
    RadarCastle castles[CASTLE_COUNT];
    RadarQuestion question;
    bool connected;
    bool waiting;
    bool castles_ready;
    bool stock_ready;
    bool stock_dirty;
    bool refresh_needed;
    bool match_running;
    bool raw_request;
    int team_id;
    int stock[ITEM_COUNT];
    time_t request_started;
    int requested_id; /* Zero requests all castles. */
    const char *command;
    char raw_command[32];
    const char *requested_item; /* Points to a static wall or weapon choice. */
    uint64_t requested_revision;
    char status[160];
} RadarState;

static pthread_mutex_t radar_mutex = PTHREAD_MUTEX_INITIALIZER;
static RadarState radar = {.status = "Connecting to the server..."};
static int demo_team_id = MEMBER4_RADAR_DEMO_TEAM_ID;
static const char *demo_token = MEMBER4_RADAR_DEMO_TOKEN;
static const char *radar_host = "127.0.0.1";
static bool live_mode;
static bool allow_window;
/* The UI thread owns the socket lifecycle. It joins the previous reader before
 * opening a new socket, so callbacks never cross connection boundaries. */
static int radar_fd = -1;
static pthread_t receiver;

static const struct {
    const char *item;
    const char *label;
    ItemId id;
} walls[] = {
    {"fence", "Fence", ITEM_FENCE},
    {"wood_wall", "Wood wall", ITEM_WOOD_WALL},
    {"stone_wall", "Stone wall", ITEM_STONE_WALL},
    {"legend_wall", "Legend wall", ITEM_LEGEND_WALL},
};

static const struct {
    const char *item;
    const char *label;
    int attack;
    ItemId id;
} weapons[] = {
    {"ballista", "Ballista", 1000, ITEM_BALLISTA},
    {"catapult", "Catapult", 3000, ITEM_CATAPULT},
    {"cannon", "Cannon", 8000, ITEM_CANNON},
};

static time_t monotonic_seconds(void) {
    struct timespec now;
    clock_gettime(CLOCK_MONOTONIC, &now);
    return now.tv_sec;
}

static RadarState radar_frame(void) {
    pthread_mutex_lock(&radar_mutex);
    RadarState frame = radar;
    pthread_mutex_unlock(&radar_mutex);
    return frame;
}

static bool read_integer(const cJSON *object, const char *field, int minimum, int *result) {
    double number = cJSON_GetNumberValue(cJSON_GetObjectItemCaseSensitive(object, field));
    if (!(number >= minimum && number <= INT_MAX) || number != (int)number) return false;
    *result = (int)number;
    return true;
}

static bool read_text(const cJSON *object, const char *field, char *out, size_t capacity) {
    const char *text = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(object, field));
    if (!text || strlen(text) >= capacity) return false;
    strcpy(out, text);
    return true;
}

/* Parse into a temporary snapshot so an invalid field cannot partially use up
 * a revision or leave the UI showing mixed data from two replies. */
static bool read_castle(const cJSON *object, RadarCastle *castle) {
    const cJSON *layers = cJSON_GetObjectItemCaseSensitive(object, "def_layers");
    const cJSON *question_open = cJSON_GetObjectItemCaseSensitive(object, "question_open");
    double revision = cJSON_GetNumberValue(cJSON_GetObjectItemCaseSensitive(object, "revision"));
    if (!(revision >= 1 && revision <= MEMBER4_MAX_REVISION) || revision != (uint64_t)revision ||
        !read_integer(object, "owner_team_id", -1, &castle->owner_team_id) ||
        !read_text(object, "owner_name", castle->owner_name, sizeof(castle->owner_name)) ||
        !read_integer(object, "def_total", 0, &castle->defense) ||
        !read_integer(object, "def_layer_count", 0, &castle->layer_count) ||
        castle->layer_count > MAX_DEF_LAYERS || !cJSON_IsArray(layers) ||
        cJSON_GetArraySize(layers) != castle->layer_count || !cJSON_IsBool(question_open)) {
        return false;
    }

    int remaining_defense = castle->defense;
    for (int i = 0; i < castle->layer_count; ++i) {
        const cJSON *layer = cJSON_GetArrayItem(layers, i);
        DefLayer *out = &castle->layers[i];
        if (!read_text(layer, "item", out->item_name, sizeof(out->item_name)) ||
            !read_integer(layer, "def", 1, &out->def_value) || out->def_value > remaining_defense) {
            return false;
        }
        remaining_defense -= out->def_value;
    }
    castle->question_open = cJSON_IsTrue(question_open);
    castle->revision = (uint64_t)revision;
    return remaining_defense == 0 && castle->question_open == (castle->layer_count == 0);
}

static bool apply_radar_reply(const cJSON *message, int requested_id) {
    const cJSON *data = cJSON_GetObjectItemCaseSensitive(message, "data");
    const cJSON *castles = cJSON_GetObjectItemCaseSensitive(data, "castles");
    int expected = requested_id ? 1 : CASTLE_COUNT;
    if (!cJSON_IsArray(castles) || cJSON_GetArraySize(castles) != expected) return false;

    RadarCastle updates[CASTLE_COUNT] = {0};
    for (int i = 0; i < expected; ++i) {
        const cJSON *object = cJSON_GetArrayItem(castles, i);
        int id;
        if (!read_integer(object, "castle_id", 1, &id) || id > CASTLE_COUNT ||
            (requested_id && requested_id != id) || updates[id - 1].revision != 0 ||
            !read_castle(object, &updates[id - 1])) return false;
    }

    /* A delayed reply cannot overwrite a fresher revision already displayed. */
    for (int i = 0; i < CASTLE_COUNT; ++i) {
        if (updates[i].revision > radar.castles[i].revision) radar.castles[i] = updates[i];
    }
    if (radar.question.castle_id &&
        radar.castles[radar.question.castle_id - 1].revision != radar.question.revision) {
        radar.question = (RadarQuestion){0};
    }
    return true;
}

/* The network callback holds radar_mutex. Accept snapshots from peers even
 * while our own request is pending, using revision to resolve delivery order. */
static bool apply_castle_update(const cJSON *object, int requested_id) {
    RadarCastle update = {0};
    int id;
    if (!read_integer(object, "castle_id", 1, &id) || id > CASTLE_COUNT ||
        (requested_id && id != requested_id) || !read_castle(object, &update)) return false;
    if (update.revision > radar.castles[id - 1].revision) {
        radar.castles[id - 1] = update;
        if (radar.question.castle_id == id) radar.question = (RadarQuestion){0};
    }
    return true;
}

/* Parse the whole private stock snapshot before making it available to either
 * UI. A same-team event received during the read requires another refresh. */
static bool apply_stock_reply(const cJSON *data) {
    const cJSON *stock = cJSON_GetObjectItemCaseSensitive(data, "my_stock");
    int values[ITEM_COUNT];
    for (size_t i = 0; i < sizeof(walls) / sizeof(*walls); ++i) {
        if (!read_integer(stock, walls[i].item, 0, &values[walls[i].id])) return false;
    }
    for (size_t i = 0; i < sizeof(weapons) / sizeof(*weapons); ++i) {
        if (!read_integer(stock, weapons[i].item, 0, &values[weapons[i].id])) return false;
    }
    memcpy(radar.stock, values, sizeof(values));
    return true;
}

/* The caller holds radar_mutex. Match the command, scope and castle first,
 * then tie the response to the opening shown in the request's snapshot. */
static const char *apply_question_reply(const cJSON *data) {
    const char *scope = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(data, "scope"));
    const char *id = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(data, "question_id"));
    const cJSON *choices = cJSON_GetObjectItemCaseSensitive(data, "choices");
    RadarQuestion question = {.revision = radar.requested_revision};
    const char *invalid = "The server returned an invalid castle question.";
    if (!scope || strcmp(scope, MEMBER4_CASTLE_SCOPE) != 0 || !id ||
        !read_integer(data, "castle_id", 1, &question.castle_id) ||
        question.castle_id != radar.requested_id || question.castle_id > CASTLE_COUNT ||
        !read_text(data, "prompt", question.prompt, sizeof(question.prompt)) ||
        !cJSON_IsArray(choices) || cJSON_GetArraySize(choices) != MEMBER4_CHOICE_COUNT) {
        return invalid;
    }

    char expected[MEMBER4_QUESTION_ID_CAPACITY];
    member4_question_id(expected, question.castle_id, question.revision);
    const RadarCastle *castle = &radar.castles[question.castle_id - 1];
    if (strcmp(id, expected) != 0 || castle->revision != question.revision || !castle->question_open) {
        return "The castle changed. Refresh the radar and open the question again.";
    }
    for (int i = 0; i < MEMBER4_CHOICE_COUNT; ++i) {
        const char *choice = cJSON_GetStringValue(cJSON_GetArrayItem(choices, i));
        if (!choice || !choice[0] || strlen(choice) >= sizeof(question.choices[i])) return invalid;
        strcpy(question.choices[i], choice);
    }
    radar.question = question;
    return "Choose an answer and submit it.";
}

static const char *apply_answer_reply(const cJSON *data) {
    const cJSON *correct = cJSON_GetObjectItemCaseSensitive(data, "correct");
    const cJSON *captured = cJSON_GetObjectItemCaseSensitive(data, "captured");
    if (cJSON_IsFalse(correct) && cJSON_IsFalse(captured)) return "Incorrect answer. Try again.";
    if (cJSON_IsTrue(correct) && cJSON_IsTrue(captured) &&
        apply_castle_update(cJSON_GetObjectItemCaseSensitive(data, "castle"), radar.requested_id)) {
        return "Castle captured.";
    }
    return "Invalid castle answer response. Refresh the radar.";
}

static void on_radar_message(cJSON *message) {
    const char *event = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(message, "event"));
    if (event) {
        const cJSON *payload = cJSON_GetObjectItemCaseSensitive(message, "payload");
        bool equip_or_attack = strcmp(event, MEMBER4_EVENT_CASTLE_UPDATED) == 0;
        pthread_mutex_lock(&radar_mutex);
        if (equip_or_attack || strcmp(event, EVENT_CASTLE_OCCUPIED) == 0) {
            apply_castle_update(cJSON_GetObjectItemCaseSensitive(payload, "castle"), 0);
            int actor;
            if (equip_or_attack && read_integer(payload, "actor_team_id", 1, &actor) && actor == radar.team_id) {
                radar.stock_ready = false;
                radar.stock_dirty = true;
            }
        } else if (live_mode && strcmp(event, EVENT_GAME_STARTED) == 0) {
            memset(radar.castles, 0, sizeof(radar.castles));
            radar.question = (RadarQuestion){0};
            radar.match_running = true;
            radar.team_id = 0;
            radar.castles_ready = false;
            radar.stock_ready = false;
            radar.refresh_needed = true;
        } else if (live_mode && strcmp(event, EVENT_MATCH_RESULT) == 0) {
            radar.match_running = false;
            radar.refresh_needed = false;
            radar.stock_dirty = false;
            radar.stock_ready = false;
            radar.question = (RadarQuestion){0};
            snprintf(radar.status, sizeof(radar.status), "Match ended. See MATCH_RESULT in the terminal.");
        }
        pthread_mutex_unlock(&radar_mutex);
        if (live_mode && !equip_or_attack && strcmp(event, EVENT_CASTLE_OCCUPIED) != 0) {
            if (strcmp(event, EVENT_RESOURCE_TICK) != 0) {
                char *json = cJSON_PrintUnformatted(payload);
                printf("[EVENT %s] %s\n", event, json ? json : "");
                free(json);
            }
        }
        return;
    }

    int status;
    /* Events do not consume the one outstanding request. The transport
     * does not attach request IDs, so the pending command selects the parser. */
    if (!read_integer(message, "status", 100, &status)) return;

    pthread_mutex_lock(&radar_mutex);
    if (radar.waiting) {
        const cJSON *data = cJSON_GetObjectItemCaseSensitive(message, "data");
        if (radar.raw_request) {
            const char *text = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(message, "msg"));
            /* The shared transport stores the login token before invoking us.
             * Omit the login payload from terminal output. */
            char *json = strcmp(radar.command, CMD_LOGIN) == 0 ? NULL : cJSON_PrintUnformatted(data);
            printf("[REPLY %d] %s%s%s\n", status, text ? text : "", json ? " " : "", json ? json : "");
            free(json);
            if (status == STATUS_OK && strcmp(radar.command, CMD_BUY_ITEM) == 0) {
                radar.stock_ready = false;
                radar.stock_dirty = true;
            }
            radar.raw_request = false;
        } else if (strcmp(radar.command, CMD_LIST_MEMBERS) == 0) {
            if (status != STATUS_OK || !read_integer(data, "team_id", 1, &radar.team_id)) {
                radar.refresh_needed = false;
                snprintf(radar.status, sizeof(radar.status), "Join a team in this match to use the radar.");
            }
        } else if (status == STATUS_OK && strcmp(radar.command, CMD_GET_RESOURCES) == 0) {
            bool valid = apply_stock_reply(data);
            radar.stock_ready = valid && !radar.stock_dirty;
            if (valid && radar.castles_ready && !radar.stock_dirty && !radar.status[0]) {
                snprintf(radar.status, sizeof(radar.status), "Castles and team stock are up to date.");
            } else if (!valid) {
                snprintf(radar.status, sizeof(radar.status), "Invalid team stock. Refresh all to try again.");
            }
        } else if (status == STATUS_OK && strcmp(radar.command, CMD_GET_QUESTION) == 0) {
            const char *result = apply_question_reply(data);
            snprintf(radar.status, sizeof(radar.status), "%s", result);
        } else if (status == STATUS_OK && strcmp(radar.command, CMD_SUBMIT_ANSWER) == 0) {
            const char *result = apply_answer_reply(data);
            snprintf(radar.status, sizeof(radar.status), "%s", result);
        } else if (status == STATUS_OK && radar.requested_item) {
            bool attack = strcmp(radar.command, CMD_ATTACK_CASTLE) == 0;
            const cJSON *destroyed = cJSON_GetObjectItemCaseSensitive(data, "destroyed_layer");
            char wall[sizeof(((DefLayer *)0)->item_name)];
            int defense, stock;
            radar.stock_ready = false;
            radar.stock_dirty = true;
            /* Only the reply to our own command supplies stock. A peer's
             * event can advance the snapshot without consuming this reply. */
            if ((!attack || (read_text(destroyed, "item", wall, sizeof(wall)) &&
                             read_integer(destroyed, "def", 1, &defense))) &&
                read_integer(data, "stock_remaining", 0, &stock) &&
                apply_castle_update(cJSON_GetObjectItemCaseSensitive(data, "castle"), radar.requested_id)) {
                if (attack) {
                    snprintf(radar.status, sizeof(radar.status),
                             "Destroyed %s (DEF %d). %s stock remaining: %d.",
                             wall, defense, radar.requested_item, stock);
                } else {
                    snprintf(radar.status, sizeof(radar.status), "Wall equipped: %s. Team stock remaining: %d.",
                             radar.requested_item, stock);
                }
            } else {
                snprintf(radar.status, sizeof(radar.status), "Invalid castle update response. Refresh the radar.");
            }
        } else if (status == STATUS_OK) {
            bool valid = apply_radar_reply(message, radar.requested_id);
            if (!radar.requested_id) {
                radar.castles_ready = valid;
                radar.stock_dirty = valid;
            }
            snprintf(radar.status, sizeof(radar.status), "%s",
                     valid ? (radar.requested_id ? "Castle information is up to date." : "")
                           : "Invalid castle snapshot. Refresh all to try again.");
        } else {
            const char *error = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(message, "msg"));
            bool stale = status == MEMBER4_STATUS_STALE;
            bool already_captured = status == MEMBER4_STATUS_ALREADY_CAPTURED;
            bool wall_state_changed = status == MEMBER4_STATUS_WALL_STATE;
            if (stale || wall_state_changed || status == MEMBER4_STATUS_OUT_OF_STOCK) {
                radar.refresh_needed = true;
            }
            if (strcmp(radar.command, CMD_SUBMIT_ANSWER) == 0 &&
                (stale || already_captured || wall_state_changed ||
                 status == MEMBER4_STATUS_CASTLE_PERMISSION || status == STATUS_FORBIDDEN)) {
                /* A lost race may be reported before its snapshot arrives.
                 * Hide the old choices immediately on rejection. */
                radar.question = (RadarQuestion){0};
            }
            if (already_captured && error) {
                snprintf(radar.status, sizeof(radar.status), "%s", error);
            } else {
                const cJSON *attack = cJSON_GetObjectItemCaseSensitive(data, "attack");
                const cJSON *defense = cJSON_GetObjectItemCaseSensitive(data, "outer_layer_def");
                if (status == MEMBER4_STATUS_INSUFFICIENT_ATK && cJSON_IsNumber(attack) && cJSON_IsNumber(defense)) {
                    snprintf(radar.status, sizeof(radar.status), "Server %d: %s (ATK %d, outer wall DEF %d)",
                             status, error ? error : "Weapon is too weak.", attack->valueint, defense->valueint);
                } else {
                    snprintf(radar.status, sizeof(radar.status), "Server %d: %s", status,
                             error ? error : "Castle request failed.");
                }
            }
        }
        radar.waiting = false;
        radar.requested_item = NULL;
    }
    pthread_mutex_unlock(&radar_mutex);
}

static void send_castle_request(const char *command, int id, const char *item, uint64_t revision, int answer) {
    bool question = strcmp(command, CMD_GET_QUESTION) == 0;
    bool submit = strcmp(command, CMD_SUBMIT_ANSWER) == 0;
    bool stock = strcmp(command, CMD_GET_RESOURCES) == 0;
    bool refresh = stock || strcmp(command, CMD_GET_CASTLE_INFO) == 0;
    char question_id[MEMBER4_QUESTION_ID_CAPACITY];
    if (submit) member4_question_id(question_id, id, revision);
    cJSON *request = cJSON_CreateObject();
    cJSON *data = request ? cJSON_AddObjectToObject(request, "data") : NULL;
    if (!data || !cJSON_AddStringToObject(request, "cmd", command) ||
        (!live_mode && !cJSON_AddStringToObject(request, "token", demo_token)) ||
        (id && !cJSON_AddNumberToObject(data, "castle_id", id)) ||
        ((question || submit) && !cJSON_AddStringToObject(data, "scope", MEMBER4_CASTLE_SCOPE)) ||
        (submit && (!cJSON_AddStringToObject(data, "question_id", question_id) ||
                    !cJSON_AddNumberToObject(data, "answer", answer))) ||
        (item && (!cJSON_AddStringToObject(data, "item", item) ||
                  !cJSON_AddNumberToObject(data, "expected_revision", (double)revision)))) {
        cJSON_Delete(request);
        pthread_mutex_lock(&radar_mutex);
        snprintf(radar.status, sizeof(radar.status), "Could not create the castle request.");
        pthread_mutex_unlock(&radar_mutex);
        return;
    }

    /* Publish the expected reply before sending. The request remains ours;
     * the receiver copies incoming JSON fields before the callback returns. */
    pthread_mutex_lock(&radar_mutex);
    bool send = radar.connected && !radar.waiting &&
                (refresh || (radar.castles_ready && radar.stock_ready && !radar.refresh_needed));
    if (send && revision && radar.castles[id - 1].revision != revision) {
        send = false;
        snprintf(radar.status, sizeof(radar.status), "The castle changed. Check its current status and try again.");
    }
    if (send) {
        radar.waiting = true;
        radar.requested_id = id;
        radar.command = command;
        radar.requested_item = item;
        radar.requested_revision = revision;
        radar.request_started = monotonic_seconds();
        if (stock) radar.stock_dirty = false;
        if (!stock && refresh && !id) {
            radar.castles_ready = false;
            radar.stock_ready = false;
            radar.refresh_needed = false;
        }
        if (question) radar.question = (RadarQuestion){0};
    }
    pthread_mutex_unlock(&radar_mutex);
    if (send) client_send_command(request);
    cJSON_Delete(request);
}

static void request_castle(const char *command, int id, const char *item, uint64_t revision) {
    send_castle_request(command, id, item, revision, 0);
}

static void *receive_radar(void *unused) {
    client_receiver_thread(unused);
    pthread_mutex_lock(&radar_mutex);
    radar.connected = false;
    radar.waiting = false;
    radar.castles_ready = false;
    radar.stock_ready = false;
    radar.question = (RadarQuestion){0};
    snprintf(radar.status, sizeof(radar.status), "Disconnected. Reconnect to refresh castles and team stock.");
    pthread_mutex_unlock(&radar_mutex);
    return NULL;
}

static void close_connection(void) {
    if (radar_fd < 0) return;
    /* Shutdown wakes recv. Join before resetting shared transport state. */
    shutdown(radar_fd, SHUT_RDWR);
    pthread_join(receiver, NULL);
    client_disconnect();
    radar_fd = -1;
}

static void reconnect_radar(int port) {
    close_connection();
    radar_fd = client_connect(radar_host, port);
    /* Revisions are monotonic within a server process. Start with an empty
     * cache on a new connection because the server may have restarted. */
    radar = (RadarState){.team_id = live_mode ? 0 : demo_team_id};
    if (radar_fd < 0) {
        snprintf(radar.status, sizeof(radar.status), "Could not connect. Try reconnecting.");
        return;
    }
    radar.connected = true;
    if (pthread_create(&receiver, NULL, receive_radar, NULL) != 0) {
        client_disconnect();
        radar_fd = -1;
        radar.connected = false;
        snprintf(radar.status, sizeof(radar.status), "Could not start the receiver. Try reconnecting.");
        return;
    }
    if (live_mode) {
        puts("Connected to the game server. Log in with send LOGIN.");
    } else {
        request_castle(CMD_GET_CASTLE_INFO, 0, NULL, 0);
    }
}

/* The terminal and radar use the same socket and one outstanding response.
 * A live request relies on the authenticated token owned by net_client. */
static bool send_live_request(const char *command, cJSON *data, bool raw) {
    cJSON *request = cJSON_CreateObject();
    if (!request || !cJSON_AddStringToObject(request, "cmd", command) ||
        !cJSON_AddItemToObject(request, "data", data)) {
        cJSON_Delete(data);
        cJSON_Delete(request);
        return false;
    }
    pthread_mutex_lock(&radar_mutex);
    bool send = radar.connected && !radar.waiting;
    if (send) {
        radar.waiting = true;
        radar.raw_request = raw;
        if (raw) snprintf(radar.raw_command, sizeof(radar.raw_command), "%s", command);
        radar.command = raw ? radar.raw_command : command;
        radar.request_started = monotonic_seconds();
    }
    pthread_mutex_unlock(&radar_mutex);
    if (send) client_send_command(request);
    cJSON_Delete(request);
    return send;
}

static void service_connection(void) {
    RadarState frame = radar_frame();
    if (!frame.connected) {
        close_connection();
    } else if (frame.waiting && monotonic_seconds() - frame.request_started >= REPLY_TIMEOUT_SEC) {
        /* Responses have no correlation ID. After timeout, discard the whole
         * connection so a late reply cannot be mistaken for a new command.
         * A mutation may already have committed, so never replay it. */
        close_connection();
        snprintf(radar.status, sizeof(radar.status), "Request timed out. Reconnect to check the result.");
    } else if (!frame.waiting && live_mode && frame.match_running && frame.refresh_needed && !frame.team_id) {
        cJSON *data = cJSON_CreateObject();
        if (data) send_live_request(CMD_LIST_MEMBERS, data, false);
    } else if (!frame.waiting && frame.refresh_needed) {
        request_castle(CMD_GET_CASTLE_INFO, 0, NULL, 0);
    } else if (!frame.waiting && frame.stock_dirty && frame.castles_ready &&
               (!live_mode || frame.match_running)) {
        request_castle(CMD_GET_RESOURCES, 0, NULL, 0);
    }
}

static const char *owner_label(const RadarCastle *castle, char *fallback, size_t size) {
    if (castle->owner_name[0]) return castle->owner_name;
    if (castle->owner_team_id < 0) return "Neutral";
    snprintf(fallback, size, "Team %d", castle->owner_team_id);
    return fallback;
}

static int draw_question(const RadarQuestion *question, int answer, bool enabled) {
    /* Wrap within the detail panel, including a long word without spaces. */
    const char *remaining = question->prompt;
    int y = 382;
    while (*remaining) {
        char line[MEMBER4_PROMPT_CAPACITY];
        strcpy(line, remaining);
        size_t length = strlen(line);
        while (length > 1 && MeasureText(line, 21) > 880) line[--length] = '\0';
        if (remaining[length]) {
            char *last_space = strrchr(line, ' ');
            if (last_space && (size_t)(last_space - line) >= length * 3 / 4) {
                *last_space = '\0';
                length = (size_t)(last_space - line);
            }
        }
        ui_text(58, y, 21, UI_TEXT, line);
        y += 23;
        remaining += length;
        remaining += strspn(remaining, " ");
    }

    /* Choose first, then submit explicitly. Local selection never changes
     * the opening ID stored in the selected snapshot. */
    y += 4;
    for (int i = 0; i < MEMBER4_CHOICE_COUNT; ++i) {
        if (ui_button((Rectangle){58, (float)y + 27 * i, 694, 25},
                      TextFormat("%c. %s", 'A' + i, question->choices[i]), enabled, answer == i)) {
            answer = i;
        }
    }
    return answer;
}

static void draw_detail(const RadarCastle *castle, int id, bool show_question) {
    ui_panel((Rectangle){32, 246, 936, 368});
    ui_text(58, 270, 25, UI_TEXT, TextFormat("Castle %d defenses", id));
    if (castle->revision == 0) {
        ui_text(58, 324, 19, UI_MUTED, "Waiting for castle information.");
        return;
    }

    char fallback[32];
    ui_text(58, 307, 19, UI_TEXT, TextFormat("Owner: %s", owner_label(castle, fallback, sizeof(fallback))));
    ui_text(372, 308, 18, UI_TEXT, TextFormat("Total DEF: %d", castle->defense));
    ui_text(589, 308, 18, UI_TEXT, TextFormat("Layers: %d / %d", castle->layer_count, MAX_DEF_LAYERS));
    ui_text(58, 343, 17, castle->question_open ? UI_OK : UI_ACCENT,
            castle->question_open ? "Question open" : "Question protected by walls");
    if (castle->layer_count == 0) {
        if (!show_question) ui_text(58, 396, 19, UI_MUTED, "No defensive walls.");
        return;
    }

    ui_text(58, 382, 17, UI_MUTED, "Wall layers from outside to inside");
    for (int i = 0; i < castle->layer_count; ++i) {
        int y = 411 + i * 23;
        const DefLayer *layer = &castle->layers[i];
        ui_text(58, y, 17, UI_TEXT, layer->item_name);
        ui_text(372, y, 17, UI_TEXT, TextFormat("DEF %d", layer->def_value));
        if (i == 0) ui_text(589, y, 17, UI_ACCENT, "Outermost wall");
    }
}

static bool run_radar_window(int port) {
    bool red = demo_team_id == MEMBER4_RADAR_DEMO_RED_TEAM_ID;
    InitWindow(RADAR_WIDTH, RADAR_HEIGHT, red ? "Castle Radar - Red Team" : "Castle Radar");
    if (!IsWindowReady()) {
        fprintf(stderr, "Could not open the Castle Radar window.\n");
        return false;
    }
    SetTargetFPS(60);
    int selected = 1;
    size_t selected_wall = 0;
    size_t selected_weapon = 0;
    int answer = -1;
    uint64_t answer_revision = 0;
    while (!WindowShouldClose()) {
        service_connection();
        RadarState frame = radar_frame();
        bool idle = frame.connected && !frame.waiting;
        bool can_request = idle && frame.castles_ready && frame.stock_ready && !frame.refresh_needed &&
                           (!live_mode || frame.match_running);
        if (!frame.connected) answer = -1;

        BeginDrawing();
        ClearBackground(UI_BG);
        ui_text(32, 30, 36, UI_TEXT, "Castle Radar");
        if (live_mode) {
            ui_text(32, 72, 16, UI_MUTED, TextFormat("Live match | Team %d", frame.team_id));
        } else {
            ui_text(32, 72, 16, UI_MUTED, red ? "Playing as Red Team" : "Playing as Blue Team");
        }
        const char *refresh_label = frame.connected ? "Refresh all" : live_mode ? "Back to terminal" : "Reconnect";
        bool can_refresh = !frame.waiting && (!live_mode || !frame.connected || frame.match_running);
        if (ui_button((Rectangle){814, 31, 154, 40}, refresh_label, can_refresh, false)) {
            if (frame.connected) request_castle(CMD_GET_CASTLE_INFO, 0, NULL, 0);
            else if (!live_mode) reconnect_radar(port);
            else {
                CloseWindow();
                return true;
            }
        }

        for (int i = 0; i < CASTLE_COUNT; ++i) {
            int x = 32 + i * 318;
            const RadarCastle *castle = &frame.castles[i];
            ui_panel((Rectangle){(float)x, 100, 300, 126});
            if (ui_button((Rectangle){(float)x + 12, 112, 276, 39}, TextFormat("Castle %d", i + 1),
                          idle && frame.castles_ready && frame.stock_ready, selected == i + 1)) {
                selected = i + 1;
                request_castle(CMD_GET_CASTLE_INFO, selected, NULL, 0);
            }
            if (castle->revision != 0) {
                char fallback[32];
                ui_text(x + 15, 165, 18, UI_TEXT, owner_label(castle, fallback, sizeof(fallback)));
                ui_text(x + 15, 193, 17, UI_MUTED, TextFormat("DEF %d", castle->defense));
            } else {
                ui_text(x + 15, 165, 18, UI_MUTED, "No snapshot yet");
            }
        }

        const RadarCastle *castle = &frame.castles[selected - 1];
        /* A newer public snapshot hides a question from the previous opening
         * even when the castle has already reopened since the last frame. */
        bool show_question = castle->question_open && frame.question.castle_id == selected &&
                             frame.question.revision == castle->revision;
        if (!show_question || answer_revision != castle->revision) answer = -1;
        draw_detail(castle, selected, show_question);
        /* Live mode reads the active team's ID from LIST_MEMBERS. The server
         * still checks the session roster, ownership, revision and stock. */
        if (castle->revision && castle->owner_team_id == frame.team_id) {
            ui_text(765, 381, 17, UI_MUTED, "Choose a wall");
            for (size_t i = 0; i < sizeof(walls) / sizeof(*walls); ++i) {
                const char *label = frame.stock_ready
                    ? TextFormat("%s (%d)", walls[i].label, frame.stock[walls[i].id]) : walls[i].label;
                if (ui_button((Rectangle){765, 406 + 36 * (float)i, 177, 30}, label,
                              can_request, selected_wall == i)) {
                    selected_wall = i;
                }
            }
            if (ui_button((Rectangle){765, 557, 177, 38}, "Equip wall",
                          can_request && castle->layer_count < MAX_DEF_LAYERS &&
                          frame.stock[walls[selected_wall].id] > 0, false)) {
                request_castle(CMD_EQUIP_DEFENSE, selected, walls[selected_wall].item, castle->revision);
            }
        } else if (castle->revision && castle->layer_count > 0) {
            ui_text(765, 381, 17, UI_MUTED, "Choose a weapon");
            for (size_t i = 0; i < sizeof(weapons) / sizeof(*weapons); ++i) {
                const char *label = TextFormat("%s  ATK %d", weapons[i].label, weapons[i].attack);
                if (ui_button((Rectangle){765, 406 + 36 * (float)i, 177, 30}, label,
                              can_request, selected_weapon == i)) {
                    selected_weapon = i;
                }
            }
            int outer_def = castle->layers[0].def_value;
            ui_text(765, 540, 15, UI_MUTED, frame.stock_ready
                    ? TextFormat("In stock: %d", frame.stock[weapons[selected_weapon].id]) : "Stock unavailable");
            ui_text(765, 521, 17, weapons[selected_weapon].attack < outer_def ? UI_ACCENT : UI_OK,
                    TextFormat("Outer wall DEF %d", outer_def));
            /* Allow weaker choices so the server can report the exact reason
             * for refusal without consuming a weapon. */
            if (ui_button((Rectangle){765, 557, 177, 38}, "Attack outer wall",
                          can_request && frame.stock[weapons[selected_weapon].id] > 0, false)) {
                request_castle(CMD_ATTACK_CASTLE, selected, weapons[selected_weapon].item, castle->revision);
            }
        } else if (show_question) {
            answer_revision = castle->revision;
            answer = draw_question(&frame.question, answer, can_request);
            if (ui_button((Rectangle){765, 557, 177, 38}, "Submit answer", can_request && answer >= 0, false)) {
                send_castle_request(CMD_SUBMIT_ANSWER, selected, NULL, castle->revision, answer);
            }
        } else if (castle->question_open &&
                   ui_button((Rectangle){765, 557, 177, 38}, "Open question", can_request, false)) {
            request_castle(CMD_GET_QUESTION, selected, NULL, castle->revision);
        }
        const char *waiting = "Requesting castle information...";
        if (frame.requested_item) {
            waiting = strcmp(frame.command, CMD_ATTACK_CASTLE) == 0 ? "Attacking outer wall..." : "Equipping wall...";
        } else if (frame.waiting && strcmp(frame.command, CMD_GET_QUESTION) == 0) {
            waiting = "Requesting castle question...";
        } else if (frame.waiting && strcmp(frame.command, CMD_SUBMIT_ANSWER) == 0) {
            waiting = "Submitting castle answer...";
        } else if (frame.waiting && strcmp(frame.command, CMD_GET_RESOURCES) == 0) {
            waiting = "Refreshing private team stock...";
        }
        ui_text(32, 634, 17, UI_MUTED, frame.waiting ? waiting : frame.status);
        EndDrawing();
    }
    CloseWindow();
    return true;
}

static void print_castle(int id, const RadarCastle *castle) {
    char fallback[32];
    printf("Castle %d | %s | DEF %d | revision %" PRIu64 " | %s",
           id, owner_label(castle, fallback, sizeof(fallback)), castle->defense,
           castle->revision, castle->question_open ? "question open" : "walls (outside first)");
    for (int i = 0; i < castle->layer_count; ++i) {
        printf(" | %s (%d)", castle->layers[i].item_name, castle->layers[i].def_value);
    }
    putchar('\n');
}

static void print_terminal_changes(const RadarState *frame, const RadarState *previous) {
    for (int i = 0; i < CASTLE_COUNT; ++i) {
        const RadarCastle *castle = &frame->castles[i];
        if (castle->revision && castle->revision != previous->castles[i].revision) print_castle(i + 1, castle);
    }
    if (frame->stock_ready && (!previous->stock_ready ||
        memcmp(frame->stock, previous->stock, sizeof(frame->stock)) != 0)) {
        printf("Team stock:");
        for (size_t i = 0; i < sizeof(walls) / sizeof(*walls); ++i) {
            printf(" %s=%d", walls[i].item, frame->stock[walls[i].id]);
        }
        for (size_t i = 0; i < sizeof(weapons) / sizeof(*weapons); ++i) {
            printf(" %s=%d", weapons[i].item, frame->stock[weapons[i].id]);
        }
        putchar('\n');
    }
    if (frame->question.castle_id &&
        (frame->question.revision != previous->question.revision || !previous->question.castle_id)) {
        const RadarQuestion *question = &frame->question;
        printf("Castle %d: %s\n", question->castle_id, question->prompt);
        for (int i = 0; i < MEMBER4_CHOICE_COUNT; ++i) printf("%c. %s\n", 'A' + i, question->choices[i]);
    }
    if (!frame->waiting && frame->status[0] &&
        (previous->waiting || strcmp(frame->status, previous->status) != 0)) puts(frame->status);
}

static void terminal_help(void) {
    if (live_mode) {
        puts("Live commands: send <COMMAND> <JSON object>");
        puts("  send LOGIN {\"username\":\"alice\",\"password\":\"example\"}");
        puts("  send LIST_LOBBIES {} | send START_GAME {} | send BUY_ITEM {\"item\":\"fence\"}");
        if (allow_window) puts("  radar opens the castle window after the match starts.");
    }
    puts("Commands: refresh | reconnect | castle_info [id] | question <id> | answer <id> <A-D>");
    puts("          castle_equip <id> <wall> | castle_attack <id> <weapon> | help | quit");
}

static void run_live_command(const char *line) {
    char command[32];
    int data_offset = 0;
    if (sscanf(line, "send %31[A-Z_] %n", command, &data_offset) != 1 || !data_offset) {
        puts("Use send <COMMAND> <JSON object>.");
        return;
    }
    cJSON *data = cJSON_ParseWithOpts(line + data_offset, NULL, true);
    if (!cJSON_IsObject(data)) {
        cJSON_Delete(data);
        puts("Supply a JSON object for data, even if empty.");
        return;
    }
    if (!send_live_request(command, data, true)) puts("Could not send the command.");
}

static bool run_terminal_command(const char *line, int port, const RadarState *frame) {
    char command[32], id_text[16], arg[32], extra[2];
    int count = sscanf(line, "%31s %15s %31s %1s", command, id_text, arg, extra);
    if (count < 1) return true;
    if (count == 1 && strcmp(command, "quit") == 0) return false;
    if (count == 1 && strcmp(command, "help") == 0) {
        terminal_help();
        return true;
    }
    if (count == 1 && strcmp(command, "reconnect") == 0) {
        reconnect_radar(port);
        return true;
    }
    if (!frame->connected || frame->waiting) {
        puts(frame->connected ? "Wait for the current response." : "Disconnected. Use reconnect.");
        return true;
    }
    if (live_mode && strcmp(command, "send") == 0) {
        run_live_command(line);
        return true;
    }
    if (live_mode && count == 1 && strcmp(command, "radar") == 0 && allow_window) {
        if (!frame->match_running || !frame->castles_ready || !frame->stock_ready) {
            puts("Wait for the match and radar data before opening the window.");
        } else if (!run_radar_window(port)) {
            puts("The radar window could not open. Terminal commands are available.");
        }
        return true;
    }
    if (live_mode && !frame->match_running) {
        puts("Join a team and wait for the match to start.");
        return true;
    }
    if (count == 1 && (strcmp(command, "refresh") == 0 || strcmp(command, "castle_info") == 0)) {
        request_castle(CMD_GET_CASTLE_INFO, 0, NULL, 0);
        return true;
    }
    if (!frame->castles_ready || !frame->stock_ready || frame->refresh_needed) {
        puts("Team stock or castle information is unavailable. Use refresh.");
        return true;
    }
    int id = count >= 2 ? member4_parse_port(id_text) : 0;
    if (id < 1 || id > CASTLE_COUNT) {
        puts("Choose a castle ID from 1 to 3. Use help for commands.");
        return true;
    }
    uint64_t revision = frame->castles[id - 1].revision;
    if (count == 2 && strcmp(command, "castle_info") == 0) {
        request_castle(CMD_GET_CASTLE_INFO, id, NULL, 0);
        /* Also display a cached castle when the server returns the same revision. */
        print_castle(id, &frame->castles[id - 1]);
    } else if (count == 2 && strcmp(command, "question") == 0) {
        request_castle(CMD_GET_QUESTION, id, NULL, revision);
    } else if (count == 3 && strcmp(command, "answer") == 0 && strlen(arg) == 1 &&
               arg[0] >= 'A' && arg[0] <= 'D') {
        if (frame->question.castle_id != id || frame->question.revision != revision) {
            puts("Open the current question before answering.");
        } else {
            send_castle_request(CMD_SUBMIT_ANSWER, id, NULL, revision, arg[0] - 'A');
        }
    } else if (count == 3 && (strcmp(command, "castle_equip") == 0 || strcmp(command, "castle_attack") == 0)) {
        /* send_castle_request copies the JSON immediately. Keep a static item
         * name for the asynchronous reply and reject misspelled shortcuts. */
        const char *item = NULL;
        bool equip = strcmp(command, "castle_equip") == 0;
        if (equip) {
            for (size_t i = 0; i < sizeof(walls) / sizeof(*walls); ++i) {
                if (strcmp(arg, walls[i].item) == 0) item = walls[i].item;
            }
        } else {
            for (size_t i = 0; i < sizeof(weapons) / sizeof(*weapons); ++i) {
                if (strcmp(arg, weapons[i].item) == 0) item = weapons[i].item;
            }
        }
        if (item) request_castle(equip ? CMD_EQUIP_DEFENSE : CMD_ATTACK_CASTLE, id, item, revision);
        else puts("Unknown item. Use an item name from the team stock.");
    } else {
        terminal_help();
    }
    return true;
}

static bool run_radar_terminal(int port) {
    /* poll keeps receiving events while the user is idle. Unbuffered stdin
     * keeps piped commands visible to poll when they arrive together. */
    setvbuf(stdin, NULL, _IONBF, 0);
    setvbuf(stdout, NULL, _IOLBF, 0);
    if (live_mode) puts("Castle Wars - live server");
    else printf("Castle Radar - %s Team\n", demo_team_id == MEMBER4_RADAR_DEMO_RED_TEAM_ID ? "Red" : "Blue");
    terminal_help();
    RadarState previous = {0};
    struct pollfd input = {.fd = 0, .events = POLLIN};
    for (;;) {
        service_connection();
        RadarState frame = radar_frame();
        print_terminal_changes(&frame, &previous);
        previous = frame;
        int ready = poll(&input, 1, 100);
        if (ready < 0 && errno != EINTR) return false;
        if (ready <= 0) continue;
        char line[1024];
        if (!fgets(line, sizeof(line), stdin)) return true;
        if (!strchr(line, '\n') && !feof(stdin)) {
            int c;
            do { c = getchar(); } while (c != '\n' && c != EOF);
            puts("Command is too long.");
        } else {
            /* A reply may arrive while poll waits for the next command. */
            frame = radar_frame();
            if (!run_terminal_command(line, port, &frame)) return true;
        }
    }
}

int main(int argc, char **argv) {
    int port = MEMBER4_RADAR_DEMO_PORT;
    int next = 1;
    bool red = false, terminal = false;
    if (argc > next && strcmp(argv[next], "--live") == 0) {
        live_mode = true;
        port = 8888;
        ++next;
        if (argc > next && argv[next][0] != '-') radar_host = argv[next++];
    }
    if (argc > next && argv[next][0] != '-') port = member4_parse_port(argv[next++]);
    for (; next < argc; ++next) {
        if (strcmp(argv[next], "--red") == 0 && !red && !live_mode) red = true;
        else if (strcmp(argv[next], "--terminal") == 0 && !terminal) terminal = true;
        else port = 0;
    }
    if (!port) {
        fprintf(stderr, "Usage: %s [port] [--red] [--terminal]\n"
                        "       %s --live [ipv4] [port] [--terminal]\n", argv[0], argv[0]);
        return EXIT_FAILURE;
    }
    if (red) {
        demo_team_id = MEMBER4_RADAR_DEMO_RED_TEAM_ID;
        demo_token = MEMBER4_RADAR_DEMO_RED_TOKEN;
    }

    signal(SIGPIPE, SIG_IGN);
    allow_window = live_mode && !terminal;
    if (live_mode) setvbuf(stdout, NULL, _IOLBF, 0);
    client_set_message_handler(on_radar_message);
    reconnect_radar(port);
    bool displayed = terminal || live_mode ? run_radar_terminal(port) : run_radar_window(port);
    close_connection();
    return displayed ? EXIT_SUCCESS : EXIT_FAILURE;
}
