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

/**
 * Mine question when data.scope is "mine".
 * Forwards scope "castle" to TV4 (handle_castle_question).
 */
void handle_get_question(ClientSession *session, cJSON *data);

/**
 * Grade a mine answer when data.scope is "mine".
 * Forwards scope "castle" to TV4 (handle_castle_answer).
 */
void handle_submit_answer(ClientSession *session, cJSON *data);

/** Buy an item from the shop using team resources. */
void handle_buy_item(ClientSession *session, cJSON *data);

/**
 * Send the team's shared stock and resources to every member (event TEAM_STOCK).
 * Call WITHOUT holding state_mutex (it locks internally). Use after any change
 * to Team.stock[], e.g. TV4 after equipping a wall or firing a weapon.
 * @param actor/item who changed it and which item; item may be NULL.
 */
void economy_broadcast_team_stock(int team_id, const char *actor, const char *item);

/** Query the current resource totals for the session's team. */
void handle_get_resources(ClientSession *session, cJSON *data);

/**
 * Background ticker. Wakes every TICK_SCAN_SEC and credits a mine or castle
 * only when its own next_* time is due. One late scan pays a single portion
 * and moves that deadline to now + TICK_INTERVAL_SEC.
 * @param arg unused (pass NULL)
 */
void *ticker_thread_func(void *arg);

/**
 * Call while holding state_mutex when a castle changes hands.
 * lobby_id identifies the match-local castle set.
 * castle_id is 1..CASTLE_COUNT. new_owner < 0 releases it and clears gold.
 * A different owner schedules the first gold at now + TICK_INTERVAL_SEC.
 * The same owner keeps the existing schedule.
 */
void economy_on_castle_owner(int lobby_id, int castle_id, int new_owner);

#endif /* ECONOMY_H */
