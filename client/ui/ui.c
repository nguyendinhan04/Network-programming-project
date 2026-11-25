// =============================================================================
// File   : client/ui/ui.c
// Purpose: Open the window, copy the snapshot, draw one screen, draw the toast.
// =============================================================================

#include "ui.h"
#include "../net_client.h"
#include "../../common/cJSON.h"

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
    client_send_command(json);
    cJSON_Delete(json);
    view_set_toast("Waiting for the server...", TOAST_INFO);
    return 1;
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
    client_send_command(json);
    cJSON_Delete(json);
    view_set_toast("Waiting for the server...", TOAST_INFO);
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
    if (!IsWindowReady()) {
        fprintf(stderr, "Error: Could not initialize Raylib window. Make sure a graphical display (DISPLAY) is available.\n");
        return;
    }
    SetExitKey(KEY_NULL);
    SetTargetFPS(60);

    ScreenId shown = SCREEN_LOGIN;
    while (!WindowShouldClose()) {
        view_observe_link(client_is_connected());

        ClientView snap;
        view_copy(&snap);

        if (snap.screen != shown) {
            if (snap.screen == SCREEN_LOGIN) screen_login_on_enter();
            if (snap.screen == SCREEN_LOBBY) screen_lobby_reset();
            if (snap.screen == SCREEN_GAME) screen_game_reset();
            shown = snap.screen;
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
