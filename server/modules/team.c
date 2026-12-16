// =============================================================================
// File   : server/modules/team.c
// Author : TV2 (Quản lý đội chơi & Sảnh chờ)
// Purpose: Implementation stubs for team management handlers
// =============================================================================

#include "team.h"
#include "../net_helpers.h"
#include "../game_state.h"
#include "../../common/protocol.h"
#include <ctype.h>
#include <limits.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
    char requester[32];
    char leader[32];
    char team_name[32];
    int request_id;
    int team_id;
    int reason;
} JoinRequestCancellation;

typedef struct {
    JoinRequestCancellation items[MAX_PENDING_TEAM_ACTIONS];
    int count;
} JoinRequestCancellations;

enum {
    JOIN_CANCEL_REQUESTER_LEFT,
    JOIN_CANCEL_TEAM_REMOVED
};

static int find_team_index(int team_id) {
    for (int i = 0; i < g_game_state.team_count; ++i) {
        if (g_game_state.teams[i].team_id == team_id) return i;
    }
    return -1;
}

static int count_lobby_players(int lobby_id) {
    ClientSession *all[MAX_CLIENTS];
    int count = 0;
    int players = 0;
    session_list_all(all, &count);
    for (int i = 0; i < count; ++i) {
        if (all[i]->lobby_id == lobby_id &&
            all[i]->state != STATE_UNAUTHENTICATED) {
            ++players;
        }
    }
    return players;
}

static int reserve_lobbies(int required) {
    if (required <= g_game_state.lobby_capacity) return 1;
    int capacity = g_game_state.lobby_capacity ? g_game_state.lobby_capacity : 4;
    while (capacity < required) {
        if (capacity > INT_MAX / 2) {
            capacity = required;
            break;
        }
        capacity *= 2;
    }
    if ((size_t)capacity > SIZE_MAX / sizeof(*g_game_state.lobbies)) return 0;
    Lobby *lobbies = realloc(g_game_state.lobbies,
                             (size_t)capacity * sizeof(*g_game_state.lobbies));
    if (!lobbies) return 0;
    g_game_state.lobbies = lobbies;
    g_game_state.lobby_capacity = capacity;
    return 1;
}

static int reserve_teams(int required) {
    if (required <= g_game_state.team_capacity) return 1;
    int capacity = g_game_state.team_capacity ? g_game_state.team_capacity : 8;
    while (capacity < required) {
        if (capacity > INT_MAX / 2) {
            capacity = required;
            break;
        }
        capacity *= 2;
    }
    if ((size_t)capacity > SIZE_MAX / sizeof(*g_game_state.teams)) return 0;
    Team *teams = realloc(g_game_state.teams,
                          (size_t)capacity * sizeof(*g_game_state.teams));
    if (!teams) return 0;
    g_game_state.teams = teams;
    g_game_state.team_capacity = capacity;
    return 1;
}

static int allocate_lobby_id(void) {
    for (int attempts = 0; attempts <= g_game_state.lobby_count; ++attempts) {
        if (g_game_state.next_lobby_id <= 0 ||
            g_game_state.next_lobby_id == INT_MAX) {
            g_game_state.next_lobby_id = 1;
        } else {
            ++g_game_state.next_lobby_id;
        }
        if (!game_state_find_lobby(g_game_state.next_lobby_id)) {
            return g_game_state.next_lobby_id;
        }
    }
    return 0;
}

static int lobby_team_count(int lobby_id) {
    return game_state_team_count_for_lobby(lobby_id);
}

static int find_member_index(const Team *team, const char *username) {
    if (!team || !username) return -1;
    for (int i = 0; i < team->member_count; ++i) {
        if (strcmp(team->members[i], username) == 0) return i;
    }
    return -1;
}

static int get_int_field(cJSON *data, const char *name, int *value) {
    cJSON *item = cJSON_GetObjectItem(data, name);
    if (!item || !cJSON_IsNumber(item) || item->valuedouble != item->valueint) return 0;
    *value = item->valueint;
    return 1;
}

static int get_bool_field(cJSON *data, const char *name, int *value) {
    cJSON *item = cJSON_GetObjectItem(data, name);
    if (!item || !cJSON_IsBool(item)) return 0;
    *value = cJSON_IsTrue(item);
    return 1;
}

static int get_string_field(cJSON *data, const char *name, const char **value) {
    cJSON *item = cJSON_GetObjectItem(data, name);
    if (!item || !cJSON_IsString(item) || !item->valuestring || item->valuestring[0] == '\0') {
        return 0;
    }
    *value = item->valuestring;
    return 1;
}

static void recompute_team_ready(Team *team) {
    team->is_ready = team->member_count > 0;
    for (int i = 0; i < team->member_count; ++i) {
        if (!team->member_ready[i]) {
            team->is_ready = 0;
            return;
        }
    }
}

static void sync_team_sessions(const Team *team) {
    for (int i = 0; i < team->member_count; ++i) {
        ClientSession *member = session_find_by_username(team->members[i]);
        if (!member) continue;
        member->team_id = team->team_id;
        member->state = STATE_IN_TEAM;
        member->role = (i == team->leader_idx) ? ROLE_LEADER : ROLE_MEMBER;
    }
}

static void return_user_to_lobby(const char *username, int team_id) {
    ClientSession *member = session_find_by_username(username);
    if (!member || member->team_id != team_id) return;
    member->team_id = -1;
    member->state = STATE_LOBBY;
    member->role = ROLE_MEMBER;
}

static void invalidate_team_actions(int team_id) {
    for (int i = 0; i < MAX_PENDING_TEAM_ACTIONS; ++i) {
        if (g_game_state.join_requests[i].active &&
            g_game_state.join_requests[i].team_id == team_id) {
            g_game_state.join_requests[i].active = 0;
        }
        if (g_game_state.invitations[i].active &&
            g_game_state.invitations[i].team_id == team_id) {
            g_game_state.invitations[i].active = 0;
        }
    }
}

static void invalidate_full_team_actions(int team_id) {
    invalidate_team_actions(team_id);
}

static void invalidate_user_actions(const char *username) {
    for (int i = 0; i < MAX_PENDING_TEAM_ACTIONS; ++i) {
        if (g_game_state.join_requests[i].active &&
            strcmp(g_game_state.join_requests[i].username, username) == 0) {
            g_game_state.join_requests[i].active = 0;
        }
        if (g_game_state.invitations[i].active &&
            strcmp(g_game_state.invitations[i].username, username) == 0) {
            g_game_state.invitations[i].active = 0;
        }
    }
}

static void invalidate_user_invitations(const char *username) {
    for (int i = 0; i < MAX_PENDING_TEAM_ACTIONS; ++i) {
        if (g_game_state.invitations[i].active &&
            strcmp(g_game_state.invitations[i].username, username) == 0) {
            g_game_state.invitations[i].active = 0;
        }
    }
}

static void record_join_request_cancellation(
    JoinRequestCancellations *cancellations, const JoinRequest *request,
    const Team *team, int reason) {
    if (!cancellations || cancellations->count >= MAX_PENDING_TEAM_ACTIONS ||
        !request || !team) return;

    JoinRequestCancellation *item = &cancellations->items[cancellations->count++];
    snprintf(item->requester, sizeof(item->requester), "%s", request->username);
    item->leader[0] = '\0';
    if (team->leader_idx >= 0 && team->leader_idx < team->member_count) {
        snprintf(item->leader, sizeof(item->leader), "%s",
                 team->members[team->leader_idx]);
    }
    snprintf(item->team_name, sizeof(item->team_name), "%s", team->team_name);
    item->request_id = request->request_id;
    item->team_id = request->team_id;
    item->reason = reason;
}

static void cancel_join_requests_for_user(const char *username,
                                          JoinRequestCancellations *cancellations) {
    if (!username) return;
    for (int i = 0; i < MAX_PENDING_TEAM_ACTIONS; ++i) {
        JoinRequest *request = &g_game_state.join_requests[i];
        if (!request->active || strcmp(request->username, username) != 0) continue;
        int team_index = find_team_index(request->team_id);
        if (team_index >= 0) {
            record_join_request_cancellation(cancellations, request,
                                             &g_game_state.teams[team_index],
                                             JOIN_CANCEL_REQUESTER_LEFT);
        }
        request->active = 0;
    }
}

static void cancel_join_requests_for_team(int team_id,
                                          JoinRequestCancellations *cancellations) {
    int team_index = find_team_index(team_id);
    if (team_index < 0) return;
    Team *team = &g_game_state.teams[team_index];
    for (int i = 0; i < MAX_PENDING_TEAM_ACTIONS; ++i) {
        JoinRequest *request = &g_game_state.join_requests[i];
        if (!request->active || request->team_id != team_id) continue;
        record_join_request_cancellation(cancellations, request, team,
                                         JOIN_CANCEL_TEAM_REMOVED);
        request->active = 0;
    }
}

