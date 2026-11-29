// =============================================================================
// File   : server/modules/combat.h
// Author : TV4 (Công - Thủ thành, Lâu đài & Vũ khí)
// Purpose: Castle attack/defense command handler declarations
// =============================================================================

#ifndef COMBAT_H
#define COMBAT_H

#include "../../common/cJSON.h"
#include "../game_state.h"
#include "../session.h"

/** Equip a defense item on the team's castle. */
void handle_equip_defense(ClientSession *session, cJSON *data);

/** Query information about a specific castle. */
void handle_get_castle_info(ClientSession *session, cJSON *data);

/** Attack an enemy castle. */
void handle_attack_castle(ClientSession *session, cJSON *data);

/** Finalise castle occupation after a successful attack. */
void handle_occupy_castle(ClientSession *session, cJSON *data);

/**
 * TV3 calls this inside START_GAME while holding state_mutex,
 * after castles have been reset to neutral. Assigns the opening question.
 */
void combat_prepare_castles(Castle castles[CASTLE_COUNT]);

/** Castle branch of GET_QUESTION (scope = "castle"). */
void handle_castle_question(ClientSession *session, cJSON *data);

/** Castle branch of SUBMIT_ANSWER (scope = "castle"). */
void handle_castle_answer(ClientSession *session, cJSON *data);

#endif /* COMBAT_H */
