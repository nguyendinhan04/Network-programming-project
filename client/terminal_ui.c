// =============================================================================
// File   : client/terminal_ui.c
// Author : TV1 (Hạ tầng mạng)
// Purpose: Implementation stubs for terminal UI helpers
// =============================================================================

#include "terminal_ui.h"
#include <stdio.h>
#include <time.h>

void tui_print_header(void) {
    // TODO: implement
    printf(ANSI_BOLD ANSI_CYAN);
    printf("╔══════════════════════════════════╗\n");
    printf("║   CASTLE WARS — IT4062 / HUST    ║\n");
    printf("╚══════════════════════════════════╝\n");
    printf(ANSI_RESET);
}

void tui_print_dashboard(GameState *state) {
    // TODO: implement full dashboard
    (void)state;
}

void tui_print_log(const char *msg) {
    // TODO: implement with timestamp
    (void)msg;
}

void tui_clear_screen(void) {
    // TODO: implement
    printf("\033[2J\033[H");
}

void tui_set_color(const char *ansi_code) {
    // TODO: implement
    printf("%s", ansi_code);
}

void tui_reset_color(void) {
    // TODO: implement
    printf(ANSI_RESET);
}
