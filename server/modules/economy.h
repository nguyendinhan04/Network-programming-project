// =============================================================================
// File   : server/modules/economy.h
// Author : TV3 (Vòng đời trận đấu, Bản đồ, Khai thác mỏ & Shop)
// Purpose: Game lifecycle, resource economy, and shop handler declarations
// =============================================================================

#ifndef ECONOMY_H
#define ECONOMY_H

#include "../../common/cJSON.h"
#include "../session.h"

/** Start the game (all teams must be ready). */
void handle_start_game(ClientSession *session, cJSON *data);

/** Retrieve a trivia question for resource mining. */
void handle_get_question(ClientSession *session, cJSON *data);

/** Submit an answer to a trivia question. */
void handle_submit_answer(ClientSession *session, cJSON *data);

/** Buy an item from the shop using team resources. */
void handle_buy_item(ClientSession *session, cJSON *data);

/** Query the current resource totals for the session's team. */
void handle_get_resources(ClientSession *session, cJSON *data);

/**
 * Background ticker thread — runs every TICK_INTERVAL_SEC seconds and credits
 * resources to teams that own mine nodes.
 * @param arg unused (pass NULL)
 */
void *ticker_thread_func(void *arg);

#endif /* ECONOMY_H */