static void notify_join_request_cancellations(
    const JoinRequestCancellations *cancellations) {
    if (!cancellations) return;
    for (int i = 0; i < cancellations->count; ++i) {
        const JoinRequestCancellation *item = &cancellations->items[i];
        const char *reason = item->reason == JOIN_CANCEL_REQUESTER_LEFT
            ? "Your request was cancelled because you left the lobby."
            : "Your request was cancelled because the team left the lobby.";

        cJSON *requester_event = cJSON_CreateObject();
        if (requester_event) {
            cJSON_AddNumberToObject(requester_event, "request_id", item->request_id);
            cJSON_AddNumberToObject(requester_event, "team_id", item->team_id);
            cJSON_AddStringToObject(requester_event, "team_name", item->team_name);
            cJSON_AddBoolToObject(requester_event, "accepted", 0);
            cJSON_AddBoolToObject(requester_event, "cancelled", 1);
            cJSON_AddStringToObject(requester_event, "msg", reason);
            send_to_user(item->requester, EVENT_JOIN_REQUEST_RESULT, requester_event);
        }

        cJSON *leader_event = item->leader[0] ? cJSON_CreateObject() : NULL;
        if (leader_event) {
            cJSON_AddNumberToObject(leader_event, "request_id", item->request_id);
            cJSON_AddNumberToObject(leader_event, "team_id", item->team_id);
            cJSON_AddStringToObject(leader_event, "team_name", item->team_name);
            cJSON_AddStringToObject(leader_event, "username", item->requester);
            cJSON_AddStringToObject(leader_event, "msg",
                                    "The player left the lobby; join request cancelled.");
            send_to_user(item->leader, EVENT_JOIN_REQUEST_CANCELLED, leader_event);
        }
    }
}

static int pending_id_exists(int id, int is_invite) {
    for (int i = 0; i < MAX_PENDING_TEAM_ACTIONS; ++i) {
        if (is_invite) {
            if (g_game_state.invitations[i].active &&
                g_game_state.invitations[i].invite_id == id) return 1;
        } else if (g_game_state.join_requests[i].active &&
                   g_game_state.join_requests[i].request_id == id) {
            return 1;
        }
    }
    return 0;
}

static int allocate_action_id(int is_invite) {
    int *counter = is_invite ? &g_game_state.next_invite_id : &g_game_state.next_request_id;
    for (int attempts = 0; attempts <= MAX_PENDING_TEAM_ACTIONS; ++attempts) {
        if (*counter <= 0 || *counter == INT_MAX) *counter = 1;
        else ++*counter;
        if (!pending_id_exists(*counter, is_invite)) return *counter;
    }
    return 0;
}

static int allocate_team_id(void) {
    for (int attempts = 0; attempts <= g_game_state.team_count; ++attempts) {
        if (g_game_state.next_team_id <= 0 ||
            g_game_state.next_team_id == INT_MAX) {
            g_game_state.next_team_id = 1;
        } else {
            ++g_game_state.next_team_id;
        }
        if (find_team_index(g_game_state.next_team_id) < 0) {
            return g_game_state.next_team_id;
        }
    }
    return 0;
}

static cJSON *make_team_data(const Team *team) {
    cJSON *data = cJSON_CreateObject();
    cJSON *members = cJSON_CreateArray();
    if (!data || !members) {
        if (data) cJSON_Delete(data);
        if (members) cJSON_Delete(members);
        return NULL;
    }

    cJSON_AddNumberToObject(data, "team_id", team->team_id);
    cJSON_AddNumberToObject(data, "lobby_id", team->lobby_id);
    cJSON_AddStringToObject(data, "team_name", team->team_name);
    cJSON_AddNumberToObject(data, "member_count", team->member_count);
    cJSON_AddBoolToObject(data, "is_ready", team->is_ready);

    for (int i = 0; i < team->member_count; ++i) {
        cJSON *member = cJSON_CreateObject();
        if (!member) {
            cJSON_Delete(data);
            cJSON_Delete(members);
            return NULL;
        }
        cJSON_AddStringToObject(member, "username", team->members[i]);
        cJSON_AddStringToObject(member, "role",
                                i == team->leader_idx ? "LEADER" : "MEMBER");
        cJSON_AddBoolToObject(member, "ready", team->member_ready[i]);
        cJSON_AddItemToArray(members, member);
    }
    cJSON_AddItemToObject(data, "members", members);
    return data;
}

static cJSON *make_team_update(const Team *team, const char *action) {
    cJSON *data = make_team_data(team);
    if (data && action) cJSON_AddStringToObject(data, "action", action);
    return data;
}

static int remove_member(Team *team, int member_index, char removed[32]) {
    if (!team || member_index < 0 || member_index >= team->member_count) return 0;

    int was_leader = member_index == team->leader_idx;
    strncpy(removed, team->members[member_index], 31);
    removed[31] = '\0';

    for (int i = member_index; i < team->member_count - 1; ++i) {
        strcpy(team->members[i], team->members[i + 1]);
        team->member_ready[i] = team->member_ready[i + 1];
    }
    --team->member_count;
    team->members[team->member_count][0] = '\0';
    team->member_ready[team->member_count] = 0;

    if (team->member_count == 0) {
        team->leader_idx = -1;
    } else if (was_leader) {
        team->leader_idx = 0;
    } else if (member_index < team->leader_idx) {
        --team->leader_idx;
    }

    recompute_team_ready(team);
    return_user_to_lobby(removed, team->team_id);
    sync_team_sessions(team);
    return 1;
}

static void erase_team(int team_index, JoinRequestCancellations *cancellations) {
    int team_id = g_game_state.teams[team_index].team_id;
    cancel_join_requests_for_team(team_id, cancellations);
    for (int i = 0; i < g_game_state.teams[team_index].member_count; ++i) {
        return_user_to_lobby(g_game_state.teams[team_index].members[i], team_id);
    }
    invalidate_team_actions(team_id);

    for (int i = team_index; i < g_game_state.team_count - 1; ++i) {
        g_game_state.teams[i] = g_game_state.teams[i + 1];
    }
    --g_game_state.team_count;
    memset(&g_game_state.teams[g_game_state.team_count], 0,
           sizeof(g_game_state.teams[g_game_state.team_count]));
}

static void reset_lobby_sessions(int lobby_id) {
    ClientSession *all[MAX_CLIENTS];
    int count = 0;
    session_list_all(all, &count);
    for (int i = 0; i < count; ++i) {
        if (all[i]->lobby_id == lobby_id) {
            all[i]->lobby_id = -1;
            all[i]->team_id = -1;
            all[i]->state = STATE_LOBBY;
            all[i]->role = ROLE_MEMBER;
        }
    }
}

static void erase_lobby(int lobby_index) {
    int lobby_id = g_game_state.lobbies[lobby_index].lobby_id;
    reset_lobby_sessions(lobby_id);
    for (int i = lobby_index; i < g_game_state.lobby_count - 1; ++i) {
        g_game_state.lobbies[i] = g_game_state.lobbies[i + 1];
    }
    --g_game_state.lobby_count;
    memset(&g_game_state.lobbies[g_game_state.lobby_count], 0,
           sizeof(g_game_state.lobbies[g_game_state.lobby_count]));
}

static int find_next_team_leader(int lobby_id, int after_index) {
    if (g_game_state.team_count <= 0) return -1;
    int start = after_index < 0 ? 0 : after_index % g_game_state.team_count;
    for (int offset = 0; offset < g_game_state.team_count; ++offset) {
        int index = (start + offset) % g_game_state.team_count;
        Team *team = &g_game_state.teams[index];
        if (team->lobby_id == lobby_id && team->member_count > 0 &&
            team->leader_idx >= 0 && team->leader_idx < team->member_count) {
            return index;
        }
    }
    return -1;
}

static void assign_lobby_owner(Lobby *lobby, const Team *team) {
    if (!lobby || !team || team->leader_idx < 0 ||
        team->leader_idx >= team->member_count) return;
    snprintf(lobby->owner_username, sizeof(lobby->owner_username), "%s",
             team->members[team->leader_idx]);
}

static cJSON *make_lobby_data(const Lobby *lobby) {
    cJSON *data = cJSON_CreateObject();
    if (!data) return NULL;
    cJSON_AddNumberToObject(data, "lobby_id", lobby->lobby_id);
    cJSON_AddStringToObject(data, "lobby_name", lobby->lobby_name);
    cJSON_AddStringToObject(data, "owner", lobby->owner_username);
    cJSON_AddNumberToObject(data, "team_count", lobby_team_count(lobby->lobby_id));
    cJSON_AddNumberToObject(data, "player_count", count_lobby_players(lobby->lobby_id));
    cJSON_AddStringToObject(data, "status", lobby->is_running ? "PLAYING" : "WAITING");
    return data;
}

