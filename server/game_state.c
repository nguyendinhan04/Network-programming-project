#include "game_state.h"
#include <stdlib.h>

Lobby *game_state_find_lobby(int lobby_id) {
    if (lobby_id < 0) return NULL;
    for (int i = 0; i < g_game_state.lobby_count; ++i) {
        if (g_game_state.lobbies[i].lobby_id == lobby_id) {
            return &g_game_state.lobbies[i];
        }
    }
    return NULL;
}

Team *game_state_find_team(int team_id) {
    if (team_id < 0) return NULL;
    for (int i = 0; i < g_game_state.team_count; ++i) {
        if (g_game_state.teams[i].team_id == team_id) {
            return &g_game_state.teams[i];
        }
    }
    return NULL;
}

int game_state_team_count_for_lobby(int lobby_id) {
    int count = 0;
    for (int i = 0; i < g_game_state.team_count; ++i) {
        if (g_game_state.teams[i].lobby_id == lobby_id) {
            ++count;
        }
    }
    return count;
}

void game_state_release_dynamic_state(void) {
    free(g_game_state.lobbies);
    free(g_game_state.teams);
    g_game_state.lobbies = NULL;
    g_game_state.teams = NULL;
    g_game_state.lobby_count = 0;
    g_game_state.lobby_capacity = 0;
    g_game_state.team_count = 0;
    g_game_state.team_capacity = 0;
}
