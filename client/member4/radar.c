#include <limits.h>
#include <pthread.h>
#include <signal.h>
#include <stdio.h>
#include <string.h>
#include <sys/socket.h>

#include "../../common/member4_radar.h"
#include "../../server/game_state.h"
#include "../net_client.h"
#include "../ui/widgets.h"

#define RADAR_WIDTH 1000
#define RADAR_HEIGHT 665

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
    int requested_id; /* Zero requests all castles. */
    const char *command;
    const char *requested_item; /* Points to a static wall or weapon choice. */
    uint64_t requested_revision;
    char status[160];
} RadarState;

static pthread_mutex_t radar_mutex = PTHREAD_MUTEX_INITIALIZER;
static RadarState radar = {.status = "Connecting to the server..."};
static int demo_team_id = MEMBER4_RADAR_DEMO_TEAM_ID;
static const char *demo_token = MEMBER4_RADAR_DEMO_TOKEN;

static const struct {
    const char *item;
    const char *label;
} walls[] = {
    {"fence", "Fence"},
    {"wood_wall", "Wood wall"},
    {"stone_wall", "Stone wall"},
    {"legend_wall", "Legend wall"},
};

static const struct {
    const char *item;
    const char *label;
    int attack;
} weapons[] = {
    {"ballista", "Ballista", 1000},
    {"catapult", "Catapult", 3000},
    {"cannon", "Cannon", 8000},
};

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
    return true;
}

/* The network callback holds radar_mutex. Accept snapshots from peers even
 * while our own request is pending, using revision to resolve delivery order. */
static bool apply_castle_update(const cJSON *object, int requested_id) {
    RadarCastle update = {0};
    int id;
    if (!read_integer(object, "castle_id", 1, &id) || id > CASTLE_COUNT ||
        (requested_id && id != requested_id) || !read_castle(object, &update)) return false;
    if (update.revision > radar.castles[id - 1].revision) radar.castles[id - 1] = update;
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
    if (event && (strcmp(event, MEMBER4_EVENT_CASTLE_UPDATED) == 0 ||
                  strcmp(event, EVENT_CASTLE_OCCUPIED) == 0)) {
        const cJSON *payload = cJSON_GetObjectItemCaseSensitive(message, "payload");
        pthread_mutex_lock(&radar_mutex);
        apply_castle_update(cJSON_GetObjectItemCaseSensitive(payload, "castle"), 0);
        pthread_mutex_unlock(&radar_mutex);
        return;
    }

    int status;
    /* Events do not consume the one outstanding request. The transport
     * does not attach request IDs, so the pending command selects the parser. */
    if (!read_integer(message, "status", 100, &status)) return;

    pthread_mutex_lock(&radar_mutex);
    if (radar.waiting) {
        if (status == STATUS_OK && strcmp(radar.command, CMD_GET_QUESTION) == 0) {
            const char *result = apply_question_reply(cJSON_GetObjectItemCaseSensitive(message, "data"));
            snprintf(radar.status, sizeof(radar.status), "%s", result);
        } else if (status == STATUS_OK && strcmp(radar.command, CMD_SUBMIT_ANSWER) == 0) {
            const char *result = apply_answer_reply(cJSON_GetObjectItemCaseSensitive(message, "data"));
            snprintf(radar.status, sizeof(radar.status), "%s", result);
        } else if (status == STATUS_OK && radar.requested_item) {
            const cJSON *data = cJSON_GetObjectItemCaseSensitive(message, "data");
            bool attack = strcmp(radar.command, CMD_ATTACK_CASTLE) == 0;
            const cJSON *destroyed = cJSON_GetObjectItemCaseSensitive(data, "destroyed_layer");
            char wall[sizeof(((DefLayer *)0)->item_name)];
            int defense, stock;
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
            const char *result = apply_radar_reply(message, radar.requested_id)
                                     ? "Choose a castle to inspect its defenses."
                                     : "The server returned an invalid castle snapshot.";
            snprintf(radar.status, sizeof(radar.status), "%s", result);
        } else {
            const char *error = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(message, "msg"));
            if (strcmp(radar.command, CMD_SUBMIT_ANSWER) == 0 &&
                (status == STATUS_CONFLICT || status == STATUS_FORBIDDEN)) {
                /* A lost race may be reported before its snapshot arrives.
                 * Hide the old choices immediately on rejection. */
                radar.question = (RadarQuestion){0};
            }
            snprintf(radar.status, sizeof(radar.status), "Server %d: %s", status,
                     error ? error : "Castle request failed.");
        }
        radar.waiting = false;
    }
    pthread_mutex_unlock(&radar_mutex);
}

