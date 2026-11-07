// =============================================================================
// File   : server/modules/economy.c
// Author : TV3 (Vòng đời trận đấu, Bản đồ, Khai thác mỏ & Shop)
// Purpose: Implementation stubs for economy and game-lifecycle handlers
// =============================================================================

#include "economy.h"
#include "../net_helpers.h"
#include "../game_state.h"
#include "../../common/protocol.h"
#include "../../common/logger.h"
#include <unistd.h>

void handle_start_game(ClientSession *session, cJSON *data) {
    // TV3: Implement here
    (void)session; (void)data;
}

void handle_get_question(ClientSession *session, cJSON *data) {
    // TV3: Implement here
    (void)session; (void)data;
}

void handle_submit_answer(ClientSession *session, cJSON *data) {
    // TV3: Implement here
    (void)session; (void)data;
}

void handle_buy_item(ClientSession *session, cJSON *data) {
    // TV3: Implement here
    (void)session; (void)data;
}

void handle_get_resources(ClientSession *session, cJSON *data) {
    // TV3: Implement here
    (void)session; (void)data;
}

void *ticker_thread_func(void *arg) {
    // TV3: Implement here
    // Loop every TICK_INTERVAL_SEC:
    //   pthread_mutex_lock(&g_game_state.state_mutex)
    //   For each mine node with an owner team:
    //     credit resources to that team
    //   pthread_mutex_unlock(...)
    //   broadcast_all(EVENT_RESOURCE_TICK, payload)
    (void)arg;
    while (1) {
        sleep(TICK_INTERVAL_SEC);
        // TODO: implement resource tick
    }
    return NULL;
}
