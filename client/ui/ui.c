// =============================================================================
// File   : client/ui/ui.c
// Purpose: Open the window, copy the snapshot, draw one screen, draw the toast.
// =============================================================================

#include "ui.h"
#include "../net_client.h"
#include "../../common/cJSON.h"
#include "../../common/member4_radar.h"

static int send_auth(const char *cmd, const char *username, const char *password) {
    if (!client_is_connected()) {
        view_set_toast("Not connected.", TOAST_ERROR);
        return 0;
    }
    if (!username || !password || username[0] == '\0' || password[0] == '\0') {
        view_set_toast("Enter a username and a password.", TOAST_ERROR);
        return 0;
    }
    if (!view_begin_command(cmd)) {
        view_set_toast("Waiting for the server...", TOAST_INFO);
        return 0;
    }

    cJSON *json = cJSON_CreateObject();
    cJSON *data = cJSON_CreateObject();
    if (!json || !data) {
        cJSON_Delete(json);
        cJSON_Delete(data);
        view_end_command();
        view_set_toast("Could not build the request.", TOAST_ERROR);
        return 0;
    }

    /* Same fields the terminal client already sends. cmd is at the root,
       username and password stay inside data. */
    cJSON_AddStringToObject(json, "cmd", cmd);
    cJSON_AddItemToObject(json, "data", data);
    cJSON_AddStringToObject(data, "username", username);
    cJSON_AddStringToObject(data, "password", password);
    view_set_toast("Waiting for the server...", TOAST_INFO);
    client_send_command(json);
    cJSON_Delete(json);
    return 1;
}

static int send_request(const char *cmd, cJSON *data) {
    if (!client_is_connected()) {
        cJSON_Delete(data);
        view_set_toast("Not connected.", TOAST_ERROR);
        return 0;
    }
    if (!view_begin_command(cmd)) {
        cJSON_Delete(data);
        view_set_toast("Waiting for the server...", TOAST_INFO);
        return 0;
    }

    cJSON *request = cJSON_CreateObject();
    if (!request || !data) {
        cJSON_Delete(request);
        cJSON_Delete(data);
        view_end_command();
        view_set_toast("Could not build the request.", TOAST_ERROR);
        return 0;
    }
    cJSON_AddStringToObject(request, "cmd", cmd);
    cJSON_AddItemToObject(request, "data", data);
    view_set_toast("Waiting for the server...", TOAST_INFO);
    client_send_command(request);
    cJSON_Delete(request);
    return 1;
}

static cJSON *new_data(void) {
    cJSON *data = cJSON_CreateObject();
    if (!data) view_set_toast("Could not build the request.", TOAST_ERROR);
    return data;
}

static void send_id_command(const char *cmd, const char *field, int id) {
    cJSON *data = new_data();
    if (data) cJSON_AddNumberToObject(data, field, id);
    send_request(cmd, data);
}

static void send_string_command(const char *cmd, const char *field,
                                const char *value) {
    cJSON *data = new_data();
    if (data && value) cJSON_AddStringToObject(data, field, value);
    send_request(cmd, data);
}

static void send_action_command(const char *cmd, const char *id_field,
                                int id, int accept) {
    cJSON *data = new_data();
    if (data) {
        cJSON_AddNumberToObject(data, id_field, id);
        cJSON_AddBoolToObject(data, "accept", accept != 0);
    }
    send_request(cmd, data);
}

void ui_send_login(const char *username, const char *password) {
    send_auth(CMD_LOGIN, username, password);
}

void ui_send_register(const char *username, const char *password) {
    send_auth(CMD_REGISTER, username, password);
}

void ui_send_logout(void) {
    if (!client_is_connected()) {
        view_set_toast("Not connected.", TOAST_ERROR);
        return;
    }
    if (!view_begin_command(CMD_LOGOUT)) {
        view_set_toast("Waiting for the server...", TOAST_INFO);
        return;
    }

    cJSON *json = cJSON_CreateObject();
    cJSON *data = cJSON_CreateObject();
    if (!json || !data) {
        cJSON_Delete(json);
        cJSON_Delete(data);
        view_end_command();
        view_set_toast("Could not build the request.", TOAST_ERROR);
        return;
    }

    cJSON_AddStringToObject(json, "cmd", CMD_LOGOUT);
    cJSON_AddItemToObject(json, "data", data);
    view_set_toast("Waiting for the server...", TOAST_INFO);
    client_send_command(json);
    cJSON_Delete(json);
}

