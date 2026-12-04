// =============================================================================
// File   : client/ui/view.c
// Purpose: Mutex-backed client snapshot. Auth replies are applied. Game and
//          lobby payloads are not, until the handlers that produce them exist.
// =============================================================================

#include "view.h"
#include <pthread.h>
#include <stdio.h>
#include <string.h>

static ClientView       g_view;
static char             g_pending[32];
static pthread_mutex_t  g_mu = PTHREAD_MUTEX_INITIALIZER;

static void toast_locked(const char *msg, int kind) {
    if (!msg) msg = "";
    snprintf(g_view.toast, sizeof(g_view.toast), "%s", msg);
    g_view.toast_kind = kind;
}

static void note_unwired_event(const char *name) {
    char line[96];
    snprintf(line, sizeof(line), "NOT WIRED: event %s", name ? name : "?");
    toast_locked(line, TOAST_UNWIRED);
}

static int json_int(const cJSON *object, const char *key, int fallback) {
    cJSON *item = cJSON_GetObjectItem(object, key);
    return cJSON_IsNumber(item) ? item->valueint : fallback;
}

static const char *json_string(const cJSON *object, const char *key) {
    cJSON *item = cJSON_GetObjectItem(object, key);
    return cJSON_IsString(item) && item->valuestring ? item->valuestring : "";
}

static void clear_my_team_locked(void) {
    g_view.my_team_id = -1;
    g_view.my_team_ready = 0;
    g_view.my_team_leader = 0;
}

static void reset_team_state_locked(void) {
    clear_my_team_locked();
    g_view.selected_team_id = -1;
    g_view.team_count = 0;
    g_view.teams_known = 0;
    g_view.incoming_request_id = 0;
    g_view.incoming_requester[0] = '\0';
    g_view.incoming_invite_id = 0;
    g_view.incoming_inviter[0] = '\0';
}

static void reset_lobby_state_locked(void) {
    g_view.my_lobby_id = -1;
    g_view.my_lobby_name[0] = '\0';
    g_view.lobby_owner[0] = '\0';
    g_view.lobby_is_running = 0;
    g_view.selected_lobby_id = -1;
    g_view.lobby_count = 0;
    g_view.lobbies_known = 0;
    reset_team_state_locked();
}

static void clear_current_lobby_locked(void) {
    g_view.my_lobby_id = -1;
    g_view.my_lobby_name[0] = '\0';
    g_view.lobby_owner[0] = '\0';
    g_view.lobby_is_running = 0;
    reset_team_state_locked();
}

static void apply_lobby_locked(const cJSON *payload) {
    int lobby_id = json_int(payload, "lobby_id", -1);
    if (lobby_id < 0) return;
    const char *action = json_string(payload, "action");
    if (strcmp(action, "DELETED") == 0) {
        for (int i = 0; i < g_view.lobby_count; ++i) {
            if (g_view.lobbies[i].lobby_id != lobby_id) continue;
            for (int j = i; j < g_view.lobby_count - 1; ++j) {
                g_view.lobbies[j] = g_view.lobbies[j + 1];
            }
            --g_view.lobby_count;
            break;
        }
        if (g_view.my_lobby_id == lobby_id) clear_current_lobby_locked();
        return;
    }

    int index = -1;
    for (int i = 0; i < g_view.lobby_count; ++i) {
        if (g_view.lobbies[i].lobby_id == lobby_id) {
            index = i;
            break;
        }
    }
    if (index < 0 && g_view.lobby_count < MAX_CLIENTS) {
        index = g_view.lobby_count++;
    }
    if (index >= 0) {
        LobbyRow *row = &g_view.lobbies[index];
        row->lobby_id = lobby_id;
        snprintf(row->lobby_name, sizeof(row->lobby_name), "%s",
                 json_string(payload, "lobby_name"));
        snprintf(row->owner, sizeof(row->owner), "%s", json_string(payload, "owner"));
        row->team_count = json_int(payload, "team_count", row->team_count);
        row->player_count = json_int(payload, "player_count", row->player_count);
        snprintf(row->status, sizeof(row->status), "%s",
                 json_string(payload, "status"));
    }
    if (g_view.my_lobby_id == lobby_id) {
        snprintf(g_view.my_lobby_name, sizeof(g_view.my_lobby_name), "%s",
                 json_string(payload, "lobby_name"));
        snprintf(g_view.lobby_owner, sizeof(g_view.lobby_owner), "%s",
                 json_string(payload, "owner"));
        g_view.lobby_is_running = strcmp(json_string(payload, "status"), "PLAYING") == 0;
    }
}

