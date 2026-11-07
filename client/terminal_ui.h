// =============================================================================
// File   : client/terminal_ui.h
// Author : TV1 (Hạ tầng mạng)
// Purpose: ANSI terminal UI helpers for the game client
// =============================================================================

#ifndef TERMINAL_UI_H
#define TERMINAL_UI_H

#include "../server/game_state.h"   /* GameState */

// ---------------------------------------------------------------------------
// ANSI color codes
// ---------------------------------------------------------------------------
#define ANSI_RED     "\033[0;31m"
#define ANSI_GREEN   "\033[0;32m"
#define ANSI_YELLOW  "\033[0;33m"
#define ANSI_BLUE    "\033[0;34m"
#define ANSI_MAGENTA "\033[0;35m"
#define ANSI_CYAN    "\033[0;36m"
#define ANSI_WHITE   "\033[0;37m"
#define ANSI_BOLD    "\033[1m"
#define ANSI_RESET   "\033[0m"

// ---------------------------------------------------------------------------
// API
// ---------------------------------------------------------------------------

/** Print the game title / welcome banner. */
void tui_print_header(void);

/** Render a compact game-state dashboard (teams, resources, castles). */
void tui_print_dashboard(GameState *state);

/** Append a timestamped log line to the event feed. */
void tui_print_log(const char *msg);

/** Clear the terminal screen (platform-safe). */
void tui_clear_screen(void);

/** Set the current terminal foreground colour using an ANSI escape code. */
void tui_set_color(const char *ansi_code);

/** Reset terminal colours to default. */
void tui_reset_color(void);

#endif /* TERMINAL_UI_H */