void ui_list_lobbies(void) {
    ui_list_lobbies_page(0);
}

void ui_list_lobbies_page(int offset) {
    cJSON *data = new_data();
    if (data) {
        cJSON_AddNumberToObject(data, "offset", offset);
        cJSON_AddNumberToObject(data, "limit", LOBBY_LIST_PAGE_SIZE);
    }
    send_request(CMD_LIST_LOBBIES, data);
}

void ui_create_lobby(const char *lobby_name, const char *team_name) {
    cJSON *data = new_data();
    if (data && lobby_name) cJSON_AddStringToObject(data, "lobby_name", lobby_name);
    if (data && team_name) cJSON_AddStringToObject(data, "team_name", team_name);
    send_request(CMD_CREATE_LOBBY, data);
}

void ui_join_lobby(int lobby_id) {
    send_id_command(CMD_JOIN_LOBBY, "lobby_id", lobby_id);
}

void ui_leave_lobby(void) {
    send_request(CMD_LEAVE_LOBBY, new_data());
}

void ui_list_teams(void) {
    send_request(CMD_LIST_TEAMS, new_data());
}

void ui_list_members(int team_id) {
    send_id_command(CMD_LIST_MEMBERS, "team_id", team_id);
}

void ui_create_team(const char *name) {
    cJSON *data = new_data();
    if (data && name) cJSON_AddStringToObject(data, "team_name", name);
    send_request(CMD_CREATE_TEAM, data);
}

void ui_request_join(int team_id) {
    send_id_command(CMD_REQUEST_JOIN, "team_id", team_id);
}

void ui_approve_join(int request_id, int accept) {
    send_action_command(CMD_APPROVE_JOIN, "request_id", request_id, accept);
}

void ui_invite_player(const char *username) {
    cJSON *data = new_data();
    if (data && username) cJSON_AddStringToObject(data, "username", username);
    send_request(CMD_INVITE_PLAYER, data);
}

void ui_respond_invite(int invite_id, int accept) {
    send_action_command(CMD_RESPOND_INVITE, "invite_id", invite_id, accept);
}

void ui_leave_team(void) {
    send_request(CMD_LEAVE_TEAM, new_data());
}

void ui_disband_team(void) {
    send_request(CMD_DISBAND_TEAM, new_data());
}

void ui_kick_member(const char *username) {
    if (!username || !username[0]) {
        view_set_toast("Select a team member to remove.", TOAST_ERROR);
        return;
    }
    send_string_command(CMD_KICK_MEMBER, "target", username);
}

void ui_toggle_ready(int ready) {
    cJSON *data = new_data();
    if (data) cJSON_AddBoolToObject(data, "ready", ready != 0);
    send_request(CMD_TOGGLE_READY, data);
}

void ui_start_game(void) {
    send_request(CMD_START_GAME, new_data());
}

int ui_get_resources(void) {
    return send_request(CMD_GET_RESOURCES, new_data());
}

void ui_get_question(int site_id, const char *resource) {
    cJSON *data = new_data();
    if (!data) return;
    cJSON_AddStringToObject(data, "scope", "mine");
    cJSON_AddNumberToObject(data, "site_id", site_id);
    cJSON_AddStringToObject(data, "resource", resource ? resource : "");
    send_request(CMD_GET_QUESTION, data);
}

void ui_submit_answer(const char *question_id, int answer) {
    cJSON *data = new_data();
    if (!data) return;
    cJSON_AddStringToObject(data, "scope", "mine");
    cJSON_AddStringToObject(data, "question_id", question_id ? question_id : "");
    cJSON_AddNumberToObject(data, "answer", answer);
    send_request(CMD_SUBMIT_ANSWER, data);
}

void ui_buy_item(const char *item) {
    cJSON *data = new_data();
    if (!data) return;
    cJSON_AddStringToObject(data, "item", item ? item : "");
    send_request(CMD_BUY_ITEM, data);
}