static void send_castle_request(const char *command, int id, const char *item, uint64_t revision, int answer) {
    bool question = strcmp(command, CMD_GET_QUESTION) == 0;
    bool submit = strcmp(command, CMD_SUBMIT_ANSWER) == 0;
    char question_id[MEMBER4_QUESTION_ID_CAPACITY];
    if (submit) member4_question_id(question_id, id, revision);
    cJSON *request = cJSON_CreateObject();
    cJSON *data = request ? cJSON_AddObjectToObject(request, "data") : NULL;
    if (!data || !cJSON_AddStringToObject(request, "cmd", command) ||
        !cJSON_AddStringToObject(request, "token", demo_token) ||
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
    bool send = radar.connected && !radar.waiting;
    if (send && submit && radar.castles[id - 1].revision != revision) {
        send = false;
        snprintf(radar.status, sizeof(radar.status), "The castle changed. Open the current question.");
    }
    if (send) {
        radar.waiting = true;
        radar.requested_id = id;
        radar.command = command;
        radar.requested_item = item;
        radar.requested_revision = revision;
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
    radar.question = (RadarQuestion){0};
    snprintf(radar.status, sizeof(radar.status), "Disconnected from the server.");
    pthread_mutex_unlock(&radar_mutex);
    return NULL;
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

static bool run_radar_window(void) {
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
    request_castle(CMD_GET_CASTLE_INFO, 0, NULL, 0);
    while (!WindowShouldClose()) {
        pthread_mutex_lock(&radar_mutex);
        RadarState frame = radar;
        pthread_mutex_unlock(&radar_mutex);
        bool can_request = frame.connected && !frame.waiting;

        BeginDrawing();
        ClearBackground(UI_BG);
        ui_text(32, 30, 36, UI_TEXT, "Castle Radar");
        ui_text(32, 72, 16, UI_MUTED, red ? "Playing as Red Team" : "Playing as Blue Team");
        if (ui_button((Rectangle){814, 31, 154, 40}, "Refresh all", can_request, false)) {
            request_castle(CMD_GET_CASTLE_INFO, 0, NULL, 0);
        }

        for (int i = 0; i < CASTLE_COUNT; ++i) {
            int x = 32 + i * 318;
            const RadarCastle *castle = &frame.castles[i];
            ui_panel((Rectangle){(float)x, 100, 300, 126});
            if (ui_button((Rectangle){(float)x + 12, 112, 276, 39}, TextFormat("Castle %d", i + 1),
                          can_request, selected == i + 1)) {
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
        /* This standalone radar uses the fixture team's identity. The server
         * still checks the real session roster, ownership, revision and stock. */
        if (castle->revision && castle->owner_team_id == demo_team_id) {
            ui_text(765, 381, 17, UI_MUTED, "Choose a wall");
            for (size_t i = 0; i < sizeof(walls) / sizeof(*walls); ++i) {
                if (ui_button((Rectangle){765, 406 + 36 * (float)i, 177, 30}, walls[i].label,
                              can_request, selected_wall == i)) {
                    selected_wall = i;
                }
            }
            if (ui_button((Rectangle){765, 557, 177, 38}, "Equip wall",
                          can_request && castle->layer_count < MAX_DEF_LAYERS, false)) {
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
            ui_text(765, 521, 17, weapons[selected_weapon].attack < outer_def ? UI_ACCENT : UI_OK,
                    TextFormat("Outer wall DEF %d", outer_def));
            /* Allow weaker choices so the server can report the exact reason
             * for refusal without consuming a weapon. */
            if (ui_button((Rectangle){765, 557, 177, 38}, "Attack outer wall", can_request, false)) {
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
        }
        ui_text(32, 634, 17, UI_MUTED, frame.waiting ? waiting : frame.status);
        EndDrawing();
    }
    CloseWindow();
    return true;
}

int main(int argc, char **argv) {
    int port = argc >= 2 ? member4_parse_port(argv[1]) : MEMBER4_RADAR_DEMO_PORT;
    bool red = argc == 3 && strcmp(argv[2], "--red") == 0;
    if (argc > 3 || !port || (argc == 3 && !red)) {
        fprintf(stderr, "Usage: %s [port [--red]]\n", argv[0]);
        return EXIT_FAILURE;
    }
    if (red) {
        demo_team_id = MEMBER4_RADAR_DEMO_RED_TEAM_ID;
        demo_token = MEMBER4_RADAR_DEMO_RED_TOKEN;
    }

    signal(SIGPIPE, SIG_IGN);
    int fd = client_connect("127.0.0.1", port);
    if (fd < 0) {
        fprintf(stderr, "Could not connect to the castle radar server.\n");
        return EXIT_FAILURE;
    }

    radar.connected = true;
    client_set_message_handler(on_radar_message);
    pthread_t receiver;
    if (pthread_create(&receiver, NULL, receive_radar, NULL) != 0) {
        fprintf(stderr, "Could not start the radar receiver.\n");
        client_disconnect();
        return EXIT_FAILURE;
    }

    bool displayed = run_radar_window();
    /* Wake the shared socket reader before joining, then let the original
     * client close its own descriptor after the receiver has stopped. */
    shutdown(fd, SHUT_RDWR);
    pthread_join(receiver, NULL);
    client_disconnect();
    return displayed ? EXIT_SUCCESS : EXIT_FAILURE;
}
