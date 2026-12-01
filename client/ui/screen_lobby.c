// =============================================================================
// File   : client/ui/screen_lobby.c
// Purpose: Lobby selection and team management screen.
// =============================================================================

#include "ui.h"
#include <stdio.h>
#include <string.h>

static char g_lobby_name[32];
static char g_team_name[32];
static char g_invite_username[32];
static int g_selected_lobby_id = -1;
static int g_selected_team_id = -1;
static int g_focused_input;

enum {
    INPUT_NONE,
    INPUT_LOBBY_NAME,
    INPUT_TEAM_NAME,
    INPUT_INVITE_USERNAME
};

void screen_lobby_reset(void) {
    g_lobby_name[0] = '\0';
    g_team_name[0] = '\0';
    g_invite_username[0] = '\0';
    g_selected_lobby_id = -1;
    g_selected_team_id = -1;
    g_focused_input = INPUT_NONE;
}

void screen_lobby(const ClientView *view) {
    int idle = view->pending[0] == '\0';
    int online = view->logged_in && view->link_up && idle;
    int invite_enabled = online && view->my_team_id >= 0 &&
                         view->my_team_leader && !view->lobby_is_running;
    Rectangle lobby_name_box = { 536, 210, 400, 34 };
    Rectangle team_name_box = { 536, 372, 400, 34 };
    Rectangle invite_username_box = { 536, 596, 400, 34 };
    int lobby_name_enabled = online;
    int team_name_enabled = online;

    if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) {
        Vector2 mouse = GetMousePosition();
        if (lobby_name_enabled && CheckCollisionPointRec(mouse, lobby_name_box)) {
            g_focused_input = INPUT_LOBBY_NAME;
        } else if (team_name_enabled &&
                   CheckCollisionPointRec(mouse, team_name_box)) {
            g_focused_input = INPUT_TEAM_NAME;
        } else if (invite_enabled &&
                   CheckCollisionPointRec(mouse, invite_username_box)) {
            g_focused_input = INPUT_INVITE_USERNAME;
        } else {
            g_focused_input = INPUT_NONE;
        }
    }

    DrawRectangle(0, 0, UI_WIDTH, 64, UI_PANEL);
    ui_text(24, 20, 28, UI_TEXT, "Castle Wars");
    ui_text(220, 26, 18, UI_MUTED, view->username);

    Rectangle logout = { UI_WIDTH - 148, 14, 124, 36 };
    if (view->logged_in) {
        if (ui_button(logout, "Log out", online, false)) ui_send_logout();
    } else if (ui_button(logout, "Back", true, false)) {
        view_leave_local();
    }

    Rectangle left = { 24, 80, 480, 560 };
    Rectangle right = { 520, 80, 736, 560 };
    ui_panel(left);
    ui_panel(right);

    ui_text(40, 96, 22, UI_TEXT, "Available lobbies");
    if (!view->lobbies_known) {
        ui_text(40, 130, 16, UI_MUTED, "Select Refresh to load lobbies.");
    } else if (view->lobby_count == 0) {
        ui_text(40, 130, 16, UI_MUTED, "No lobbies yet. Create one to begin.");
    }
    for (int i = 0; i < view->lobby_count && i < 4; ++i) {
        const LobbyRow *lobby = &view->lobbies[i];
        Rectangle row = { 40, 126 + (float)i * 32, 448, 28 };
        if (lobby->lobby_id == g_selected_lobby_id) {
            DrawRectangleRec(row, UI_PANEL);
        }
        char text[128];
        snprintf(text, sizeof(text), "#%d %s  %d teams  %s",
                 lobby->lobby_id, lobby->lobby_name, lobby->team_count,
                 lobby->status[0] ? lobby->status : "WAITING");
        ui_text((int)row.x + 6, (int)row.y + 5, 15, UI_TEXT, text);
        if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT) &&
            CheckCollisionPointRec(GetMousePosition(), row)) {
            g_selected_lobby_id = lobby->lobby_id;
        }
    }
    if (ui_button((Rectangle){ 40, 258, 132, 34 }, "Refresh", online, false)) {
        ui_list_lobbies();
    }

    ui_text(40, 310, 22, UI_TEXT, "Teams in your lobby");
    if (view->my_lobby_id < 0) {
        ui_text(40, 344, 16, UI_MUTED, "Join or create a lobby first.");
    } else if (!view->teams_known || view->team_count == 0) {
        ui_text(40, 344, 16, UI_MUTED, "No teams loaded. Select Refresh teams.");
    }
    for (int i = 0; i < view->team_count && i < 5; ++i) {
        const TeamRow *team = &view->teams[i];
        Rectangle row = { 40, 342 + (float)i * 30, 448, 26 };
        if (team->team_id == g_selected_team_id) DrawRectangleRec(row, UI_PANEL);
        char text[128];
        snprintf(text, sizeof(text), "#%d %s  %d/3  %s  %s",
                 team->team_id, team->team_name, team->member_count,
                 team->leader[0] ? team->leader : "?",
                 team->is_ready ? "READY" : "WAITING");
        ui_text((int)row.x + 6, (int)row.y + 4, 14, UI_TEXT, text);
        if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT) &&
            CheckCollisionPointRec(GetMousePosition(), row)) {
            g_selected_team_id = team->team_id;
        }
    }
    if (ui_button((Rectangle){ 40, 514, 150, 34 }, "Refresh teams",
                  online && view->my_lobby_id >= 0, false)) {
        ui_list_teams();
    }
    if (ui_button((Rectangle){ 202, 514, 180, 34 }, "Request to join",
                  online && view->my_lobby_id >= 0 && view->my_team_id < 0 &&
                  g_selected_team_id >= 0, false)) {
        ui_request_join(g_selected_team_id);
    }

    ui_text(536, 96, 22, UI_TEXT, "Lobby");
    char current_lobby[128];
    if (view->my_lobby_id >= 0) {
        snprintf(current_lobby, sizeof(current_lobby), "#%d %s",
                 view->my_lobby_id, view->my_lobby_name);
    } else {
        snprintf(current_lobby, sizeof(current_lobby), "Not in a lobby");
    }
    ui_text(536, 130, 18, UI_TEXT, current_lobby);
    if (view->my_lobby_id >= 0) {
        char owner[96];
        snprintf(owner, sizeof(owner), "Owner: %s%s",
                 view->lobby_owner,
                 view->lobby_is_running ? "  |  MATCH RUNNING" : "");
        ui_text(536, 154, 15, UI_MUTED, owner);
    }

    ui_text(536, 188, 16, UI_MUTED, "New lobby name");
    ui_textbox(lobby_name_box, g_lobby_name, (int)sizeof(g_lobby_name),
               lobby_name_enabled, g_focused_input == INPUT_LOBBY_NAME,
               false, "lobby name");
    if (ui_button((Rectangle){ 948, 210, 140, 34 }, "Create lobby",
                  online && view->my_lobby_id < 0 && g_lobby_name[0] != '\0' &&
                  g_team_name[0] != '\0', false)) {
        ui_create_lobby(g_lobby_name, g_team_name);
    }
    if (ui_button((Rectangle){ 1098, 210, 130, 34 }, "Join selected",
                  online && view->my_lobby_id < 0 &&
                  g_selected_lobby_id >= 0, false)) {
        ui_join_lobby(g_selected_lobby_id);
    }
    if (ui_button((Rectangle){ 536, 252, 160, 34 }, "Leave lobby",
                  online && view->my_lobby_id >= 0, false)) {
        ui_leave_lobby();
    }

    ui_text(536, 316, 22, UI_TEXT, "Your team");
    ui_text(536, 350, 16, UI_MUTED, "Team name");
    ui_textbox(team_name_box, g_team_name, (int)sizeof(g_team_name),
               team_name_enabled, g_focused_input == INPUT_TEAM_NAME,
               false, "team name");
    if (ui_button((Rectangle){ 948, 372, 180, 34 }, "Create team",
                  online && view->my_lobby_id >= 0 && view->my_team_id < 0 &&
                  g_team_name[0] != '\0', false)) {
        ui_create_team(g_team_name);
    }

    char team_status[128];
    if (view->my_team_id >= 0) {
        snprintf(team_status, sizeof(team_status), "Team #%d  %s  %s",
                 view->my_team_id,
                 view->my_team_leader ? "LEADER" : "MEMBER",
                 view->my_team_ready ? "READY" : "NOT READY");
    } else {
        snprintf(team_status, sizeof(team_status), "Not in a team");
    }
    ui_text(536, 426, 17, UI_TEXT, team_status);

    if (ui_button((Rectangle){ 536, 462, 150, 36 },
                  view->my_team_ready ? "Set not ready" : "Ready",
                  online && view->my_team_id >= 0 && !view->lobby_is_running,
                  false)) {
        ui_toggle_ready(!view->my_team_ready);
    }
    if (ui_button((Rectangle){ 700, 462, 150, 36 }, "Leave team",
                  online && view->my_team_id >= 0 && !view->lobby_is_running,
                  false)) {
        ui_leave_team();
    }
    if (ui_button((Rectangle){ 864, 462, 150, 36 }, "Disband team",
                  online && view->my_team_leader && !view->lobby_is_running,
                  false)) {
        ui_disband_team();
    }
    if (ui_button((Rectangle){ 1028, 462, 180, 36 }, "Start match",
                  online && view->my_lobby_id >= 0 && view->my_team_id >= 0 &&
                  strcmp(view->lobby_owner, view->username) == 0 &&
                  !view->lobby_is_running, false)) {
        ui_start_game();
    }

    if (view->incoming_request_id > 0) {
        char request[96];
        snprintf(request, sizeof(request), "%s requested to join your team.",
                 view->incoming_requester);
        ui_text(536, 514, 15, UI_TEXT, request);
        if (ui_button((Rectangle){ 536, 538, 130, 32 }, "Approve",
                      online && view->my_team_leader, false)) {
            ui_approve_join(view->incoming_request_id, 1);
        }
        if (ui_button((Rectangle){ 676, 538, 130, 32 }, "Decline",
                      online && view->my_team_leader, false)) {
            ui_approve_join(view->incoming_request_id, 0);
        }
    }
    if (view->incoming_invite_id > 0) {
        char invite[96];
        snprintf(invite, sizeof(invite), "Team invitation from %s.",
                 view->incoming_inviter);
        ui_text(824, 514, 15, UI_TEXT, invite);
        if (ui_button((Rectangle){ 824, 538, 130, 32 }, "Accept invite",
                      online && view->my_team_id < 0, false)) {
            ui_respond_invite(view->incoming_invite_id, 1);
        }
        if (ui_button((Rectangle){ 964, 538, 130, 32 }, "Decline",
                      online && view->my_team_id < 0, false)) {
            ui_respond_invite(view->incoming_invite_id, 0);
        }
    }
    if (view->my_team_leader) {
        ui_text(536, 576, 15, UI_MUTED, "Invite player in this lobby");
        ui_textbox(invite_username_box, g_invite_username,
                   (int)sizeof(g_invite_username), invite_enabled,
                   g_focused_input == INPUT_INVITE_USERNAME, false,
                   "player username");
        if (ui_button((Rectangle){ 948, 596, 180, 34 }, "Send invite",
                      invite_enabled && g_invite_username[0] != '\0', false)) {
            ui_invite_player(g_invite_username);
            g_invite_username[0] = '\0';
            g_focused_input = INPUT_NONE;
        }
    }

    if (!view->logged_in) {
        if (ui_button((Rectangle){ 536, 590, 180, 36 }, "Preview match",
                       true, false)) {
            view_set_screen(SCREEN_GAME);
        }
    }
}
