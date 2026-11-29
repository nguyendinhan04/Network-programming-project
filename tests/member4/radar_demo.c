#include <errno.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <unistd.h>

#include "../../common/member4_radar.h"
#include "../../server/game_state.h"
#include "../../server/member4/combat_data.h"
#include "../../server/modules/combat.h"
#include "../../server/modules/economy.h"
#include "../../server/net_helpers.h"

enum { FIXTURE_LOBBY_ID = 7 };
static Lobby fixture_lobby = {.lobby_id = FIXTURE_LOBBY_ID};
static Team fixture_teams[2];

GameState g_game_state = {
    .lobbies = &fixture_lobby, .lobby_count = 1, .teams = fixture_teams,
    .state_mutex = PTHREAD_MUTEX_INITIALIZER,
};

static void prepare_demo_match(bool defended) {
    pthread_mutex_lock(&g_game_state.state_mutex);
    g_game_state.teams[0] = (Team){
        .lobby_id = FIXTURE_LOBBY_ID, .team_id = MEMBER4_RADAR_DEMO_TEAM_ID, .team_name = "Blue Team",
        .members = {"radar_guest"}, .member_count = 1,
        .stock = {
            [ITEM_FENCE] = 1, [ITEM_WOOD_WALL] = 2, [ITEM_STONE_WALL] = 1, [ITEM_LEGEND_WALL] = 1,
            [ITEM_BALLISTA] = 1, [ITEM_CATAPULT] = 1, [ITEM_CANNON] = 1,
        },
    };
    g_game_state.teams[1] = g_game_state.teams[0];
    g_game_state.teams[1].team_id = MEMBER4_RADAR_DEMO_RED_TEAM_ID;
    strcpy(g_game_state.teams[1].team_name, "Red Team");
    strcpy(g_game_state.teams[1].members[0], "radar_rival");
    g_game_state.team_count = 2;
    combat_prepare_castles(fixture_lobby.castles);

    /* Keep the equip scenarios at castles 1 and 2. Castle 3 belongs to the
     * rival team and starts with stone outside wood, to demo both ATK thresholds. */
    if (defended) {
        fixture_lobby.castles[0].owner_team_id = g_game_state.teams[0].team_id;
        Castle *castle = &fixture_lobby.castles[1];
        const ItemId items[] = {ITEM_STONE_WALL, ITEM_WOOD_WALL, ITEM_FENCE};
        castle->owner_team_id = g_game_state.teams[0].team_id;
        for (size_t i = 0; i < sizeof(items) / sizeof(items[0]); ++i) {
            const CombatItem *item = member4_combat_item(items[i]);
            DefLayer *layer = &castle->def_layers[castle->def_layer_count++];
            strcpy(layer->item_name, item->name);
            layer->def_value = item->defense;
            castle->def_total += item->defense;
        }
        fixture_lobby.castles[2].owner_team_id = g_game_state.teams[1].team_id;
        fixture_lobby.castles[2].def_layers[0] = (DefLayer){"wood_wall", 1000};
        fixture_lobby.castles[2].def_layers[1] = (DefLayer){"stone_wall", 3000};
        fixture_lobby.castles[2].def_layer_count = 2;
        fixture_lobby.castles[2].def_total = 4000;
    }
    fixture_lobby.start_time = time(NULL);
    fixture_lobby.end_time = fixture_lobby.start_time + GAME_DURATION_SEC;
    fixture_lobby.is_running = 1;
    pthread_mutex_unlock(&g_game_state.state_mutex);
}

static void dispatch_demo_request(ClientSession *session, const char *line) {
    cJSON *request = cJSON_ParseWithOpts(line, NULL, true);
    const char *token = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(request, "token"));
    const char *command = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(request, "cmd"));
    int team_index = -1;
    if (token && strcmp(token, MEMBER4_RADAR_DEMO_TOKEN) == 0) team_index = 0;
    if (token && strcmp(token, MEMBER4_RADAR_DEMO_RED_TOKEN) == 0) team_index = 1;
    const Team *team = team_index >= 0 ? &g_game_state.teams[team_index] : NULL;

    /* The fixture serves TV4 demo commands on loopback.
     * The integrated server instead validates real tokens in its normal router. */
    if (!cJSON_IsObject(request) || !command) {
        send_response(session, STATUS_BAD_REQUEST, "Expected a castle command.", NULL);
    } else if (!team || (session->state == STATE_IN_GAME && session->team_id != team->team_id)) {
        send_response(session, STATUS_UNAUTHORIZED, "Invalid radar demo token.", NULL);
    } else {
        /* Bind the first valid fixture token to the connection before it
         * participates or receives broadcasts. Subsequent requests keep it. */
        if (session->state != STATE_IN_GAME) {
            strcpy(session->username, team->members[0]);
            session->lobby_id = FIXTURE_LOBBY_ID;
            session->team_id = team->team_id;
            session->state = STATE_IN_GAME;
        }
        cJSON *data = cJSON_GetObjectItemCaseSensitive(request, "data");
        if (strcmp(command, CMD_GET_CASTLE_INFO) == 0) {
            handle_get_castle_info(session, data);
        } else if (strcmp(command, CMD_GET_RESOURCES) == 0) {
            handle_get_resources(session, data);
        } else if (strcmp(command, CMD_EQUIP_DEFENSE) == 0) {
            handle_equip_defense(session, data);
        } else if (strcmp(command, CMD_ATTACK_CASTLE) == 0) {
            handle_attack_castle(session, data);
        } else if (strcmp(command, CMD_GET_QUESTION) == 0) {
            handle_castle_question(session, data);
        } else if (strcmp(command, CMD_SUBMIT_ANSWER) == 0) {
            handle_castle_answer(session, data);
        } else {
            send_response(session, STATUS_BAD_REQUEST, "Expected a castle command.", NULL);
        }
    }
    cJSON_Delete(request);
}

