// =============================================================================
// File   : client/terminal_ui.c
// Author : TV1 (Hạ tầng mạng)
// Purpose: ANSI terminal UI helpers for game client
// =============================================================================

#include "terminal_ui.h"
#include <stdio.h>
#include <time.h>
#include <string.h>

void tui_print_header(void) {
    printf(ANSI_BOLD ANSI_CYAN);
    printf("╔════════════════════════════════════════════════════════════════╗\n");
    printf("║          CASTLE WARS & RESOURCE MINING — IT4062 / HUST         ║\n");
    printf("║    TCP Client Terminal — Resource mining and castle warfare    ║\n");
    printf("╚════════════════════════════════════════════════════════════════╝\n");
    printf(ANSI_RESET);
    printf(ANSI_YELLOW "Type 'help' to see the list of supported commands.\n" ANSI_RESET);
}

void tui_print_dashboard(int is_running) {
    printf(ANSI_BOLD ANSI_BLUE);
    printf("┌────────────────────────────────────────────────────────────────┐\n");
    printf("│                         MATCH DASHBOARD                        │\n");
    printf("├────────────────────────────────────────────────────────────────┤\n");
    printf("│ Status: %s                                            │\n",
           is_running ? ANSI_GREEN "IN PROGRESS" ANSI_BLUE : ANSI_YELLOW "IN LOBBY" ANSI_BLUE);
    printf("└────────────────────────────────────────────────────────────────┘\n");
    printf(ANSI_RESET);
}

void tui_print_log(const char *msg) {
    if (!msg) return;

    time_t now = time(NULL);
    struct tm tm_info;
#if defined(_WIN32)
    localtime_s(&tm_info, &now);
#else
    localtime_r(&now, &tm_info);
#endif

    char time_str[16];
    strftime(time_str, sizeof(time_str), "%H:%M:%S", &tm_info);

    printf("\n%s[%s]%s %s\n", ANSI_CYAN, time_str, ANSI_RESET, msg);
    printf(ANSI_GREEN "[CLI] > " ANSI_RESET);
    fflush(stdout);
}

void tui_clear_screen(void) {
    printf("\033[2J\033[H");
    fflush(stdout);
}

void tui_set_color(const char *ansi_code) {
    if (ansi_code) {
        printf("%s", ansi_code);
    }
}

void tui_reset_color(void) {
    printf(ANSI_RESET);
    fflush(stdout);
}