static cJSON *make_lobby_update(const Lobby *lobby, const char *action) {
    cJSON *payload = make_lobby_data(lobby);
    if (payload && action) cJSON_AddStringToObject(payload, "action", action);
    return payload;
}

static cJSON *make_lobby_deleted_event(int lobby_id, const char *lobby_name) {
    cJSON *event = cJSON_CreateObject();
    if (!event) return NULL;
    cJSON_AddNumberToObject(event, "lobby_id", lobby_id);
    cJSON_AddStringToObject(event, "lobby_name", lobby_name ? lobby_name : "");
    cJSON_AddStringToObject(event, "action", "DELETED");
    return event;
}

static int session_is_free(const ClientSession *session) {
    return session && session->state == STATE_LOBBY &&
           session->lobby_id >= 0 && session->team_id < 0;
}

static int lobby_name_is_valid(const char *name) {
    if (!name || name[0] == '\0' || strlen(name) >= LOBBY_NAME_LEN) return 0;
    for (const char *p = name; *p; ++p) {
        if (*p != ' ' && *p != '\t' && *p != '\r' && *p != '\n') return 1;
    }
    return 0;
}

static int team_name_has_non_whitespace(const char *name) {
    if (!name) return 0;
    for (const char *p = name; *p; ++p) {
        if (*p != ' ' && *p != '\t' && *p != '\r' && *p != '\n') return 1;
    }
    return 0;
}

static int names_equal(const char *left, const char *right) {
    if (!left || !right) return 0;
    while (isspace((unsigned char)*left)) ++left;
    while (isspace((unsigned char)*right)) ++right;

    const char *left_end = left + strlen(left);
    const char *right_end = right + strlen(right);
    while (left_end > left && isspace((unsigned char)left_end[-1])) --left_end;
    while (right_end > right && isspace((unsigned char)right_end[-1])) --right_end;

    size_t left_len = (size_t)(left_end - left);
    size_t right_len = (size_t)(right_end - right);
    if (left_len != right_len) return 0;
    for (size_t i = 0; i < left_len; ++i) {
        if (tolower((unsigned char)left[i]) !=
            tolower((unsigned char)right[i])) return 0;
    }
    return 1;
}

static int lobby_name_exists(const char *name) {
    for (int i = 0; i < g_game_state.lobby_count; ++i) {
        if (names_equal(g_game_state.lobbies[i].lobby_name, name)) return 1;
    }
    return 0;
}

static int team_name_exists(const char *name) {
    for (int i = 0; i < g_game_state.team_count; ++i) {
        if (names_equal(g_game_state.teams[i].team_name, name)) return 1;
    }
    return 0;
}

void handle_list_lobbies(ClientSession *session, cJSON *data) {
    if (!session) return;

    int offset = 0;
    int limit = LIST_LOBBIES_DEFAULT_LIMIT;
    cJSON *offset_item = cJSON_GetObjectItem(data, "offset");
    cJSON *limit_item = cJSON_GetObjectItem(data, "limit");
    if ((offset_item && !get_int_field(data, "offset", &offset)) ||
        (limit_item && !get_int_field(data, "limit", &limit)) ||
        offset < 0 || limit < 1 || limit > LIST_LOBBIES_MAX_LIMIT) {
        send_response(session, STATUS_BAD_REQUEST,
                      "offset must be non-negative and limit must be between 1 and 20",
                      NULL);
        return;
    }

    cJSON *result = cJSON_CreateObject();
    cJSON *lobbies = cJSON_CreateArray();
    if (!result || !lobbies) {
        if (result) cJSON_Delete(result);
        if (lobbies) cJSON_Delete(lobbies);
        send_response(session, STATUS_ERROR, "Could not create the lobby list", NULL);
        return;
    }

    pthread_mutex_lock(&g_game_state.state_mutex);
    int total = g_game_state.lobby_count;
    int start = offset < total ? offset : total;
    int remaining = total - start;
    int page_count = remaining < limit ? remaining : limit;
    int end = start + page_count;
    for (int i = start; i < end; ++i) {
        cJSON *item = make_lobby_data(&g_game_state.lobbies[i]);
        if (!item) {
            pthread_mutex_unlock(&g_game_state.state_mutex);
            cJSON_Delete(result);
            cJSON_Delete(lobbies);
            send_response(session, STATUS_ERROR, "Could not create the lobby list", NULL);
            return;
        }
        cJSON_AddItemToArray(lobbies, item);
    }
    pthread_mutex_unlock(&g_game_state.state_mutex);

    cJSON_AddNumberToObject(result, "offset", offset);
    cJSON_AddNumberToObject(result, "limit", limit);
    cJSON_AddNumberToObject(result, "total", total);
    cJSON_AddBoolToObject(result, "has_more", end < total);
    cJSON_AddNumberToObject(result, "next_offset", end);
    cJSON_AddItemToObject(result, "lobbies", lobbies);
    send_response(session, STATUS_OK, "Lobby list", result);
}

void handle_create_lobby(ClientSession *session, cJSON *data) {
    const char *name;
    const char *team_name;
    cJSON *team_name_item = cJSON_GetObjectItem(data, "team_name");
    if (!session || !get_string_field(data, "lobby_name", &name) ||
        !lobby_name_is_valid(name)) {
        if (session) send_error(session, STATUS_BAD_REQUEST, ERR_INVALID_LOBBY_NAME,
                                "Invalid lobby name", NULL);
        return;
    }
    if (!team_name_item) {
        send_error(session, STATUS_BAD_REQUEST, ERR_MISSING_TEAM_NAME,
                   "A first team name is required to create a lobby.", NULL);
        return;
    }
    if (!get_string_field(data, "team_name", &team_name) ||
        strlen(team_name) >= sizeof(g_game_state.teams[0].team_name) ||
        !team_name_has_non_whitespace(team_name)) {
        send_error(session, STATUS_BAD_REQUEST, ERR_INVALID_TEAM_NAME,
                   "Invalid team name", NULL);
        return;
    }

    int status = STATUS_OK;
    const char *message = "Lobby and team created successfully";
    cJSON *response_data = NULL;
    cJSON *team_response = NULL;
    cJSON *lobby_event = NULL;
    cJSON *team_event = NULL;

    pthread_mutex_lock(&g_game_state.state_mutex);
    if (session->lobby_id >= 0 || session->team_id >= 0 ||
        session->state != STATE_LOBBY) {
        status = STATUS_CONFLICT;
        message = "You are already in a lobby or team";
    } else if (lobby_name_exists(name)) {
        status = STATUS_CONFLICT;
        message = "A lobby with this name already exists";
    } else if (team_name_exists(team_name)) {
        status = STATUS_CONFLICT;
        message = "A team with this name already exists";
    } else if (!reserve_lobbies(g_game_state.lobby_count + 1) ||
               !reserve_teams(g_game_state.team_count + 1)) {
        status = STATUS_ERROR;
        message = "Could not allocate memory for the lobby and team";
    } else {
        int lobby_id = allocate_lobby_id();
        int team_id = allocate_team_id();
        if (lobby_id == 0 || team_id == 0) {
            status = STATUS_ERROR;
            message = "Could not allocate IDs for the lobby and team";
        } else {
            Lobby *lobby = &g_game_state.lobbies[g_game_state.lobby_count++];
            memset(lobby, 0, sizeof(*lobby));
            lobby->lobby_id = lobby_id;
            snprintf(lobby->lobby_name, sizeof(lobby->lobby_name), "%s", name);
            snprintf(lobby->owner_username, sizeof(lobby->owner_username), "%s",
                     session->username);
            for (int i = 0; i < CASTLE_COUNT; ++i) {
                lobby->castles[i].castle_id = i + 1;
                lobby->castles[i].owner_team_id = -1;
                lobby->castles[i].active_question_id = -1;
                lobby->castles[i].gold_owner_id = -1;
            }
            Team *team = &g_game_state.teams[g_game_state.team_count++];
            memset(team, 0, sizeof(*team));
            team->team_id = team_id;
            team->lobby_id = lobby_id;
            snprintf(team->team_name, sizeof(team->team_name), "%s", team_name);
            snprintf(team->members[0], sizeof(team->members[0]), "%s",
                     session->username);
            team->member_count = 1;
            team->leader_idx = 0;
            session->lobby_id = lobby_id;
            session->team_id = team_id;
            session->state = STATE_IN_TEAM;
            session->role = ROLE_LEADER;
            response_data = make_lobby_data(lobby);
            team_response = make_team_data(team);
            lobby_event = make_lobby_update(lobby, "CREATED");
            team_event = make_team_update(team, "CREATED");
            if (!response_data || !team_response || !lobby_event || !team_event) {
                cJSON_Delete(response_data);
                cJSON_Delete(team_response);
                cJSON_Delete(lobby_event);
                cJSON_Delete(team_event);
                response_data = NULL;
                team_response = NULL;
                lobby_event = NULL;
                team_event = NULL;
                --g_game_state.team_count;
                memset(team, 0, sizeof(*team));
                --g_game_state.lobby_count;
                memset(lobby, 0, sizeof(*lobby));
                session->lobby_id = -1;
                session->team_id = -1;
                session->state = STATE_LOBBY;
                session->role = ROLE_MEMBER;
                status = STATUS_ERROR;
                message = "Could not create the lobby and team response";
            } else {
                cJSON_AddItemToObject(response_data, "team", team_response);
                team_response = NULL;
                invalidate_user_actions(session->username);
            }
        }
    }
    pthread_mutex_unlock(&g_game_state.state_mutex);

    if (status != STATUS_OK) {
        send_response(session, status, message, NULL);
        return;
    }
    send_response(session, STATUS_OK, message, response_data);
    broadcast_all(EVENT_LOBBY_UPDATED, lobby_event);
    broadcast_to_lobby(session->lobby_id, EVENT_TEAM_UPDATE, team_event);
}