static void apply_team_locked(const cJSON *payload) {
    int team_id = json_int(payload, "team_id", -1);
    int lobby_id = json_int(payload, "lobby_id", g_view.my_lobby_id);
    if (team_id < 0) return;
    const char *action = json_string(payload, "action");
    int index = -1;
    for (int i = 0; i < g_view.team_count; ++i) {
        if (g_view.teams[i].team_id == team_id) {
            index = i;
            break;
        }
    }
    if (strcmp(action, "DISBANDED") == 0) {
        if (index >= 0) {
            for (int i = index; i < g_view.team_count - 1; ++i) {
                g_view.teams[i] = g_view.teams[i + 1];
            }
            --g_view.team_count;
        }
        if (g_view.my_team_id == team_id) clear_my_team_locked();
        return;
    }
    int is_new = index < 0;
    if (is_new && g_view.team_count < MAX_TEAMS) index = g_view.team_count++;
    if (index < 0) return;

    TeamRow *row = &g_view.teams[index];
    if (is_new) memset(row, 0, sizeof(*row));
    row->team_id = team_id;
    row->lobby_id = lobby_id;
    snprintf(row->team_name, sizeof(row->team_name), "%s",
             json_string(payload, "team_name"));
    snprintf(row->leader, sizeof(row->leader), "%s",
             json_string(payload, "leader"));
    row->member_count = json_int(payload, "member_count", row->member_count);
    cJSON *ready = cJSON_GetObjectItem(payload, "is_ready");
    if (cJSON_IsBool(ready)) row->is_ready = cJSON_IsTrue(ready);
    g_view.teams_known = 1;

    cJSON *members = cJSON_GetObjectItem(payload, "members");
    if (cJSON_IsArray(members)) {
        memset(row->members, 0, sizeof(row->members));
        row->roster_count = 0;
        row->members_loaded = 1;
        int is_member = 0;
        int member_total = cJSON_GetArraySize(members);
        for (int i = 0; i < member_total &&
                        row->roster_count < MAX_MEMBERS_PER_TEAM; ++i) {
            cJSON *member = cJSON_GetArrayItem(members, i);
            const char *username = json_string(member, "username");
            if (!username[0]) continue;

            TeamMemberRow *member_row = &row->members[row->roster_count++];
            snprintf(member_row->username, sizeof(member_row->username), "%s",
                     username);
            member_row->is_leader =
                strcmp(json_string(member, "role"), "LEADER") == 0;
            member_row->ready =
                cJSON_IsTrue(cJSON_GetObjectItem(member, "ready"));

            if (strcmp(json_string(member, "role"), "LEADER") == 0) {
                snprintf(row->leader, sizeof(row->leader), "%s",
                         username);
            }
            if (strcmp(username, g_view.username) == 0) {
                is_member = 1;
                g_view.my_team_id = team_id;
                g_view.my_lobby_id = lobby_id;
                g_view.my_team_leader = member_row->is_leader;
                g_view.my_team_ready = member_row->ready;
            }
        }
        if (!is_member && g_view.my_team_id == team_id) {
            int was_kicked = strcmp(action, "MEMBER_KICKED") == 0;
            clear_my_team_locked();
            if (was_kicked) {
                toast_locked("You were kicked from the team.", TOAST_ERROR);
            }
        }
    }
}

static void apply_lobby_list_locked(const cJSON *data) {
    cJSON *lobbies = cJSON_GetObjectItem(data, "lobbies");
    if (!cJSON_IsArray(lobbies)) return;
    g_view.lobby_count = 0;
    int count = cJSON_GetArraySize(lobbies);
    for (int i = 0; i < count && g_view.lobby_count < MAX_CLIENTS; ++i) {
        cJSON *item = cJSON_GetArrayItem(lobbies, i);
        int lobby_id = json_int(item, "lobby_id", -1);
        if (lobby_id < 0) continue;
        LobbyRow *row = &g_view.lobbies[g_view.lobby_count++];
        memset(row, 0, sizeof(*row));
        row->lobby_id = lobby_id;
        snprintf(row->lobby_name, sizeof(row->lobby_name), "%s",
                 json_string(item, "lobby_name"));
        snprintf(row->owner, sizeof(row->owner), "%s", json_string(item, "owner"));
        row->team_count = json_int(item, "team_count", 0);
        row->player_count = json_int(item, "player_count", 0);
        snprintf(row->status, sizeof(row->status), "%s", json_string(item, "status"));
    }
    g_view.lobbies_known = 1;
}

