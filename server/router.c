// =============================================================================
// File   : server/router.c
// Author : TV1 (Hạ tầng mạng)
// Purpose: Command dispatch table and router_dispatch stub
// =============================================================================

#include "router.h"
#include "../common/protocol.h"
#include "../common/logger.h"
#include "net_helpers.h"
#include "modules/auth.h"
#include "modules/team.h"
#include "modules/economy.h"
#include "modules/combat.h"
#include <string.h>

// ---------------------------------------------------------------------------
// Route table
// Format: { cmd, handler, require_auth, require_leader, require_in_game }
// Handlers left NULL are pending implementation by the assigned TV member.
// ---------------------------------------------------------------------------

static CommandRoute s_routes[] = {
    /* ---- TV1: Auth ---- */
    { CMD_REGISTER,        handle_register,      0, 0, 0 },
    { CMD_LOGIN,           handle_login,         0, 0, 0 },

    /* ---- TV2: Team management ---- */
    { CMD_CREATE_TEAM,     handle_create_team,   1, 0, 0 },
    { CMD_INVITE_PLAYER,   handle_invite_player, 1, 1, 0 },
    { CMD_REQUEST_JOIN,    handle_request_join,  1, 0, 0 },
    { CMD_APPROVE_JOIN,    handle_approve_join,  1, 1, 0 },
    { CMD_LEAVE_TEAM,      handle_leave_team,    1, 0, 0 },
    { CMD_KICK_MEMBER,     handle_kick_member,   1, 1, 0 },
    { CMD_LIST_TEAMS,      handle_list_teams,    1, 0, 0 },
    { CMD_LIST_MEMBERS,    handle_list_members,  1, 0, 0 },

    /* ---- TV3: Economy / game lifecycle ---- */
    { CMD_START_GAME,      handle_start_game,    1, 1, 0 },
    { CMD_GET_QUESTION,    handle_get_question,  1, 0, 1 },
    { CMD_SUBMIT_ANSWER,   handle_submit_answer, 1, 0, 1 },
    { CMD_BUY_ITEM,        handle_buy_item,      1, 0, 1 },
    { CMD_GET_RESOURCES,   handle_get_resources, 1, 0, 1 },

    /* ---- TV4: Combat ---- */
    { CMD_ATTACK_CASTLE,   handle_attack_castle,   1, 1, 1 },
    { CMD_EQUIP_DEFENSE,   handle_equip_defense,   1, 1, 1 },
    { CMD_GET_CASTLE_INFO, handle_get_castle_info, 1, 0, 1 },

    /* Sentinel */
    { NULL, NULL, 0, 0, 0 }
};

void router_dispatch(ClientSession *session, cJSON *request) {
    // TODO: implement
    // 1. Extract "cmd" field from request
    // 2. Find matching route in s_routes[]
    // 3. Check require_auth  -> send STATUS_UNAUTHORIZED if not met
    // 4. Check require_leader -> send STATUS_FORBIDDEN   if not met
    // 5. Check require_in_game -> send STATUS_FORBIDDEN  if not met
    // 6. handler == NULL -> send STATUS_ERROR "not implemented"
    // 7. Otherwise call route->handler(session, data_field)
    (void)session; (void)request; (void)s_routes;
}