void handle_join_lobby(ClientSession *session, cJSON *data) {
    int lobby_id;
    if (!session || !get_int_field(data, "lobby_id", &lobby_id) || lobby_id <= 0) {
        if (session) send_response(session, STATUS_BAD_REQUEST, "Invalid lobby_id", NULL);
        return;
    }

    int status = STATUS_OK;
    const char *message = "Joined the lobby successfully";
    Lobby snapshot;
    memset(&snapshot, 0, sizeof(snapshot));
    cJSON *event = NULL;

    pthread_mutex_lock(&g_game_state.state_mutex);
    Lobby *lobby = game_state_find_lobby(lobby_id);
    if (!lobby) {
        status = STATUS_NOT_FOUND;
        message = "Lobby not found";
    } else if (session->lobby_id >= 0 || session->team_id >= 0 ||
               session->state != STATE_LOBBY) {
        status = STATUS_CONFLICT;
        message = "You are already in a lobby or team";
    } else if (lobby->is_running) {
        status = STATUS_CONFLICT;
        message = "The match in this lobby has already started";
    } else {
        session->lobby_id = lobby_id;
        session->state = STATE_LOBBY;
        session->role = ROLE_MEMBER;
        snapshot = *lobby;
        event = make_lobby_update(lobby, "PLAYER_JOINED");
    }
    pthread_mutex_unlock(&g_game_state.state_mutex);

    if (status != STATUS_OK) {
        send_response(session, status, message, NULL);
        return;
    }
    cJSON *result = cJSON_CreateObject();
    if (result) cJSON_AddNumberToObject(result, "lobby_id", lobby_id);
    send_response(session, STATUS_OK, message, result);
    if (event) broadcast_all(EVENT_LOBBY_UPDATED, event);
    (void)snapshot;
}

static void broadcast_team_removed(int lobby_id, int team_id, const char *team_name) {
    cJSON *event = cJSON_CreateObject();
    if (!event) return;
    cJSON_AddNumberToObject(event, "team_id", team_id);
    cJSON_AddStringToObject(event, "team_name", team_name ? team_name : "");
    cJSON_AddStringToObject(event, "action", "DISBANDED");
    broadcast_to_lobby(lobby_id, EVENT_TEAM_UPDATE, event);
}

static void leave_lobby_locked(ClientSession *session, int lobby_index,
                               int *team_id, char team_name[32],
                               int *team_changed, Team *team_snapshot,
                               int *lobby_deleted, int *lobby_id,
                               char lobby_name[LOBBY_NAME_LEN],
                               cJSON **lobby_event,
                               JoinRequestCancellations *cancellations) {
    Lobby *lobby = &g_game_state.lobbies[lobby_index];
    *lobby_id = lobby->lobby_id;
    snprintf(lobby_name, LOBBY_NAME_LEN, "%s", lobby->lobby_name);

    invalidate_user_invitations(session->username);
    cancel_join_requests_for_user(session->username, cancellations);

    int was_owner = strcmp(lobby->owner_username, session->username) == 0;
    int team_index = find_team_index(session->team_id);
    int old_team_index = team_index;
    if (team_index >= 0) {
        Team *team = &g_game_state.teams[team_index];
        snprintf(team_name, 32, "%s", team->team_name);
        *team_id = team->team_id;
        int member_index = find_member_index(team, session->username);
        if (member_index >= 0) {
            char removed[32];
            remove_member(team, member_index, removed);
            invalidate_user_actions(removed);
            if (team->member_count == 0) {
                for (int i = 0; i < CASTLE_COUNT; ++i) {
                    if (lobby->castles[i].owner_team_id == team->team_id) {
                        lobby->castles[i].owner_team_id = -1;
                        lobby->castles[i].gold_owner_id = -1;
                        lobby->castles[i].next_gold_at = 0;
                    }
                }
                erase_team(team_index, cancellations);
                *team_changed = 2;
            } else {
                *team_snapshot = *team;
                *team_changed = 1;
                if (was_owner) assign_lobby_owner(lobby, team);
            }
        }
    }

    if (was_owner && lobby_team_count(*lobby_id) > 0 &&
        strcmp(lobby->owner_username, session->username) == 0) {
        int next_index = find_next_team_leader(*lobby_id, old_team_index);
        if (next_index >= 0) assign_lobby_owner(lobby, &g_game_state.teams[next_index]);
    }

    session->lobby_id = -1;
    session->team_id = -1;
    session->state = STATE_LOBBY;
    session->role = ROLE_MEMBER;

    if (lobby_team_count(*lobby_id) == 0) {
        *lobby_deleted = 1;
        erase_lobby(lobby_index);
        *lobby_event = NULL;
    } else {
        *lobby_event = make_lobby_update(lobby, "PLAYER_LEFT");
    }
}

void handle_leave_lobby(ClientSession *session, cJSON *data) {
    (void)data;
    if (!session) return;

    int status = STATUS_OK;
    const char *message = "Left the lobby";
    int lobby_id = -1;
    int team_id = -1;
    int team_changed = 0;
    int lobby_deleted = 0;
    char team_name[32] = "";
    char lobby_name[LOBBY_NAME_LEN] = "";
    Team snapshot;
    cJSON *lobby_event = NULL;
    JoinRequestCancellations cancellations = { 0 };

    pthread_mutex_lock(&g_game_state.state_mutex);
    int lobby_index = -1;
    for (int i = 0; i < g_game_state.lobby_count; ++i) {
        if (g_game_state.lobbies[i].lobby_id == session->lobby_id) {
            lobby_index = i;
            break;
        }
    }
    if (lobby_index < 0) {
        status = STATUS_CONFLICT;
        message = "You are not in a lobby";
    } else if (g_game_state.lobbies[lobby_index].is_running) {
        status = STATUS_CONFLICT;
        message = "You cannot leave the lobby while a match is in progress";
    } else {
        leave_lobby_locked(session, lobby_index, &team_id, team_name,
                           &team_changed, &snapshot, &lobby_deleted,
                           &lobby_id, lobby_name, &lobby_event, &cancellations);
    }
    pthread_mutex_unlock(&g_game_state.state_mutex);

    if (status != STATUS_OK) {
        send_response(session, status, message, NULL);
        return;
    }
    if (team_changed == 1) {
        broadcast_to_lobby(lobby_id, EVENT_TEAM_UPDATE,
                           make_team_update(&snapshot, "MEMBER_LEFT"));
    } else if (team_changed == 2) {
        broadcast_team_removed(lobby_id, team_id, team_name);
    }
    if (lobby_deleted) {
        cJSON *event = make_lobby_deleted_event(lobby_id, lobby_name);
        if (event) broadcast_all(EVENT_LOBBY_UPDATED, event);
    } else if (lobby_event) {
        broadcast_all(EVENT_LOBBY_UPDATED, lobby_event);
    }
    send_response(session, STATUS_OK, message, NULL);
    notify_join_request_cancellations(&cancellations);
}

