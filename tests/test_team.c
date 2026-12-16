#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

#include "game_state.h"
#include "session.h"
#include "modules/team.h"
#include "../common/cJSON.h"

GameState g_game_state;

typedef struct {
    int client_fd;
    int peer_fd;
    ClientSession *session;
} TestClient;

static void read_json_line(int fd, char *line, size_t capacity) {
    size_t used = 0;
    while (used + 1 < capacity) {
        char ch;
        ssize_t count = recv(fd, &ch, 1, 0);
        assert(count == 1);
        if (ch == '\n') break;
        if (ch != '\r') line[used++] = ch;
    }
    line[used] = '\0';
}

static cJSON *read_json(int fd) {
    char line[BUFFER_SIZE];
    read_json_line(fd, line, sizeof(line));
    cJSON *json = cJSON_Parse(line);
    assert(json != NULL);
    return json;
}

static void assert_response(int fd, int expected_status) {
    cJSON *json = read_json(fd);
    cJSON *status = cJSON_GetObjectItem(json, "status");
    assert(status && status->valueint == expected_status);
    cJSON_Delete(json);
}

static void assert_error_code(int fd, int expected_status, const char *expected_error) {
    cJSON *json = read_json(fd);
    cJSON *status = cJSON_GetObjectItem(json, "status");
    cJSON *error = cJSON_GetObjectItem(json, "error");
    assert(status && status->valueint == expected_status);
    assert(error && cJSON_IsString(error));
    assert(strcmp(error->valuestring, expected_error) == 0);
    cJSON_Delete(json);
}

static void assert_create_lobby_response(int fd, const char *expected_team_name) {
    cJSON *json = read_json(fd);
    cJSON *status = cJSON_GetObjectItem(json, "status");
    cJSON *data = cJSON_GetObjectItem(json, "data");
    cJSON *team = data ? cJSON_GetObjectItem(data, "team") : NULL;
    cJSON *team_name = team ? cJSON_GetObjectItem(team, "team_name") : NULL;
    cJSON *members = team ? cJSON_GetObjectItem(team, "members") : NULL;
    cJSON *leader = cJSON_GetArrayItem(members, 0);
    cJSON *role = leader ? cJSON_GetObjectItem(leader, "role") : NULL;
    assert(status && status->valueint == STATUS_OK);
    assert(team_name && cJSON_IsString(team_name));
    assert(strcmp(team_name->valuestring, expected_team_name) == 0);
    assert(role && cJSON_IsString(role));
    assert(strcmp(role->valuestring, "LEADER") == 0);
    cJSON_Delete(json);
}

static void assert_event(int fd, const char *expected_event) {
    cJSON *json = read_json(fd);
    cJSON *event = cJSON_GetObjectItem(json, "event");
    assert(event && cJSON_IsString(event));
    assert(strcmp(event->valuestring, expected_event) == 0);
    cJSON_Delete(json);
}

static void assert_join_request_result(int fd, int expected_accepted) {
    cJSON *json = read_json(fd);
    cJSON *event = cJSON_GetObjectItem(json, "event");
    cJSON *payload = cJSON_GetObjectItem(json, "payload");
    cJSON *accepted = payload ? cJSON_GetObjectItem(payload, "accepted") : NULL;
    assert(event && cJSON_IsString(event));
    assert(strcmp(event->valuestring, EVENT_JOIN_REQUEST_RESULT) == 0);
    assert(accepted && cJSON_IsBool(accepted));
    assert(cJSON_IsTrue(accepted) == expected_accepted);
    cJSON_Delete(json);
}

static void assert_join_request_cancelled(int fd, int expected_request_id) {
    cJSON *json = read_json(fd);
    cJSON *event = cJSON_GetObjectItem(json, "event");
    cJSON *payload = cJSON_GetObjectItem(json, "payload");
    cJSON *request_id = payload ? cJSON_GetObjectItem(payload, "request_id") : NULL;
    assert(event && cJSON_IsString(event));
    assert(strcmp(event->valuestring, EVENT_JOIN_REQUEST_CANCELLED) == 0);
    assert(request_id && request_id->valueint == expected_request_id);
    cJSON_Delete(json);
}