static void apply_team_list_locked(const cJSON *data) {
    cJSON *teams = cJSON_GetObjectItem(data, "teams");
    if (!cJSON_IsArray(teams)) return;
    TeamRow previous[MAX_TEAMS];
    int previous_count = g_view.team_count;
    memcpy(previous, g_view.teams, sizeof(previous));
    g_view.team_count = 0;
    int count = cJSON_GetArraySize(teams);
    for (int i = 0; i < count && g_view.team_count < MAX_TEAMS; ++i) {
        cJSON *item = cJSON_GetArrayItem(teams, i);
        TeamRow *row = &g_view.teams[g_view.team_count++];
        memset(row, 0, sizeof(*row));
        row->team_id = json_int(item, "team_id", -1);
        row->lobby_id = json_int(item, "lobby_id", g_view.my_lobby_id);
        snprintf(row->team_name, sizeof(row->team_name), "%s",
                 json_string(item, "team_name"));
        snprintf(row->leader, sizeof(row->leader), "%s", json_string(item, "leader"));
        row->member_count = json_int(item, "member_count", 0);
        cJSON *ready = cJSON_GetObjectItem(item, "is_ready");
        row->is_ready = cJSON_IsTrue(ready);
        for (int j = 0; j < previous_count; ++j) {
            if (previous[j].team_id != row->team_id) continue;
            memcpy(row->members, previous[j].members, sizeof(row->members));
            row->roster_count = previous[j].roster_count;
            row->members_loaded = previous[j].members_loaded;
            break;
        }
    }
    g_view.teams_known = 1;
}

void view_init(void) {
    pthread_mutex_lock(&g_mu);
    memset(&g_view, 0, sizeof(g_view));
    g_view.screen = SCREEN_LOGIN;
    g_view.my_team_id = -1;
    g_view.my_lobby_id = -1;
    g_view.selected_lobby_id = -1;
    g_view.selected_team_id = -1;
    for (int i = 0; i < MINE_COUNT; i++) {
        g_view.mines[i].site_id = i + 1;
    }
    for (int i = 0; i < CASTLE_COUNT; i++) {
        g_view.castles[i].castle_id = i + 1;
        g_view.castles[i].owner_team_id = -1;
    }
    g_pending[0] = '\0';
    pthread_mutex_unlock(&g_mu);
}

void view_copy(ClientView *out) {
    if (!out) return;
    pthread_mutex_lock(&g_mu);
    *out = g_view;
    pthread_mutex_unlock(&g_mu);
}

void view_set_toast(const char *msg, int kind) {
    pthread_mutex_lock(&g_mu);
    toast_locked(msg, kind);
    pthread_mutex_unlock(&g_mu);
}

void view_set_screen(ScreenId screen) {
    pthread_mutex_lock(&g_mu);
    g_view.screen = screen;
    pthread_mutex_unlock(&g_mu);
}

void view_set_link(int up) {
    pthread_mutex_lock(&g_mu);
    g_view.link_up = up ? 1 : 0;
    pthread_mutex_unlock(&g_mu);
}

void view_observe_link(int up) {
    pthread_mutex_lock(&g_mu);
    if (g_view.link_up && !up) {
        g_view.link_up = 0;
        g_pending[0] = '\0';
        g_view.pending[0] = '\0';
        toast_locked("Disconnected from server.", TOAST_ERROR);
    }
    pthread_mutex_unlock(&g_mu);
}

void view_leave_local(void) {
    pthread_mutex_lock(&g_mu);
    g_view.logged_in = 0;
    g_view.username[0] = '\0';
    g_view.screen = SCREEN_LOGIN;
    reset_lobby_state_locked();
    g_pending[0] = '\0';
    g_view.pending[0] = '\0';
    g_view.toast[0] = '\0';
    pthread_mutex_unlock(&g_mu);
}