void team_handle_disconnect(ClientSession *session) {
    if (!session || session->lobby_id < 0) return;

    int lobby_id = session->lobby_id;
    int team_id = session->team_id;
    int team_changed = 0;
    int lobby_deleted = 0;
    char team_name[32] = "";
    char lobby_name[LOBBY_NAME_LEN] = "";
    Team snapshot;
    cJSON *lobby_event = NULL;
    JoinRequestCancellations cancellations = { 0 };

    pthread_mutex_lock(&g_game_state.state_mutex);
    int lobby_index = -1;
    for (int i = 0; i < g_game_state.lobby_count; ++i) {
        if (g_game_state.lobbies[i].lobby_id == session->lobby_id) {
            lobby_index = i;
            break;
        }
    }
    if (lobby_index >= 0) {
        leave_lobby_locked(session, lobby_index, &team_id, team_name,
                           &team_changed, &snapshot, &lobby_deleted,
                           &lobby_id, lobby_name, &lobby_event, &cancellations);
    }
    pthread_mutex_unlock(&g_game_state.state_mutex);

    if (team_changed == 1) {
        broadcast_to_lobby(lobby_id, EVENT_TEAM_UPDATE,
                           make_team_update(&snapshot, "MEMBER_LEFT"));
    } else if (team_changed == 2) {
        broadcast_team_removed(lobby_id, team_id, team_name);
    }
    if (lobby_deleted) {
        cJSON *event = make_lobby_deleted_event(lobby_id, lobby_name);
        if (event) broadcast_all(EVENT_LOBBY_UPDATED, event);
    } else if (lobby_event) {
        broadcast_all(EVENT_LOBBY_UPDATED, lobby_event);
    }
    notify_join_request_cancellations(&cancellations);
}

void handle_create_team(ClientSession *session, cJSON *data) {
    const char *name;
    if (!session || !get_string_field(data, "team_name", &name) ||
        strlen(name) >= sizeof(g_game_state.teams[0].team_name)) {
        if (session) send_response(session, STATUS_BAD_REQUEST, "Invalid team name", NULL);
        return;
    }
    for (const char *p = name; *p; ++p) {
        if (*p != ' ' && *p != '\t' && *p != '\r' && *p != '\n') break;
        if (p[1] == '\0') {
            send_response(session, STATUS_BAD_REQUEST, "Team name cannot be empty", NULL);
            return;
        }
    }

    int status = STATUS_OK;
    const char *message = "Team created successfully";
    int lobby_id = session->lobby_id;
    cJSON *response_data = NULL;
    cJSON *team_event = NULL;
    cJSON *lobby_event = NULL;

    pthread_mutex_lock(&g_game_state.state_mutex);
    Lobby *lobby = game_state_find_lobby(lobby_id);
    if (!lobby) {
        status = STATUS_CONFLICT;
        message = "You are not in a lobby";
    } else if (team_name_exists(name)) {
        status = STATUS_CONFLICT;
        message = "A team with this name already exists";
    } else if (lobby->is_running) {
        status = STATUS_CONFLICT;
        message = "The match has already started";
    } else if (!session_is_free(session)) {
        status = STATUS_CONFLICT;
        message = "You are already in a team";
    } else if (lobby_team_count(lobby_id) >= MAX_TEAMS) {
        status = STATUS_CONFLICT;
        message = "The lobby has reached the maximum number of teams";
    } else if (!reserve_teams(g_game_state.team_count + 1)) {
        status = STATUS_ERROR;
        message = "Could not allocate memory for the team";
    } else {
        int team_id = allocate_team_id();
        if (team_id == 0) {
            status = STATUS_ERROR;
            message = "Could not allocate a team_id";
        } else {
            Team *team = &g_game_state.teams[g_game_state.team_count++];
            memset(team, 0, sizeof(*team));
            team->team_id = team_id;
            team->lobby_id = lobby_id;
            snprintf(team->team_name, sizeof(team->team_name), "%s", name);
            snprintf(team->members[0], sizeof(team->members[0]), "%s", session->username);
            team->member_count = 1;
            team->leader_idx = 0;
            session->team_id = team_id;
            session->state = STATE_IN_TEAM;
            session->role = ROLE_LEADER;
            response_data = make_team_data(team);
            team_event = make_team_update(team, "CREATED");
            lobby_event = make_lobby_update(lobby, "TEAM_CREATED");
            if (!response_data || !team_event || !lobby_event) {
                --g_game_state.team_count;
                memset(team, 0, sizeof(*team));
                session->team_id = -1;
                session->state = STATE_LOBBY;
                session->role = ROLE_MEMBER;
                status = STATUS_ERROR;
                message = "Could not create the team response";
                cJSON_Delete(response_data);
                cJSON_Delete(team_event);
                cJSON_Delete(lobby_event);
                response_data = NULL;
                team_event = NULL;
                lobby_event = NULL;
            } else {
                invalidate_user_actions(session->username);
            }
        }
    }
    pthread_mutex_unlock(&g_game_state.state_mutex);

    if (status != STATUS_OK) {
        send_response(session, status, message, NULL);
        return;
    }
    send_response(session, STATUS_OK, message, response_data);
    broadcast_to_lobby(lobby_id, EVENT_TEAM_UPDATE, team_event);
    broadcast_all(EVENT_LOBBY_UPDATED, lobby_event);
}

void handle_disband_team(ClientSession *session, cJSON *data) {
    (void)data;
    if (!session) return;

    int status = STATUS_OK;
    const char *message = "Team disbanded";
    int disbanded_id = -1;
    int lobby_id = session->lobby_id;
    int lobby_deleted = 0;
    int old_team_index = -1;
    char lobby_name[LOBBY_NAME_LEN] = "";
    char disbanded_name[32] = "";
    cJSON *lobby_event = NULL;
    JoinRequestCancellations cancellations = { 0 };

    pthread_mutex_lock(&g_game_state.state_mutex);
    int team_index = find_team_index(session->team_id);
    Lobby *lobby = game_state_find_lobby(lobby_id);
    if (!lobby || team_index < 0 ||
        g_game_state.teams[team_index].lobby_id != lobby_id) {
        status = STATUS_CONFLICT;
        message = "You are not in a team in this lobby";
    } else if (lobby->is_running) {
        status = STATUS_CONFLICT;
        message = "You cannot disband a team while a match is in progress";
    } else {
        Team *team = &g_game_state.teams[team_index];
        int was_owner = strcmp(lobby->owner_username, session->username) == 0;
        int member_index = find_member_index(team, session->username);
        if (member_index < 0 || member_index != team->leader_idx) {
            status = STATUS_FORBIDDEN;
            message = "Only the team Leader can disband the team";
        } else {
            old_team_index = team_index;
            disbanded_id = team->team_id;
            strcpy(disbanded_name, team->team_name);
            snprintf(lobby_name, sizeof(lobby_name), "%s", lobby->lobby_name);
            erase_team(team_index, &cancellations);
            if (was_owner && lobby_team_count(lobby_id) > 0) {
                int next_index = find_next_team_leader(lobby_id, old_team_index);
                if (next_index >= 0) assign_lobby_owner(lobby, &g_game_state.teams[next_index]);
            }
            if (lobby_team_count(lobby_id) == 0) {
                lobby_deleted = 1;
                erase_lobby((int)(lobby - g_game_state.lobbies));
            } else {
                lobby_event = make_lobby_update(lobby, "TEAM_DISBANDED");
            }
        }
    }
    pthread_mutex_unlock(&g_game_state.state_mutex);

    if (status != STATUS_OK) {
        send_response(session, status, message, NULL);
        return;
    }
    broadcast_team_removed(lobby_id, disbanded_id, disbanded_name);
    if (lobby_deleted) {
        cJSON *event = make_lobby_deleted_event(lobby_id, lobby_name);
        if (event) broadcast_all(EVENT_LOBBY_UPDATED, event);
    } else if (lobby_event) {
        broadcast_all(EVENT_LOBBY_UPDATED, lobby_event);
    }
    send_response(session, STATUS_OK, message, NULL);
    notify_join_request_cancellations(&cancellations);
}

void handle_list_teams(ClientSession *session, cJSON *data) {
    (void)data;
    if (!session) return;

    cJSON *teams = cJSON_CreateArray();
    if (!teams) {
        send_response(session, STATUS_ERROR, "Could not create the team list", NULL);
        return;
    }

    pthread_mutex_lock(&g_game_state.state_mutex);
    if (!game_state_find_lobby(session->lobby_id)) {
        pthread_mutex_unlock(&g_game_state.state_mutex);
        cJSON_Delete(teams);
        send_response(session, STATUS_CONFLICT, "You are not in a lobby", NULL);
        return;
    }
    for (int i = 0; i < g_game_state.team_count; ++i) {
        const Team *team = &g_game_state.teams[i];
        if (team->lobby_id != session->lobby_id) continue;
        cJSON *item = cJSON_CreateObject();
        if (!item) continue;
        cJSON_AddNumberToObject(item, "team_id", team->team_id);
        cJSON_AddNumberToObject(item, "lobby_id", team->lobby_id);
        cJSON_AddStringToObject(item, "team_name", team->team_name);
        cJSON_AddNumberToObject(item, "member_count", team->member_count);
        cJSON_AddBoolToObject(item, "is_ready", team->is_ready);
        if (team->leader_idx >= 0 && team->leader_idx < team->member_count) {
            cJSON_AddStringToObject(item, "leader", team->members[team->leader_idx]);
        }
        cJSON_AddItemToArray(teams, item);
    }
    pthread_mutex_unlock(&g_game_state.state_mutex);

    cJSON *result = cJSON_CreateObject();
    if (!result) {
        cJSON_Delete(teams);
        send_response(session, STATUS_ERROR, "Could not create the team list", NULL);
        return;
    }
    cJSON_AddItemToObject(result, "teams", teams);
    send_response(session, STATUS_OK, "Team list", result);
}

