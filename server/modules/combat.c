// =============================================================================
// File   : server/modules/combat.c
// Author : TV4 (Công - Thủ thành, Lâu đài & Vũ khí)
// Purpose: Implementation stubs for combat handlers
// =============================================================================

#include "combat.h"
#include "../net_helpers.h"
#include "../game_state.h"
#include "../../common/protocol.h"
#include "../../common/logger.h"

void handle_equip_defense(ClientSession *session, cJSON *data) {
    // TV4: Implement here
    (void)session; (void)data;
}

void handle_get_castle_info(ClientSession *session, cJSON *data) {
    // TV4: Implement here
    (void)session; (void)data;
}

void handle_attack_castle(ClientSession *session, cJSON *data) {
    // TV4: Implement here
    // 1. Lock g_game_state.state_mutex
    // 2. Validate attacker has enough resources / attack power
    // 3. Compare attack vs castle def_total
    // 4. If win: change owner_team_id, broadcast EVENT_CASTLE_OCCUPIED
    // 5. Unlock mutex
    (void)session; (void)data;
}

void handle_occupy_castle(ClientSession *session, cJSON *data) {
    // TV4: Implement here
    (void)session; (void)data;
}
