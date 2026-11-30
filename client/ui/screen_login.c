// =============================================================================
// File   : client/ui/screen_login.c
// Purpose: Sign-in form. LOGIN and REGISTER are sent. Preview is local.
// =============================================================================

#include "ui.h"

static char g_user[31];
static char g_pass[65];
static int  g_focus = 0;   /* 0 username, 1 password */

void screen_login_on_enter(void) {
    g_pass[0] = '\0';
    g_focus = 0;
}

static Rectangle card_rect(void) {
    Rectangle card = { (UI_WIDTH - 440) / 2.0f, 210, 440, 400 };
    return card;
}

void screen_login(const ClientView *view) {
    Rectangle card = card_rect();
    float x = card.x + 24;
    Rectangle user_box = { x, 274, 392, 36 };
    Rectangle pass_box = { x, 346, 392, 36 };
    Rectangle login_btn = { x, 404, 188, 36 };
    Rectangle register_btn = { x + 204, 404, 188, 36 };
    Rectangle preview_btn = { x, 500, 392, 36 };

    bool idle = view->pending[0] == '\0';
    bool online = view->link_up && idle;

    if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) {
        Vector2 mouse = GetMousePosition();
        if (CheckCollisionPointRec(mouse, user_box)) g_focus = 0;
        else if (CheckCollisionPointRec(mouse, pass_box)) g_focus = 1;
    }
    if (IsKeyPressed(KEY_TAB)) g_focus = 1 - g_focus;

    ui_text_centered(UI_WIDTH / 2, 140, 36, UI_TEXT, "Castle Wars");
    ui_text_centered(UI_WIDTH / 2, 180, 18, UI_MUTED, "Sign in to play");
    ui_panel(card);

    ui_text((int)x, 250, 18, UI_TEXT, "Username");
    ui_textbox(user_box, g_user, (int)sizeof(g_user), true, g_focus == 0,
               false, "username");
    ui_text((int)x, 322, 18, UI_TEXT, "Password");
    ui_textbox(pass_box, g_pass, (int)sizeof(g_pass), true, g_focus == 1,
               true, "password");

    bool submit = false;
    if (ui_button(login_btn, "Log in", online, false)) submit = true;
    if (idle && view->link_up && IsKeyPressed(KEY_ENTER)) submit = true;
    if (submit) ui_send_login(g_user, g_pass);

    if (ui_button(register_btn, "Register", online, false)) {
        ui_send_register(g_user, g_pass);
    }

    if (view->link_up) {
        ui_text((int)x, 456, 16, UI_MUTED, "Connected.");
    } else {
        ui_text((int)x, 456, 16, UI_BAD, "Not connected.");
    }

    if (ui_button(preview_btn, "Preview UI", idle, false)) {
        view_set_screen(SCREEN_LOBBY);
    }
    ui_text((int)x, 548, 16, UI_MUTED, "Preview does not send LOGIN.");
}