void handle_list_members(ClientSession *session, cJSON *data) {
    if (!session) return;

    int team_id = session->team_id;
    cJSON *team_id_item = cJSON_GetObjectItem(data, "team_id");
    if (team_id_item) {
        if (!cJSON_IsNumber(team_id_item) ||
            team_id_item->valuedouble != team_id_item->valueint) {
            send_response(session, STATUS_BAD_REQUEST, "team_id must be an integer", NULL);
            return;
        }
        team_id = team_id_item->valueint;
    }

    Team snapshot;
    int found = 0;
    pthread_mutex_lock(&g_game_state.state_mutex);
    int team_index = find_team_index(team_id);
    if (team_index >= 0 &&
        g_game_state.teams[team_index].lobby_id == session->lobby_id) {
        snapshot = g_game_state.teams[team_index];
        found = 1;
    }
    pthread_mutex_unlock(&g_game_state.state_mutex);

    if (!found) {
        send_response(session, STATUS_BAD_REQUEST, "Team not found", NULL);
        return;
    }
    send_response(session, STATUS_OK, "Team member list", make_team_data(&snapshot));
}

void handle_request_join(ClientSession *session, cJSON *data) {
    int team_id;
    if (!session || !get_int_field(data, "team_id", &team_id)) {
        if (session) send_response(session, STATUS_BAD_REQUEST, "Invalid team_id", NULL);
        return;
    }

    int status = STATUS_OK;
    const char *message = "Join request sent";
    int request_id = 0;
    char leader[32] = "";
    char team_name[32] = "";

    pthread_mutex_lock(&g_game_state.state_mutex);
    int team_index = find_team_index(team_id);
    Lobby *lobby = game_state_find_lobby(session->lobby_id);
    if (!lobby) {
        status = STATUS_CONFLICT;
        message = "You are not in a lobby";
    } else if (strcmp(lobby->owner_username, session->username) == 0) {
        status = STATUS_CONFLICT;
        message = "The lobby owner must create a separate team and become its Leader";
    } else if (lobby->is_running) {
        status = STATUS_CONFLICT;
        message = "The match has already started";
    } else if (!session_is_free(session)) {
        status = STATUS_CONFLICT;
        message = "You are already in a team";
    } else if (team_index < 0 ||
               g_game_state.teams[team_index].lobby_id != session->lobby_id) {
        status = STATUS_BAD_REQUEST;
        message = "Team not found in this lobby";
    } else {
        Team *team = &g_game_state.teams[team_index];
        if (team->member_count >= MAX_MEMBERS_PER_TEAM) {
            status = STATUS_CONFLICT;
            message = "The team is full";
        } else if (team->leader_idx < 0 || team->leader_idx >= team->member_count) {
            status = STATUS_ERROR;
            message = "Invalid team Leader data";
        } else {
            strcpy(leader, team->members[team->leader_idx]);
            strcpy(team_name, team->team_name);
            if (!session_find_by_username(leader)) {
                status = STATUS_CONFLICT;
                message = "The team Leader is offline";
            }
            int slot = -1;
            for (int i = 0; i < MAX_PENDING_TEAM_ACTIONS; ++i) {
                if (g_game_state.join_requests[i].active &&
                    g_game_state.join_requests[i].team_id == team_id &&
                    strcmp(g_game_state.join_requests[i].username, session->username) == 0) {
                    status = STATUS_CONFLICT;
                    message = "You have already sent a request to this team";
                    break;
                }
                if (!g_game_state.join_requests[i].active && slot < 0) slot = i;
            }
            if (status == STATUS_OK) {
                request_id = allocate_action_id(0);
                if (slot < 0 || request_id == 0) {
                    status = STATUS_CONFLICT;
                    message = "The join request queue is full";
                } else {
                    JoinRequest *request = &g_game_state.join_requests[slot];
                    request->request_id = request_id;
                    request->team_id = team_id;
                    strncpy(request->username, session->username, sizeof(request->username) - 1);
                    request->active = 1;
                }
            }
        }
    }
    pthread_mutex_unlock(&g_game_state.state_mutex);

    if (status != STATUS_OK) {
        send_response(session, status, message, NULL);
        return;
    }
    cJSON *event = cJSON_CreateObject();
    cJSON_AddNumberToObject(event, "request_id", request_id);
    cJSON_AddNumberToObject(event, "team_id", team_id);
    cJSON_AddStringToObject(event, "team_name", team_name);
    cJSON_AddStringToObject(event, "username", session->username);
    send_to_user(leader, EVENT_JOIN_REQUEST, event);

    cJSON *result = cJSON_CreateObject();
    cJSON_AddNumberToObject(result, "request_id", request_id);
    send_response(session, STATUS_OK, message, result);
}

void handle_approve_join(ClientSession *session, cJSON *data) {
    int request_id, accept;
    if (!session || !get_int_field(data, "request_id", &request_id) ||
        !get_bool_field(data, "accept", &accept)) {
        if (session) send_response(session, STATUS_BAD_REQUEST, "Invalid request_id or accept value", NULL);
        return;
    }

    int status = STATUS_OK;
    const char *message = accept ? "Join request accepted" : "Join request declined";
    Team snapshot;
    char requester[32] = "";
    char requester_message[128] = "";
    int result_team_id = -1;
    char result_team_name[32] = "";
    int notify_requester = 0;
    int request_accepted = 0;
    int changed_team = 0;

    pthread_mutex_lock(&g_game_state.state_mutex);
    int request_index = -1;
    for (int i = 0; i < MAX_PENDING_TEAM_ACTIONS; ++i) {
        if (g_game_state.join_requests[i].active &&
            g_game_state.join_requests[i].request_id == request_id) {
            request_index = i;
            break;
        }
    }
    int team_index = request_index >= 0 ?
                     find_team_index(g_game_state.join_requests[request_index].team_id) : -1;
    if (request_index < 0) {
        status = STATUS_CONFLICT;
        message = "The request does not exist or is no longer valid";
    } else if (team_index < 0) {
        g_game_state.join_requests[request_index].active = 0;
        status = STATUS_CONFLICT;
        message = "The team no longer exists";
    } else {
        Team *team = &g_game_state.teams[team_index];
        if (team->lobby_id != session->lobby_id) {
            status = STATUS_FORBIDDEN;
            message = "This request does not belong to your lobby";
        }
        int leader_index = find_member_index(team, session->username);
        if (status == STATUS_OK &&
            (leader_index < 0 || leader_index != team->leader_idx)) {
            status = STATUS_FORBIDDEN;
            message = "Only the team Leader can approve requests";
        } else if (status == STATUS_OK) {
            JoinRequest *request = &g_game_state.join_requests[request_index];
            strcpy(requester, request->username);
            result_team_id = team->team_id;
            snprintf(result_team_name, sizeof(result_team_name), "%s",
                     team->team_name);
            request->active = 0;
            if (accept) {
                ClientSession *joiner = session_find_by_username(requester);
                Lobby *lobby = game_state_find_lobby(team->lobby_id);
                if (!lobby || lobby->is_running || !session_is_free(joiner) ||
                    joiner->lobby_id != team->lobby_id ||
                    strcmp(lobby->owner_username, requester) == 0) {
                    status = STATUS_CONFLICT;
                    message = "The player cannot join this team";
                } else if (team->member_count >= MAX_MEMBERS_PER_TEAM) {
                    status = STATUS_CONFLICT;
                    message = "The team is full";
                } else {
                    int member_index = team->member_count++;
                    strcpy(team->members[member_index], requester);
                    team->member_ready[member_index] = 0;
                    joiner->team_id = team->team_id;
                    joiner->state = STATE_IN_TEAM;
                    joiner->role = ROLE_MEMBER;
                    invalidate_user_actions(requester);
                    recompute_team_ready(team);
                    sync_team_sessions(team);
                    if (team->member_count >= MAX_MEMBERS_PER_TEAM) {
                        invalidate_full_team_actions(team->team_id);
                    }
                    snapshot = *team;
                    changed_team = 1;
                    request_accepted = 1;
                }
                notify_requester = 1;
                if (request_accepted) {
                    snprintf(requester_message, sizeof(requester_message),
                             "Your request to join the team was accepted.");
                } else {
                    snprintf(requester_message, sizeof(requester_message),
                             "Your request could not be accepted: %s", message);
                }
            } else {
                notify_requester = 1;
                snprintf(requester_message, sizeof(requester_message),
                         "Your request to join the team was declined by the team leader.");
            }
        }
    }
    pthread_mutex_unlock(&g_game_state.state_mutex);

    if (status != STATUS_OK) {
        send_response(session, status, message, NULL);
    } else {
        send_response(session, STATUS_OK, message, NULL);
    }

    if (notify_requester) {
        cJSON *event = cJSON_CreateObject();
        cJSON_AddNumberToObject(event, "request_id", request_id);
        cJSON_AddNumberToObject(event, "team_id", result_team_id);
        cJSON_AddStringToObject(event, "team_name", result_team_name);
        cJSON_AddBoolToObject(event, "accepted", request_accepted);
        cJSON_AddStringToObject(event, "msg", requester_message);
        send_to_user(requester, EVENT_JOIN_REQUEST_RESULT, event);
    }

    if (status != STATUS_OK) return;
    if (changed_team) {
        broadcast_to_lobby(snapshot.lobby_id, EVENT_TEAM_UPDATE,
                           make_team_update(&snapshot, "MEMBER_JOINED"));
    }
}

