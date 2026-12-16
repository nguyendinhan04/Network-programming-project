// =============================================================================
// File   : client/ui/ui.h
// Purpose: Window loop and the three screens. UI actions are sent through
//          the command helpers below.
// =============================================================================

#ifndef UI_H
#define UI_H

#include "view.h"
#include "widgets.h"

#define LOBBY_LIST_PAGE_SIZE 4

void ui_run(void);

void ui_send_login(const char *username, const char *password);
void ui_send_register(const char *username, const char *password);
void ui_send_logout(void);
void ui_list_lobbies(void);
void ui_list_lobbies_page(int offset);
void ui_create_lobby(const char *lobby_name, const char *team_name);
void ui_join_lobby(int lobby_id);
void ui_leave_lobby(void);
void ui_list_teams(void);
void ui_list_members(int team_id);
void ui_create_team(const char *name);
void ui_request_join(int team_id);
void ui_approve_join(int request_id, int accept);
void ui_invite_player(const char *username);
void ui_respond_invite(int invite_id, int accept);
void ui_leave_team(void);
void ui_disband_team(void);
void ui_kick_member(const char *username);
void ui_toggle_ready(int ready);
void ui_start_game(void);
int  ui_get_resources(void);
void ui_get_question(int site_id, const char *resource);
void ui_submit_answer(const char *question_id, int answer);
void ui_buy_item(const char *item);
int  ui_get_castles(void);
void ui_castle_item(const CastleView *castle, const char *item, bool equip);
void ui_get_castle_question(int castle_id);
void ui_submit_castle_answer(int castle_id, const char *question_id, int answer);

void screen_login_on_enter(void);
void screen_login(const ClientView *view);

void screen_lobby_reset(void);
void screen_lobby(const ClientView *view);

void screen_game_reset(void);
void screen_game(const ClientView *view);

#endif /* UI_H */
