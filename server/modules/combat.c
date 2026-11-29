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
    // 2. Vu khi nam trong Team.stock[]; ATK phai >= DEF cua lop ngoai cung
    // 3. Pha dung mot lop moi lan. ATK thap hon thi tu choi, giu lai vu khi
    // 4. Het lop thi mo cau hoi chiem thanh. Khong doi chu o lenh nay
    // 5. Unlock mutex
    (void)session; (void)data;
}

void handle_occupy_castle(ClientSession *session, cJSON *data) {
    // TV4: Implement here.
    // While holding state_mutex, after a successful capture call
    // economy_on_castle_owner(lobby_id, castle_id, new_team_id) so gold starts
    // from this moment. Pass -1 to clear gold when the castle is released.
    (void)session; (void)data;
}

void combat_prepare_castles(Castle castles[CASTLE_COUNT]) {
    if (!castles) return;
    /* Placeholder ids. TV4 replaces this with a draw from the castle bank. */
    for (int i = 0; i < CASTLE_COUNT; i++) {
        castles[i].active_question_id = i + 1;
    }
}

void handle_castle_question(ClientSession *session, cJSON *data) {
    (void)data;
    send_response(session, STATUS_ERROR,
                  "Castle questions are still in development", NULL);
}

void handle_castle_answer(ClientSession *session, cJSON *data) {
    (void)data;
    send_response(session, STATUS_ERROR,
                  "Castle capture is still in development", NULL);
}