void handle_invite_player(ClientSession *session, cJSON *data) {
    const char *username;
    if (!session || !get_string_field(data, "username", &username) ||
        strlen(username) >= sizeof(((TeamInvitation *)0)->username)) {
        if (session) send_response(session, STATUS_BAD_REQUEST, "Invalid username", NULL);
        return;
    }

    int status = STATUS_OK;
    const char *message = "Invitation sent";
    int invite_id = 0;
    int team_id = -1;
    char team_name[32] = "";
    char inviter[32] = "";

    pthread_mutex_lock(&g_game_state.state_mutex);
    int team_index = find_team_index(session->team_id);
    Lobby *lobby = game_state_find_lobby(session->lobby_id);
    if (!lobby) {
        status = STATUS_CONFLICT;
        message = "You are not in a lobby";
    } else if (lobby->is_running) {
        status = STATUS_CONFLICT;
        message = "The match has already started";
    } else if (team_index < 0) {
        status = STATUS_CONFLICT;
        message = "You are not in a team";
    } else {
        Team *team = &g_game_state.teams[team_index];
        int leader_index = find_member_index(team, session->username);
        ClientSession *invitee = session_find_by_username(username);
        if (team->lobby_id != session->lobby_id) {
            status = STATUS_FORBIDDEN;
            message = "This team does not belong to your lobby";
        } else if (leader_index < 0 || leader_index != team->leader_idx) {
            status = STATUS_FORBIDDEN;
            message = "Only the team Leader can send invitations";
        } else if (strcmp(username, session->username) == 0) {
            status = STATUS_BAD_REQUEST;
            message = "You cannot invite yourself";
        } else if (!session_is_free(invitee) ||
                   invitee->lobby_id != session->lobby_id) {
            status = STATUS_CONFLICT;
            message = "The player must be in the same lobby and not already on a team";
        } else if (strcmp(lobby->owner_username, username) == 0) {
            status = STATUS_CONFLICT;
            message = "The lobby owner must create a separate team and become its Leader";
        } else if (team->member_count >= MAX_MEMBERS_PER_TEAM) {
            status = STATUS_CONFLICT;
            message = "The team is full";
        } else {
            int slot = -1;
            for (int i = 0; i < MAX_PENDING_TEAM_ACTIONS; ++i) {
                if (g_game_state.invitations[i].active &&
                    g_game_state.invitations[i].team_id == team->team_id &&
                    strcmp(g_game_state.invitations[i].username, username) == 0) {
                    status = STATUS_CONFLICT;
                    message = "The player has already been invited to this team";
                    break;
                }
                if (!g_game_state.invitations[i].active && slot < 0) slot = i;
            }
            if (status == STATUS_OK) {
                invite_id = allocate_action_id(1);
                if (slot < 0 || invite_id == 0) {
                    status = STATUS_CONFLICT;
                    message = "The invitation queue is full";
                } else {
                    TeamInvitation *invite = &g_game_state.invitations[slot];
                    invite->invite_id = invite_id;
                    invite->team_id = team->team_id;
                    strncpy(invite->username, username, sizeof(invite->username) - 1);
                    strncpy(invite->inviter, session->username,
                            sizeof(invite->inviter) - 1);
                    invite->active = 1;
                    team_id = team->team_id;
                    strcpy(team_name, team->team_name);
                    strcpy(inviter, session->username);
                }
            }
        }
    }
    pthread_mutex_unlock(&g_game_state.state_mutex);

    if (status != STATUS_OK) {
        send_response(session, status, message, NULL);
        return;
    }
    cJSON *event = cJSON_CreateObject();
    cJSON_AddNumberToObject(event, "invite_id", invite_id);
    cJSON_AddNumberToObject(event, "team_id", team_id);
    cJSON_AddStringToObject(event, "team_name", team_name);
    cJSON_AddStringToObject(event, "leader", inviter);
    send_to_user(username, EVENT_TEAM_INVITE, event);
    cJSON *result = cJSON_CreateObject();
    cJSON_AddNumberToObject(result, "invite_id", invite_id);
    send_response(session, STATUS_OK, message, result);
}

void handle_respond_invite(ClientSession *session, cJSON *data) {
    int invite_id, accept;
    if (!session || !get_int_field(data, "invite_id", &invite_id) ||
        !get_bool_field(data, "accept", &accept)) {
        if (session) send_response(session, STATUS_BAD_REQUEST, "Invalid invite_id or accept value", NULL);
        return;
    }

    int status = STATUS_OK;
    const char *message = accept ? "Invitation accepted" : "Invitation declined";
    Team snapshot;
    char inviter[32] = "";
    char invitee[32] = "";
    char team_name[32] = "";
    char result_message[160] = "";
    int result_team_id = -1;
    int notify_inviter = 0;
    int invite_accepted = 0;
    int changed_team = 0;

    pthread_mutex_lock(&g_game_state.state_mutex);
    int invite_index = -1;
    for (int i = 0; i < MAX_PENDING_TEAM_ACTIONS; ++i) {
        if (g_game_state.invitations[i].active &&
            g_game_state.invitations[i].invite_id == invite_id) {
            invite_index = i;
            break;
        }
    }
    int team_index = invite_index >= 0 ?
                     find_team_index(g_game_state.invitations[invite_index].team_id) : -1;
    if (invite_index < 0 ||
        strcmp(g_game_state.invitations[invite_index].username, session->username) != 0) {
        status = STATUS_CONFLICT;
        message = "The invitation does not exist or does not belong to you";
    } else {
        TeamInvitation *invite = &g_game_state.invitations[invite_index];
        snprintf(inviter, sizeof(inviter), "%s", invite->inviter);
        snprintf(invitee, sizeof(invitee), "%s", session->username);
        result_team_id = invite->team_id;
        invite->active = 0;
        notify_inviter = inviter[0] != '\0';

        if (team_index < 0) {
            status = STATUS_CONFLICT;
            message = "The team no longer exists";
        } else {
            Team *team = &g_game_state.teams[team_index];
            Lobby *lobby = game_state_find_lobby(team->lobby_id);
            snprintf(team_name, sizeof(team_name), "%s", team->team_name);
            if (team->lobby_id != session->lobby_id || !lobby) {
                status = STATUS_CONFLICT;
                message = "This invitation does not belong to your lobby";
            }
            if (status == STATUS_OK && accept) {
                if (lobby->is_running || !session_is_free(session) ||
                    strcmp(lobby->owner_username, session->username) == 0) {
                    status = STATUS_CONFLICT;
                    message = "You cannot join this team";
                } else if (team->member_count >= MAX_MEMBERS_PER_TEAM) {
                    status = STATUS_CONFLICT;
                    message = "The team is full";
                } else {
                    int member_index = team->member_count++;
                    strcpy(team->members[member_index], session->username);
                    team->member_ready[member_index] = 0;
                    session->team_id = team->team_id;
                    session->state = STATE_IN_TEAM;
                    session->role = ROLE_MEMBER;
                    invalidate_user_actions(session->username);
                    recompute_team_ready(team);
                    sync_team_sessions(team);
                    if (team->member_count >= MAX_MEMBERS_PER_TEAM) {
                        invalidate_full_team_actions(team->team_id);
                    }
                    snapshot = *team;
                    changed_team = 1;
                    invite_accepted = 1;
                }
            }
        }

        if (invite_accepted) {
            snprintf(result_message, sizeof(result_message),
                     "%s accepted your invitation to team %s.",
                     invitee, team_name);
        } else if (!accept && status == STATUS_OK) {
            snprintf(result_message, sizeof(result_message),
                     "%s declined your invitation to team %s.",
                     invitee, team_name);
        } else {
            snprintf(result_message, sizeof(result_message),
                     "Your invitation to %s could not be accepted: %s",
                     invitee, message);
        }
    }
    pthread_mutex_unlock(&g_game_state.state_mutex);

    if (status != STATUS_OK) {
        send_response(session, status, message, NULL);
    } else {
        send_response(session, STATUS_OK, message, NULL);
    }

    if (notify_inviter) {
        cJSON *event = cJSON_CreateObject();
        cJSON_AddNumberToObject(event, "invite_id", invite_id);
        cJSON_AddNumberToObject(event, "team_id", result_team_id);
        cJSON_AddStringToObject(event, "team_name", team_name);
        cJSON_AddStringToObject(event, "username", invitee);
        cJSON_AddBoolToObject(event, "accepted", invite_accepted);
        cJSON_AddStringToObject(event, "msg", result_message);
        send_to_user(inviter, EVENT_TEAM_INVITE_RESULT, event);
    }

    if (status != STATUS_OK) return;
    if (changed_team) {
        broadcast_to_lobby(snapshot.lobby_id, EVENT_TEAM_UPDATE,
                           make_team_update(&snapshot, "MEMBER_JOINED"));
    }
}