int ui_get_castles(void) {
    return send_request(CMD_GET_CASTLE_INFO, new_data());
}

void ui_castle_item(const CastleView *castle, const char *item, bool equip) {
    cJSON *data = new_data();
    if (!data) return;
    cJSON_AddNumberToObject(data, "castle_id", castle->castle_id);
    cJSON_AddNumberToObject(data, "expected_revision", (double)castle->revision);
    cJSON_AddStringToObject(data, "item", item);
    send_request(equip ? CMD_EQUIP_DEFENSE : CMD_ATTACK_CASTLE, data);
}

static cJSON *castle_question_data(int castle_id) {
    cJSON *data = new_data();
    if (data) {
        cJSON_AddStringToObject(data, "scope", MEMBER4_CASTLE_SCOPE);
        cJSON_AddNumberToObject(data, "castle_id", castle_id);
    }
    return data;
}

void ui_get_castle_question(int castle_id) {
    send_request(CMD_GET_QUESTION, castle_question_data(castle_id));
}

void ui_submit_castle_answer(int castle_id, const char *question_id, int answer) {
    cJSON *data = castle_question_data(castle_id);
    if (!data) return;
    cJSON_AddStringToObject(data, "question_id", question_id);
    cJSON_AddNumberToObject(data, "answer", answer);
    send_request(CMD_SUBMIT_ANSWER, data);
}

static void draw_toast(const ClientView *view) {
    if (!view->toast[0]) return;

    Color bg = UI_PANEL;
    Color fg = UI_TEXT;
    if (view->toast_kind == TOAST_ERROR) {
        bg = UI_BAD;
    } else if (view->toast_kind == TOAST_UNWIRED) {
        bg = UI_WARN;
        fg = UI_INK;
    } else {
        bg = UI_OK;
        fg = UI_INK;
    }

    Rectangle r = { 16, UI_HEIGHT - 44, UI_WIDTH - 32, 32 };
    DrawRectangleRec(r, bg);
    BeginScissorMode((int)r.x + 8, (int)r.y, (int)r.width - 16, (int)r.height);
    DrawText(view->toast, (int)r.x + 12, (int)r.y + 7, 18, fg);
    EndScissorMode();
}

void ui_run(void) {
    InitWindow(UI_WIDTH, UI_HEIGHT, "Castle Wars");
    SetExitKey(KEY_NULL);
    SetTargetFPS(60);

    ScreenId shown = SCREEN_LOGIN;
    int resources_fetched = 0;
    int castles_fetched = 0;
    time_t fetched_match = 0;
    while (!WindowShouldClose()) {
        view_observe_link(client_is_connected());
        if (view_take_team_refresh_request()) {
            ui_list_teams();
        }

        ClientView snap;
        view_copy(&snap);

        if (!snap.lobby_is_running || fetched_match != snap.match_start) {
            resources_fetched = 0;
            castles_fetched = 0;
            fetched_match = snap.match_start;
        }

        if (snap.screen != shown) {
            if (snap.screen == SCREEN_LOGIN) screen_login_on_enter();
            if (snap.screen == SCREEN_LOBBY) {
                screen_lobby_reset();
                if (snap.logged_in) ui_list_lobbies();
            }
            if (snap.screen == SCREEN_GAME) screen_game_reset();
            shown = snap.screen;
        }

        /* Replies carry no command name. Fetch the initial snapshots in order. */
        if (shown == SCREEN_GAME && snap.lobby_is_running && snap.logged_in &&
            snap.link_up && !snap.match_over &&
            snap.pending[0] == '\0') {
            if (!resources_fetched) resources_fetched = ui_get_resources();
            else if (!castles_fetched) castles_fetched = ui_get_castles();
        }

        BeginDrawing();
        ClearBackground(UI_BG);
        switch (snap.screen) {
            case SCREEN_LOBBY: screen_lobby(&snap); break;
            case SCREEN_GAME:  screen_game(&snap); break;
            case SCREEN_LOGIN:
            default:           screen_login(&snap); break;
        }
        draw_toast(&snap);
        EndDrawing();
    }

    CloseWindow();
}