static void assert_team_invite_result(int fd, int expected_accepted) {
    cJSON *json = read_json(fd);
    cJSON *event = cJSON_GetObjectItem(json, "event");
    cJSON *payload = cJSON_GetObjectItem(json, "payload");
    cJSON *accepted = payload ? cJSON_GetObjectItem(payload, "accepted") : NULL;
    assert(event && cJSON_IsString(event));
    assert(strcmp(event->valuestring, EVENT_TEAM_INVITE_RESULT) == 0);
    assert(accepted && cJSON_IsBool(accepted));
    assert(cJSON_IsTrue(accepted) == expected_accepted);
    cJSON_Delete(json);
}

static TestClient create_client(const char *username) {
    int sockets[2];
    assert(socketpair(AF_UNIX, SOCK_STREAM, 0, sockets) == 0);
    ClientSession *session = session_create(sockets[0], "127.0.0.1");
    assert(session != NULL);
    strncpy(session->username, username, sizeof(session->username) - 1);
    strncpy(session->token, "test-token", sizeof(session->token) - 1);
    session->state = STATE_LOBBY;
    session->team_id = -1;

    TestClient client = { sockets[0], sockets[1], session };
    return client;
}

static void destroy_client(TestClient *client) {
    session_destroy(client->client_fd);
    close(client->client_fd);
    close(client->peer_fd);
}

static cJSON *parse_data(const char *text) {
    cJSON *data = cJSON_Parse(text);
    assert(data && cJSON_IsObject(data));
    return data;
}

static void call_handler(void (*handler)(ClientSession *, cJSON *),
                         ClientSession *session, const char *data) {
    cJSON *payload = parse_data(data);
    handler(session, payload);
    cJSON_Delete(payload);
}

static void drain_team_updates(TestClient *a, TestClient *b, TestClient *c) {
    assert_event(a->peer_fd, EVENT_TEAM_UPDATE);
    assert_event(b->peer_fd, EVENT_TEAM_UPDATE);
    assert_event(c->peer_fd, EVENT_TEAM_UPDATE);
}

static void drain_lobby_updates(TestClient *a, TestClient *b, TestClient *c) {
    assert_event(a->peer_fd, EVENT_LOBBY_UPDATED);
    assert_event(b->peer_fd, EVENT_LOBBY_UPDATED);
    assert_event(c->peer_fd, EVENT_LOBBY_UPDATED);
}

static void drain_created_team(TestClient *clients, int count,
                               int response_index) {
    for (int i = 0; i < count; ++i) {
        if (i == response_index) assert_response(clients[i].peer_fd, STATUS_OK);
        assert_event(clients[i].peer_fd, EVENT_TEAM_UPDATE);
        assert_event(clients[i].peer_fd, EVENT_LOBBY_UPDATED);
    }
}

static void test_lobby_list_pagination(TestClient *client) {
    const int lobby_total = LIST_LOBBIES_MAX_LIMIT + 5;
    g_game_state.lobbies = calloc((size_t)lobby_total, sizeof(*g_game_state.lobbies));
    assert(g_game_state.lobbies != NULL);
    g_game_state.lobby_count = lobby_total;
    g_game_state.lobby_capacity = lobby_total;
    for (int i = 0; i < lobby_total; ++i) {
        Lobby *lobby = &g_game_state.lobbies[i];
        lobby->lobby_id = i + 1;
        snprintf(lobby->lobby_name, sizeof(lobby->lobby_name), "Lobby %d", i + 1);
        snprintf(lobby->owner_username, sizeof(lobby->owner_username), "owner%d", i + 1);
    }

    call_handler(handle_list_lobbies, client->session, "{\"offset\":0,\"limit\":20}");
    cJSON *first_page = read_json(client->peer_fd);
    cJSON *first_data = cJSON_GetObjectItem(first_page, "data");
    cJSON *first_lobbies = cJSON_GetObjectItem(first_data, "lobbies");
    cJSON *has_more = cJSON_GetObjectItem(first_data, "has_more");
    cJSON *next_offset = cJSON_GetObjectItem(first_data, "next_offset");
    assert(cJSON_GetObjectItem(first_page, "status")->valueint == STATUS_OK);
    assert(cJSON_GetArraySize(first_lobbies) == LIST_LOBBIES_MAX_LIMIT);
    assert(cJSON_GetObjectItem(first_data, "total")->valueint == lobby_total);
    assert(cJSON_IsTrue(has_more));
    assert(next_offset && next_offset->valueint == LIST_LOBBIES_MAX_LIMIT);
    char *serialized = cJSON_PrintUnformatted(first_page);
    assert(serialized && strlen(serialized) + 2 < BUFFER_SIZE);
    free(serialized);
    cJSON_Delete(first_page);

    call_handler(handle_list_lobbies, client->session, "{\"offset\":20,\"limit\":20}");
    cJSON *last_page = read_json(client->peer_fd);
    cJSON *last_data = cJSON_GetObjectItem(last_page, "data");
    cJSON *last_lobbies = cJSON_GetObjectItem(last_data, "lobbies");
    has_more = cJSON_GetObjectItem(last_data, "has_more");
    next_offset = cJSON_GetObjectItem(last_data, "next_offset");
    assert(cJSON_GetArraySize(last_lobbies) == 5);
    assert(!cJSON_IsTrue(has_more));
    assert(next_offset && next_offset->valueint == lobby_total);
    cJSON_Delete(last_page);

    call_handler(handle_list_lobbies, client->session, "{\"offset\":0,\"limit\":21}");
    assert_response(client->peer_fd, STATUS_BAD_REQUEST);
    game_state_release_dynamic_state();
}