void handle_leave_team(ClientSession *session, cJSON *data) {
    (void)data;
    if (!session) return;

    int status = STATUS_OK;
    const char *message = "Left the team";
    Team snapshot;
    int changed_team = 0;
    int disbanded_team = 0;
    int lobby_deleted = 0;
    int team_id = session->team_id;
    int lobby_id = session->lobby_id;
    char lobby_name[LOBBY_NAME_LEN] = "";
    char team_name[32] = "";
    char removed[32] = "";
    cJSON *lobby_event = NULL;
    JoinRequestCancellations cancellations = { 0 };

    pthread_mutex_lock(&g_game_state.state_mutex);
    int team_index = find_team_index(team_id);
    Lobby *lobby = game_state_find_lobby(lobby_id);
    if (!lobby || team_index < 0 ||
        g_game_state.teams[team_index].lobby_id != lobby_id) {
        status = STATUS_CONFLICT;
        message = "You are not in a team in this lobby";
    } else if (lobby->is_running) {
        status = STATUS_CONFLICT;
        message = "You cannot leave the team while a match is in progress";
    } else {
        Team *team = &g_game_state.teams[team_index];
        int was_owner = strcmp(lobby->owner_username, session->username) == 0;
        int member_index = find_member_index(team, session->username);
        if (member_index < 0) {
            status = STATUS_CONFLICT;
            message = "The member is not on this team";
        } else {
            int old_team_index = team_index;
            snprintf(team_name, sizeof(team_name), "%s", team->team_name);
            remove_member(team, member_index, removed);
            invalidate_user_actions(removed);
            if (team->member_count == 0) {
                erase_team(team_index, &cancellations);
                disbanded_team = 1;
                if (was_owner && lobby_team_count(lobby_id) > 0) {
                    int next_index = find_next_team_leader(lobby_id, old_team_index);
                    if (next_index >= 0) {
                        assign_lobby_owner(lobby, &g_game_state.teams[next_index]);
                    }
                }
            } else {
                snapshot = *team;
                changed_team = 1;
                if (was_owner) assign_lobby_owner(lobby, team);
            }
            if (lobby_team_count(lobby_id) == 0) {
                lobby_deleted = 1;
                snprintf(lobby_name, sizeof(lobby_name), "%s", lobby->lobby_name);
                erase_lobby((int)(lobby - g_game_state.lobbies));
            } else {
                lobby_event = make_lobby_update(lobby, "TEAM_MEMBER_LEFT");
            }
        }
    }
    pthread_mutex_unlock(&g_game_state.state_mutex);

    if (status != STATUS_OK) {
        send_response(session, status, message, NULL);
        return;
    }
    send_response(session, STATUS_OK, message, NULL);
    if (changed_team) {
        broadcast_to_lobby(lobby_id, EVENT_TEAM_UPDATE,
                           make_team_update(&snapshot, "MEMBER_LEFT"));
    } else if (disbanded_team) {
        broadcast_team_removed(lobby_id, team_id, team_name);
    }
    if (lobby_deleted) {
        cJSON *event = make_lobby_deleted_event(lobby_id, lobby_name);
        if (event) broadcast_all(EVENT_LOBBY_UPDATED, event);
    } else if (lobby_event) {
        broadcast_all(EVENT_LOBBY_UPDATED, lobby_event);
    }
    notify_join_request_cancellations(&cancellations);
}

void handle_kick_member(ClientSession *session, cJSON *data) {
    const char *target;
    if (!session || !get_string_field(data, "target", &target) ||
        strlen(target) >= sizeof(((Team *)0)->members[0])) {
        if (session) send_response(session, STATUS_BAD_REQUEST, "Invalid target", NULL);
        return;
    }

    int status = STATUS_OK;
    const char *message = "Member removed from the team";
    Team snapshot;
    int changed_team = 0;
    char removed[32] = "";

    pthread_mutex_lock(&g_game_state.state_mutex);
    int team_index = find_team_index(session->team_id);
    Lobby *lobby = game_state_find_lobby(session->lobby_id);
    if (!lobby || team_index < 0 ||
        g_game_state.teams[team_index].lobby_id != session->lobby_id) {
        status = STATUS_CONFLICT;
        message = "You are not in a team in this lobby";
    } else if (lobby->is_running) {
        status = STATUS_CONFLICT;
        message = "You cannot remove a member while a match is in progress";
    } else {
        Team *team = &g_game_state.teams[team_index];
        int leader_index = find_member_index(team, session->username);
        int target_index = find_member_index(team, target);
        if (leader_index < 0 || leader_index != team->leader_idx) {
            status = STATUS_FORBIDDEN;
            message = "Only the team Leader can remove members";
        } else if (strcmp(target, session->username) == 0) {
            status = STATUS_BAD_REQUEST;
            message = "The Leader cannot remove themselves; use LEAVE_TEAM instead";
        } else if (target_index < 0) {
            status = STATUS_BAD_REQUEST;
            message = "The player is not on this team";
        } else {
            remove_member(team, target_index, removed);
            invalidate_user_actions(removed);
            snapshot = *team;
            changed_team = 1;
        }
    }
    pthread_mutex_unlock(&g_game_state.state_mutex);

    if (status != STATUS_OK) {
        send_response(session, status, message, NULL);
        return;
    }
    send_response(session, STATUS_OK, message, NULL);
    if (changed_team) {
        broadcast_to_lobby(snapshot.lobby_id, EVENT_TEAM_UPDATE,
                           make_team_update(&snapshot, "MEMBER_KICKED"));
    }
}

void handle_toggle_ready(ClientSession *session, cJSON *data) {
    int ready;
    if (!session || !get_bool_field(data, "ready", &ready)) {
        if (session) send_response(session, STATUS_BAD_REQUEST, "ready must be a boolean", NULL);
        return;
    }

    int status = STATUS_OK;
    const char *message = "Ready status updated";
    Team snapshot;
    int changed_team = 0;

    pthread_mutex_lock(&g_game_state.state_mutex);
    int team_index = find_team_index(session->team_id);
    Lobby *lobby = game_state_find_lobby(session->lobby_id);
    if (!lobby) {
        status = STATUS_CONFLICT;
        message = "You are not in a lobby";
    } else if (lobby->is_running) {
        status = STATUS_CONFLICT;
        message = "The match has already started";
    } else if (team_index < 0 ||
               g_game_state.teams[team_index].lobby_id != session->lobby_id) {
        status = STATUS_CONFLICT;
        message = "You are not in a team in this lobby";
    } else {
        Team *team = &g_game_state.teams[team_index];
        int member_index = find_member_index(team, session->username);
        if (member_index < 0) {
            status = STATUS_CONFLICT;
            message = "You are not a member of this team";
        } else {
            team->member_ready[member_index] = ready;
            recompute_team_ready(team);
            snapshot = *team;
            changed_team = 1;
        }
    }
    pthread_mutex_unlock(&g_game_state.state_mutex);

    if (status != STATUS_OK) {
        send_response(session, status, message, NULL);
        return;
    }
    send_response(session, STATUS_OK, message, NULL);
    if (changed_team) {
        broadcast_to_lobby(snapshot.lobby_id, EVENT_TEAM_UPDATE,
                           make_team_update(&snapshot, "READY_CHANGED"));
    }
}
