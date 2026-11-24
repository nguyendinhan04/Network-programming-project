// =============================================================================
// File   : client/ui/screen_lobby.c
// Purpose: Lobby shell. Team buttons do not send. Handlers in
//          server/modules/team.c are empty and would not answer.
//          LOGOUT is sent when the session is real.
// =============================================================================

#include "ui.h"

static char g_team_name[32];

void screen_lobby_reset(void) {
    g_team_name[0] = '\0';
}

void screen_lobby(const ClientView *view) {
    DrawRectangle(0, 0, UI_WIDTH, 64, UI_PANEL);
    ui_text(24, 20, 28, UI_TEXT, "Lobby");

    if (view->logged_in && view->username[0]) {
        ui_text(160, 26, 20, UI_MUTED, view->username);
    } else {
        ui_text(160, 26, 20, UI_WARN, "Preview");
    }

    Rectangle back = { UI_WIDTH - 148, 14, 124, 36 };
    if (view->logged_in && view->link_up) {
        if (ui_button(back, "Log out", view->pending[0] == '\0', false)) {
            ui_send_logout();
        }
    } else if (ui_button(back, "Back", true, false)) {
        view_leave_local();
    }

    Rectangle left = { 24, 80, 480, 560 };
    Rectangle right = { 520, 80, 736, 560 };
    ui_panel(left);
    ui_panel(right);

    ui_text(40, 96, 22, UI_TEXT, "Teams");
    ui_text(40, 136, 18, UI_MUTED, "No team list yet.");
    ui_text(40, 168, 16, UI_WARN, "NOT WIRED: LIST_TEAMS");
    if (ui_button((Rectangle){ 40, 204, 160, 36 }, "Refresh", true, false)) {
        /* TODO(ui-wire): send LIST_TEAMS. team.c does not reply yet. */
        view_set_toast("NOT WIRED: LIST_TEAMS", TOAST_UNWIRED);
    }

    ui_text(40, 268, 18, UI_TEXT, "Members");
    ui_text(40, 300, 16, UI_MUTED, "No members yet.");
    ui_text(40, 328, 16, UI_WARN, "NOT WIRED: LIST_MEMBERS");
    ui_text(40, 364, 16, UI_MUTED, "Not on this screen yet:");
    ui_text(40, 388, 16, UI_MUTED, "INVITE_PLAYER, REQUEST_JOIN, APPROVE_JOIN,");
    ui_text(40, 412, 16, UI_MUTED, "RESPOND_INVITE, LEAVE_TEAM, KICK_MEMBER,");
    ui_text(40, 436, 16, UI_MUTED, "DISBAND_TEAM. Those handlers are stubs.");

    ui_text(536, 96, 22, UI_TEXT, "Your team");
    ui_text(536, 136, 16, UI_MUTED, "Team name");
    ui_textbox((Rectangle){ 536, 160, 420, 36 },
               g_team_name, (int)sizeof(g_team_name),
               true, false, "team name");

    if (ui_button((Rectangle){ 536, 212, 180, 36 }, "Create team", true, false)) {
        /* TODO(ui-wire): send CREATE_TEAM with data.team_name. */
        view_set_toast("NOT WIRED: CREATE_TEAM", TOAST_UNWIRED);
    }
    if (ui_button((Rectangle){ 536, 268, 140, 36 }, "Ready", true, false)) {
        /* TODO(ui-wire): send TOGGLE_READY. */
        view_set_toast("NOT WIRED: TOGGLE_READY", TOAST_UNWIRED);
    }
    if (ui_button((Rectangle){ 688, 268, 180, 36 }, "Start match", true, false)) {
        /* TODO(ui-wire): send START_GAME. Needs a ready team from TV2 first. */
        view_set_toast("NOT WIRED: START_GAME", TOAST_UNWIRED);
    }

    ui_text(536, 324, 16, UI_WARN,
            "NOT WIRED: CREATE_TEAM, TOGGLE_READY, START_GAME");
    ui_text(536, 352, 16, UI_MUTED, "Clicks here are not sent.");
    ui_text(536, 376, 16, UI_MUTED, "Start match is the leader command.");

    if (ui_button((Rectangle){ 536, 440, 220, 40 }, "Preview match", true, false)) {
        view_set_screen(SCREEN_GAME);
    }
    ui_text(536, 492, 16, UI_MUTED, "Preview match does not send START_GAME.");
}
