// =============================================================================
// File   : client/ui/ui.h
// Purpose: Window loop and the three screens. Sends only LOGIN, REGISTER,
//          and LOGOUT. Other buttons are marked in the screen files.
// =============================================================================

#ifndef UI_H
#define UI_H

#include "view.h"
#include "widgets.h"

void ui_run(void);

void ui_send_login(const char *username, const char *password);
void ui_send_register(const char *username, const char *password);
void ui_send_logout(void);

void screen_login_on_enter(void);
void screen_login(const ClientView *view);

void screen_lobby_reset(void);
void screen_lobby(const ClientView *view);

void screen_game_reset(void);
void screen_game(const ClientView *view);

#endif /* UI_H */