int main(void) {
    memset(&g_game_state, 0, sizeof(g_game_state));
    assert(pthread_mutex_init(&g_game_state.state_mutex, NULL) == 0);
    session_manager_init();

    TestClient alice = create_client("alice");
    TestClient bob = create_client("bob");
    TestClient charlie = create_client("charlie");

    test_lobby_list_pagination(&alice);

    call_handler(handle_create_lobby, alice.session, "{\"lobby_name\":\"No team\"}");
    assert_error_code(alice.peer_fd, STATUS_BAD_REQUEST, ERR_MISSING_TEAM_NAME);
    assert(alice.session->lobby_id == -1);
    assert(alice.session->team_id == -1);
    assert(g_game_state.lobby_count == 0);

    call_handler(handle_create_lobby, charlie.session,
                 "{\"lobby_name\":\"Blank team\",\"team_name\":\"   \"}");
    assert_error_code(charlie.peer_fd, STATUS_BAD_REQUEST, ERR_INVALID_TEAM_NAME);
    assert(charlie.session->lobby_id == -1);
    assert(g_game_state.lobby_count == 0);

    call_handler(handle_create_lobby, alice.session,
                 "{\"lobby_name\":\"Alpha\",\"team_name\":\"Dragon\"}");
    assert_create_lobby_response(alice.peer_fd, "Dragon");
    drain_lobby_updates(&alice, &bob, &charlie);
    assert_event(alice.peer_fd, EVENT_TEAM_UPDATE);
    int lobby_id = alice.session->lobby_id;
    assert(lobby_id > 0);
    assert(alice.session->team_id > 0);
    assert(alice.session->role == ROLE_LEADER);

    call_handler(handle_create_lobby, charlie.session,
                 "{\"lobby_name\":\" alpha \",\"team_name\":\"Unique team\"}");
    assert_response(charlie.peer_fd, STATUS_CONFLICT);
    assert(charlie.session->lobby_id == -1);

    call_handler(handle_create_lobby, charlie.session,
                 "{\"lobby_name\":\"Beta\",\"team_name\":\" dragon \"}");
    assert_response(charlie.peer_fd, STATUS_CONFLICT);
    assert(charlie.session->lobby_id == -1);

    char join_lobby_data[64];
    snprintf(join_lobby_data, sizeof(join_lobby_data), "{\"lobby_id\":%d}", lobby_id + 1);
    call_handler(handle_join_lobby, bob.session, join_lobby_data);
    assert_response(bob.peer_fd, STATUS_NOT_FOUND);
    assert(bob.session->lobby_id == -1);

    snprintf(join_lobby_data, sizeof(join_lobby_data), "{\"lobby_id\":%d}", lobby_id);
    call_handler(handle_join_lobby, bob.session, join_lobby_data);
    assert_response(bob.peer_fd, STATUS_OK);
    drain_lobby_updates(&alice, &bob, &charlie);
    call_handler(handle_join_lobby, charlie.session, join_lobby_data);
    assert_response(charlie.peer_fd, STATUS_OK);
    drain_lobby_updates(&alice, &bob, &charlie);

    call_handler(handle_create_team, bob.session,
                 "{\"team_name\":\" dragon \"}");
    assert_response(bob.peer_fd, STATUS_CONFLICT);
    assert(bob.session->team_id == -1);

    assert(alice.session->state == STATE_IN_TEAM);
    assert(alice.session->role == ROLE_LEADER);
    assert(alice.session->team_id == 1);

    call_handler(handle_list_teams, alice.session, "{}");
    cJSON *team_list = read_json(alice.peer_fd);
    cJSON *team_data = cJSON_GetObjectItem(team_list, "data");
    cJSON *teams = team_data ? cJSON_GetObjectItem(team_data, "teams") : NULL;
    cJSON *first_team = teams ? cJSON_GetArrayItem(teams, 0) : NULL;
    cJSON *member_count = first_team ? cJSON_GetObjectItem(first_team, "member_count") : NULL;
    assert(member_count && member_count->valueint == 1);
    cJSON_Delete(team_list);

    call_handler(handle_request_join, bob.session, "{\"team_id\":1}");
    assert_event(alice.peer_fd, EVENT_JOIN_REQUEST);
    assert_response(bob.peer_fd, STATUS_OK);

    call_handler(handle_approve_join, alice.session,
                 "{\"request_id\":1,\"accept\":true}");
    assert_response(alice.peer_fd, STATUS_OK);
    assert_join_request_result(bob.peer_fd, 1);
    drain_team_updates(&alice, &bob, &charlie);
    assert(bob.session->team_id == alice.session->team_id);
    assert(g_game_state.teams[0].member_count == 2);
    assert(g_game_state.teams[0].member_ready[1] == 0);

    call_handler(handle_list_members, bob.session, "{}");
    cJSON *member_list = read_json(bob.peer_fd);
    cJSON *member_data = cJSON_GetObjectItem(member_list, "data");
    cJSON *members = member_data ? cJSON_GetObjectItem(member_data, "members") : NULL;
    cJSON *leader_member = members ? cJSON_GetArrayItem(members, 0) : NULL;
    cJSON *leader_role = leader_member ? cJSON_GetObjectItem(leader_member, "role") : NULL;
    assert(leader_role && strcmp(leader_role->valuestring, "LEADER") == 0);
    cJSON_Delete(member_list);

    call_handler(handle_request_join, charlie.session, "{\"team_id\":1}");
    assert_event(alice.peer_fd, EVENT_JOIN_REQUEST);
    assert_response(charlie.peer_fd, STATUS_OK);

    call_handler(handle_leave_lobby, charlie.session, "{}");
    drain_lobby_updates(&alice, &bob, &charlie);
    assert_response(charlie.peer_fd, STATUS_OK);
    assert_join_request_result(charlie.peer_fd, 0);
    assert_join_request_cancelled(alice.peer_fd, 2);

    call_handler(handle_join_lobby, charlie.session, join_lobby_data);
    assert_response(charlie.peer_fd, STATUS_OK);
    drain_lobby_updates(&alice, &bob, &charlie);
    call_handler(handle_approve_join, alice.session,
                 "{\"request_id\":2,\"accept\":true}");
    assert_response(alice.peer_fd, STATUS_CONFLICT);
    assert(charlie.session->team_id == -1);

    call_handler(handle_request_join, charlie.session, "{\"team_id\":1}");
    assert_event(alice.peer_fd, EVENT_JOIN_REQUEST);
    assert_response(charlie.peer_fd, STATUS_OK);
    call_handler(handle_approve_join, alice.session,
                 "{\"request_id\":3,\"accept\":false}");
    assert_response(alice.peer_fd, STATUS_OK);
    assert_join_request_result(charlie.peer_fd, 0);
    assert(charlie.session->team_id == -1);

    call_handler(handle_invite_player, alice.session, "{\"username\":\"charlie\"}");
    assert_event(charlie.peer_fd, EVENT_TEAM_INVITE);
    assert_response(alice.peer_fd, STATUS_OK);
    call_handler(handle_respond_invite, charlie.session,
                 "{\"invite_id\":1,\"accept\":false}");
    assert_response(charlie.peer_fd, STATUS_OK);
    assert_team_invite_result(alice.peer_fd, 0);

    call_handler(handle_invite_player, alice.session, "{\"username\":\"charlie\"}");
    assert_event(charlie.peer_fd, EVENT_TEAM_INVITE);
    assert_response(alice.peer_fd, STATUS_OK);

    int current_lobby_id = charlie.session->lobby_id;
    char leave_lobby_data[64];
    snprintf(leave_lobby_data, sizeof(leave_lobby_data), "{\"lobby_id\":%d}",
             current_lobby_id);
    call_handler(handle_leave_lobby, charlie.session, "{}");
    drain_lobby_updates(&alice, &bob, &charlie);
    assert_response(charlie.peer_fd, STATUS_OK);
    assert(charlie.session->lobby_id == -1);

    call_handler(handle_join_lobby, charlie.session, leave_lobby_data);
    assert_response(charlie.peer_fd, STATUS_OK);
    drain_lobby_updates(&alice, &bob, &charlie);

    call_handler(handle_respond_invite, charlie.session,
                 "{\"invite_id\":2,\"accept\":true}");
    assert_response(charlie.peer_fd, STATUS_CONFLICT);
    assert(charlie.session->team_id == -1);

    call_handler(handle_invite_player, alice.session, "{\"username\":\"charlie\"}");
    assert_event(charlie.peer_fd, EVENT_TEAM_INVITE);
    assert_response(alice.peer_fd, STATUS_OK);

    call_handler(handle_respond_invite, charlie.session,
                 "{\"invite_id\":3,\"accept\":true}");
    assert_response(charlie.peer_fd, STATUS_OK);
    assert_team_invite_result(alice.peer_fd, 1);
    drain_team_updates(&alice, &bob, &charlie);
    assert(g_game_state.teams[0].member_count == 3);

    call_handler(handle_toggle_ready, alice.session, "{\"ready\":true}");
    assert_response(alice.peer_fd, STATUS_OK);
    drain_team_updates(&alice, &bob, &charlie);
    assert(g_game_state.teams[0].is_ready == 0);

    call_handler(handle_toggle_ready, bob.session, "{\"ready\":true}");
    assert_response(bob.peer_fd, STATUS_OK);
    drain_team_updates(&alice, &bob, &charlie);
    assert(g_game_state.teams[0].is_ready == 0);

    call_handler(handle_toggle_ready, charlie.session, "{\"ready\":true}");
    assert_response(charlie.peer_fd, STATUS_OK);
    drain_team_updates(&alice, &bob, &charlie);
    assert(g_game_state.teams[0].is_ready == 1);

    call_handler(handle_kick_member, bob.session, "{\"target\":\"charlie\"}");
    assert_response(bob.peer_fd, STATUS_FORBIDDEN);
    call_handler(handle_kick_member, alice.session, "{\"target\":\"alice\"}");
    assert_response(alice.peer_fd, STATUS_BAD_REQUEST);

    call_handler(handle_kick_member, alice.session, "{\"target\":\"charlie\"}");
    assert_response(alice.peer_fd, STATUS_OK);
    drain_team_updates(&alice, &bob, &charlie);
    assert(charlie.session->team_id == -1);
    assert(charlie.session->state == STATE_LOBBY);
    assert(g_game_state.teams[0].member_count == 2);

    call_handler(handle_leave_team, alice.session, "{}");
    assert_response(alice.peer_fd, STATUS_OK);
    drain_team_updates(&alice, &bob, &charlie);
    drain_lobby_updates(&alice, &bob, &charlie);
    assert(alice.session->team_id == -1);
    assert(bob.session->role == ROLE_LEADER);
    assert(strcmp(g_game_state.lobbies[0].owner_username, "bob") == 0);

    call_handler(handle_request_join, charlie.session, "{\"team_id\":1}");
    assert_event(bob.peer_fd, EVENT_JOIN_REQUEST);
    assert_response(charlie.peer_fd, STATUS_OK);

    call_handler(handle_disband_team, bob.session, "{}");
    drain_lobby_updates(&alice, &bob, &charlie);
    assert_response(bob.peer_fd, STATUS_OK);
    assert_join_request_result(charlie.peer_fd, 0);
    assert_join_request_cancelled(bob.peer_fd, 4);
    assert(g_game_state.team_count == 0);
    assert(bob.session->state == STATE_LOBBY);
    assert(bob.session->team_id == -1);
    assert(g_game_state.lobby_count == 0);

    call_handler(handle_create_lobby, alice.session,
                 "{\"lobby_name\":\"Solo\",\"team_name\":\"Private\"}");
    assert_create_lobby_response(alice.peer_fd, "Private");
    drain_lobby_updates(&alice, &bob, &charlie);
    int private_team_id = alice.session->team_id;
    assert_event(alice.peer_fd, EVENT_TEAM_UPDATE);

    call_handler(handle_create_lobby, bob.session,
                 "{\"lobby_name\":\"Other\",\"team_name\":\"Bob Team\"}");
    assert_create_lobby_response(bob.peer_fd, "Bob Team");
    drain_lobby_updates(&alice, &bob, &charlie);
    assert_event(bob.peer_fd, EVENT_TEAM_UPDATE);
    lobby_id = bob.session->lobby_id;
    snprintf(join_lobby_data, sizeof(join_lobby_data), "{\"lobby_id\":%d}", lobby_id);
    call_handler(handle_join_lobby, charlie.session, join_lobby_data);
    assert_response(charlie.peer_fd, STATUS_OK);
    drain_lobby_updates(&alice, &bob, &charlie);

    call_handler(handle_list_teams, charlie.session, "{}");
    cJSON *isolated_list = read_json(charlie.peer_fd);
    cJSON *isolated_data = cJSON_GetObjectItem(isolated_list, "data");
    cJSON *isolated_teams = isolated_data ?
                            cJSON_GetObjectItem(isolated_data, "teams") : NULL;
    assert(isolated_teams && cJSON_GetArraySize(isolated_teams) == 1);
    cJSON_Delete(isolated_list);

    char cross_lobby_request[64];
    snprintf(cross_lobby_request, sizeof(cross_lobby_request),
             "{\"team_id\":%d}", private_team_id);
    call_handler(handle_request_join, charlie.session, cross_lobby_request);
    assert_response(charlie.peer_fd, STATUS_BAD_REQUEST);
    assert(alice.session->team_id == private_team_id);
    assert(charlie.session->team_id == -1);

    call_handler(handle_leave_lobby, bob.session, "{}");
    drain_lobby_updates(&alice, &bob, &charlie);
    assert_response(bob.peer_fd, STATUS_OK);
    assert(charlie.session->lobby_id == -1);

    call_handler(handle_disband_team, alice.session, "{}");
    drain_lobby_updates(&alice, &bob, &charlie);
    assert_response(alice.peer_fd, STATUS_OK);
    assert(g_game_state.team_count == 0);
    assert(g_game_state.lobby_count == 0);

    TestClient clients[9];
    clients[0] = alice;
    clients[1] = bob;
    clients[2] = charlie;
    TestClient extra[6];
    char usernames[6][32];
    for (int i = 0; i < 6; ++i) {
        snprintf(usernames[i], sizeof(usernames[i]), "player%d", i);
        extra[i] = create_client(usernames[i]);
        clients[i + 3] = extra[i];
    }

    call_handler(handle_create_lobby, clients[0].session,
                 "{\"lobby_name\":\"Limit\",\"team_name\":\"Limit Team\"}");
    assert_create_lobby_response(clients[0].peer_fd, "Limit Team");
    for (int i = 0; i < 9; ++i) assert_event(clients[i].peer_fd, EVENT_LOBBY_UPDATED);
    assert_event(clients[0].peer_fd, EVENT_TEAM_UPDATE);
    lobby_id = clients[0].session->lobby_id;
    snprintf(join_lobby_data, sizeof(join_lobby_data), "{\"lobby_id\":%d}", lobby_id);
    for (int i = 1; i < 9; ++i) {
        call_handler(handle_join_lobby, clients[i].session, join_lobby_data);
        assert_response(clients[i].peer_fd, STATUS_OK);
        for (int j = 0; j < 9; ++j) {
            assert_event(clients[j].peer_fd, EVENT_LOBBY_UPDATED);
        }
    }
    for (int i = 1; i < 8; ++i) {
        char team_data[64];
        snprintf(team_data, sizeof(team_data), "{\"team_name\":\"Team%d\"}", i);
        call_handler(handle_create_team, clients[i].session, team_data);
        drain_created_team(clients, 9, i);
    }
    call_handler(handle_create_team, clients[8].session,
                 "{\"team_name\":\"Overflow\"}");
    assert_response(clients[8].peer_fd, STATUS_CONFLICT);
    assert(g_game_state.team_count == 8);

    call_handler(handle_list_teams, clients[8].session, "{}");
    cJSON *limited_list = read_json(clients[8].peer_fd);
    cJSON *limited_data = cJSON_GetObjectItem(limited_list, "data");
    cJSON *limited_teams = limited_data ?
                           cJSON_GetObjectItem(limited_data, "teams") : NULL;
    assert(limited_teams && cJSON_GetArraySize(limited_teams) == 8);
    cJSON_Delete(limited_list);

    game_state_release_dynamic_state();
    destroy_client(&alice);
    destroy_client(&bob);
    destroy_client(&charlie);
    for (int i = 0; i < 6; ++i) destroy_client(&extra[i]);
    pthread_mutex_destroy(&g_game_state.state_mutex);
    puts("Team management tests passed.");
    return 0;
}
