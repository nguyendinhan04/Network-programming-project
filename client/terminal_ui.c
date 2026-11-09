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
    printf("║    TCP Client Terminal — Chien thuat giai do & chiem thanh     ║\n");
    printf("╚════════════════════════════════════════════════════════════════╝\n");
    printf(ANSI_RESET);
    printf(ANSI_YELLOW "Go 'help' de xem danh sach cac lenh ho tro.\n" ANSI_RESET);
}

void tui_print_dashboard(GameState *state) {
    if (!state) return;

    printf(ANSI_BOLD ANSI_BLUE);
    printf("┌────────────────────────────────────────────────────────────────┐\n");
    printf("│                      BANG DIEU KHIEN TRAN DAU                  │\n");
    printf("├────────────────────────────────────────────────────────────────┤\n");
    printf("│ Trang thai: %s                                          │\n",
           state->is_running ? ANSI_GREEN "DANG DIEN RA" ANSI_BLUE : ANSI_YELLOW "DANG O PHONG CHO" ANSI_BLUE);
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