int view_begin_command(const char *cmd) {
    int ok = 0;
    pthread_mutex_lock(&g_mu);
    if (g_pending[0] == '\0' && cmd && cmd[0]) {
        snprintf(g_pending, sizeof(g_pending), "%s", cmd);
        snprintf(g_view.pending, sizeof(g_view.pending), "%s", cmd);
        ok = 1;
    }
    pthread_mutex_unlock(&g_mu);
    return ok;
}

void view_end_command(void) {
    pthread_mutex_lock(&g_mu);
    g_pending[0] = '\0';
    g_view.pending[0] = '\0';
    pthread_mutex_unlock(&g_mu);
}

static void clear_pending_locked(void) {
    g_pending[0] = '\0';
    g_view.pending[0] = '\0';
}

void view_on_message(cJSON *msg) {
    if (!msg) return;

    pthread_mutex_lock(&g_mu);

    cJSON *event_item = cJSON_GetObjectItem(msg, "event");
    if (event_item && cJSON_IsString(event_item)) {
        cJSON *payload = cJSON_GetObjectItem(msg, "payload");
        if (strcmp(event_item->valuestring, EVENT_LOBBY_UPDATED) == 0) {
            apply_lobby_locked(payload);
        } else if (strcmp(event_item->valuestring, EVENT_TEAM_UPDATE) == 0) {
            apply_team_locked(payload);
        } else if (strcmp(event_item->valuestring, EVENT_GAME_STARTED) == 0) {
            g_view.lobby_is_running = 1;
            g_view.screen = SCREEN_GAME;
            toast_locked("Match started.", TOAST_INFO);
        } else if (strcmp(event_item->valuestring, EVENT_MATCH_RESULT) == 0) {
            g_view.lobby_is_running = 0;
            g_view.screen = SCREEN_LOBBY;
            toast_locked("Match finished.", TOAST_INFO);
        } else if (strcmp(event_item->valuestring, EVENT_JOIN_REQUEST) == 0) {
            g_view.incoming_request_id = json_int(payload, "request_id", 0);
            snprintf(g_view.incoming_requester, sizeof(g_view.incoming_requester),
                     "%s", json_string(payload, "username"));
            toast_locked("A player requested to join your team.", TOAST_INFO);
        } else if (strcmp(event_item->valuestring, EVENT_JOIN_REQUEST_RESULT) == 0) {
            const char *message = json_string(payload, "msg");
            toast_locked(message[0] ? message : "Your team join request was resolved.",
                         cJSON_IsTrue(cJSON_GetObjectItem(payload, "accepted"))
                             ? TOAST_INFO : TOAST_ERROR);
        } else if (strcmp(event_item->valuestring,
                          EVENT_JOIN_REQUEST_CANCELLED) == 0) {
            int request_id = json_int(payload, "request_id", 0);
            if (g_view.incoming_request_id == request_id) {
                g_view.incoming_request_id = 0;
                g_view.incoming_requester[0] = '\0';
            }
            const char *message = json_string(payload, "msg");
            toast_locked(message[0] ? message : "A join request was cancelled.",
                         TOAST_INFO);
        } else if (strcmp(event_item->valuestring, EVENT_TEAM_INVITE) == 0) {
            g_view.incoming_invite_id = json_int(payload, "invite_id", 0);
            snprintf(g_view.incoming_inviter, sizeof(g_view.incoming_inviter),
                     "%s", json_string(payload, "leader"));
            toast_locked("You received a team invitation.", TOAST_INFO);
        } else if (strcmp(event_item->valuestring, EVENT_TEAM_INVITE_RESULT) == 0) {
            const char *message = json_string(payload, "msg");
            toast_locked(message[0] ? message : "Your team invitation was resolved.",
                         cJSON_IsTrue(cJSON_GetObjectItem(payload, "accepted"))
                             ? TOAST_INFO : TOAST_ERROR);
        } else {
            note_unwired_event(event_item->valuestring);
        }
        pthread_mutex_unlock(&g_mu);
        return;
    }

    cJSON *status_item = cJSON_GetObjectItem(msg, "status");
    cJSON *msg_item = cJSON_GetObjectItem(msg, "msg");
    int code = (status_item && cJSON_IsNumber(status_item)) ? status_item->valueint : 0;
    const char *text = (msg_item && cJSON_IsString(msg_item)) ? msg_item->valuestring : "";
    int ok = (code >= 200 && code < 300);

    if (strcmp(g_pending, CMD_LOGIN) == 0 && code == STATUS_OK) {
        cJSON *data = cJSON_GetObjectItem(msg, "data");
        cJSON *user = data ? cJSON_GetObjectItem(data, "username") : NULL;
        if (user && cJSON_IsString(user)) {
            snprintf(g_view.username, sizeof(g_view.username), "%s", user->valuestring);
        }
        g_view.logged_in = 1;
        g_view.screen = SCREEN_LOBBY;
        reset_lobby_state_locked();
        toast_locked(text[0] ? text : "Logged in.", TOAST_INFO);
        clear_pending_locked();
        pthread_mutex_unlock(&g_mu);
        return;
    }

    if (strcmp(g_pending, CMD_LOGOUT) == 0 && code == STATUS_OK) {
        g_view.logged_in = 0;
        g_view.username[0] = '\0';
        g_view.screen = SCREEN_LOGIN;
        reset_lobby_state_locked();
        toast_locked(text[0] ? text : "Logged out.", TOAST_INFO);
        clear_pending_locked();
        pthread_mutex_unlock(&g_mu);
        return;
    }

    cJSON *data = cJSON_GetObjectItem(msg, "data");
    if (ok && strcmp(g_pending, CMD_LIST_LOBBIES) == 0) {
        apply_lobby_list_locked(data);
    } else if (ok && (strcmp(g_pending, CMD_CREATE_LOBBY) == 0 ||
                      strcmp(g_pending, CMD_JOIN_LOBBY) == 0)) {
        int lobby_id = json_int(data, "lobby_id", -1);
        if (lobby_id >= 0) {
            if (g_view.my_lobby_id != lobby_id) reset_team_state_locked();
            g_view.my_lobby_id = lobby_id;
            if (json_string(data, "lobby_name")[0]) {
                apply_lobby_locked(data);
            } else {
                for (int i = 0; i < g_view.lobby_count; ++i) {
                    if (g_view.lobbies[i].lobby_id == lobby_id) {
                        snprintf(g_view.my_lobby_name,
                                 sizeof(g_view.my_lobby_name), "%s",
                                 g_view.lobbies[i].lobby_name);
                        snprintf(g_view.lobby_owner, sizeof(g_view.lobby_owner),
                                 "%s", g_view.lobbies[i].owner);
                        g_view.lobby_is_running =
                            strcmp(g_view.lobbies[i].status, "PLAYING") == 0;
                        break;
                    }
                }
            }
            g_view.my_lobby_id = lobby_id;
            if (strcmp(g_pending, CMD_CREATE_LOBBY) == 0) {
                apply_team_locked(cJSON_GetObjectItem(data, "team"));
            }
        }
    } else if (ok && strcmp(g_pending, CMD_LEAVE_LOBBY) == 0) {
        clear_current_lobby_locked();
    } else if (ok && strcmp(g_pending, CMD_LIST_TEAMS) == 0) {
        apply_team_list_locked(data);
    } else if (ok && strcmp(g_pending, CMD_CREATE_TEAM) == 0) {
        apply_team_locked(data);
    } else if (ok && strcmp(g_pending, CMD_LIST_MEMBERS) == 0) {
        apply_team_locked(data);
    } else if (ok && strcmp(g_pending, CMD_LEAVE_TEAM) == 0) {
        clear_my_team_locked();
    } else if (ok && strcmp(g_pending, CMD_DISBAND_TEAM) == 0) {
        clear_my_team_locked();
    } else if (ok && strcmp(g_pending, CMD_APPROVE_JOIN) == 0) {
        g_view.incoming_request_id = 0;
        g_view.incoming_requester[0] = '\0';
    } else if (ok && strcmp(g_pending, CMD_RESPOND_INVITE) == 0) {
        g_view.incoming_invite_id = 0;
        g_view.incoming_inviter[0] = '\0';
    } else if (ok && strcmp(g_pending, CMD_TOGGLE_READY) == 0) {
        g_view.my_team_ready = !g_view.my_team_ready;
    } else if (ok && strcmp(g_pending, CMD_START_GAME) == 0) {
        g_view.lobby_is_running = 1;
        g_view.screen = SCREEN_GAME;
    }
    toast_locked(text[0] ? text : "Empty response.", ok ? TOAST_INFO : TOAST_ERROR);
    clear_pending_locked();
    pthread_mutex_unlock(&g_mu);
}