static void read_demo_client(ClientSession *session) {
    int fd = session->socket_fd;
    char input[BUFFER_SIZE];
    int space = ring_buffer_free_space(&session->rx_buf);
    ssize_t received = recv(fd, input, (size_t)space, 0);
    if (received > 0) {
        ring_buffer_write(&session->rx_buf, input, (int)received);

        /* Leave room for the NUL that the shared frame reader appends after CRLF. */
        char line[BUFFER_SIZE + 1];
        while (ring_buffer_read_line(&session->rx_buf, line) > 0) {
            dispatch_demo_request(session, line);
        }
        if (ring_buffer_free_space(&session->rx_buf) > 0) return;
    } else if (received < 0 && errno == EINTR) {
        return;
    }

    /* The buffer can only stay full if the client never sent a complete frame. */
    session_destroy(fd);
    close(fd);
}

static void accept_demo_client(int listener) {
    int fd = accept(listener, NULL, NULL);
    if (fd < 0) return;
    if (fd >= FD_SETSIZE || !session_create(fd, "127.0.0.1")) close(fd);
}

int main(int argc, char **argv) {
    int port = argc >= 2 ? member4_parse_port(argv[1]) : MEMBER4_RADAR_DEMO_PORT;
    bool defended = argc == 3 && strcmp(argv[2], "--defended") == 0;
    if (!port || argc > 3 || (argc == 3 && !defended)) {
        fprintf(stderr, "Usage: %s [port [--defended]]\n", argv[0]);
        return EXIT_FAILURE;
    }
    if (!member4_load_questions(MEMBER4_QUESTION_FILE)) {
        fprintf(stderr, "Cannot start: invalid or missing castle questions in %s.\n",
                MEMBER4_QUESTION_FILE);
        return EXIT_FAILURE;
    }

    prepare_demo_match(defended);
    session_manager_init();
    signal(SIGPIPE, SIG_IGN);

    int listener = socket(AF_INET, SOCK_STREAM, 0);
    if (listener < 0) {
        perror("Radar demo socket");
        return EXIT_FAILURE;
    }
    struct sockaddr_in address = {
        .sin_family = AF_INET, .sin_addr.s_addr = htonl(INADDR_LOOPBACK), .sin_port = htons((uint16_t)port),
    };
    int reuse = 1;
    setsockopt(listener, SOL_SOCKET, SO_REUSEADDR, &reuse, sizeof(reuse));
    if (listener >= FD_SETSIZE || bind(listener, (struct sockaddr *)&address, sizeof(address)) < 0 ||
        listen(listener, MAX_CLIENTS) < 0) {
        fprintf(stderr, "Could not listen on radar demo port %d.\n", port);
        close(listener);
        return EXIT_FAILURE;
    }

    printf("Castle radar demo listening on 127.0.0.1:%d\n", port);
    fflush(stdout);
    for (;;) {
        ClientSession *clients[MAX_CLIENTS];
        int count;
        session_list_all(clients, &count);
        fd_set readers;
        FD_ZERO(&readers);
        FD_SET(listener, &readers);
        int last_fd = listener;
        for (int i = 0; i < count; ++i) {
            int fd = clients[i]->socket_fd;
            FD_SET(fd, &readers);
            if (fd > last_fd) last_fd = fd;
        }
        if (select(last_fd + 1, &readers, NULL, NULL, NULL) < 0) {
            if (errno == EINTR) continue;
            perror("Radar demo select");
            break;
        }

        if (FD_ISSET(listener, &readers)) accept_demo_client(listener);
        for (int i = 0; i < count; ++i) {
            if (FD_ISSET(clients[i]->socket_fd, &readers)) read_demo_client(clients[i]);
        }
    }
    close(listener);
    return EXIT_FAILURE;
}
