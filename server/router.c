// =============================================================================
// File   : server/router.c
// Author : TV1 (Hạ tầng mạng & Xác thực)
// Purpose: Command routing & 3-layer access control (Auth, Role, Game State)
// =============================================================================

#include "router.h"
#include "game_state.h"
#include "../common/protocol.h"
#include "../common/logger.h"
#include "net_helpers.h"
#include "modules/auth.h"
#include "modules/team.h"
#include "modules/economy.h"
#include "modules/combat.h"
#include <string.h>

// ---------------------------------------------------------------------------
// Bảng định tuyến lệnh trung tâm (Route Table)
// Định dạng: { cmd, handler, require_auth, require_leader, require_in_game }
// ---------------------------------------------------------------------------

static CommandRoute s_routes[] = {
    /* ---- TV1: Auth & Session ---- */
    { CMD_REGISTER,        handle_register,        0, 0, 0 },
    { CMD_LOGIN,           handle_login,           0, 0, 0 },
    { CMD_LOGOUT,          handle_logout,          1, 0, 0 },

    /* ---- TV2: Quản lý Đội & Sảnh chờ ---- */
    { CMD_LIST_LOBBIES,    handle_list_lobbies,    1, 0, 0 },
    { CMD_CREATE_LOBBY,    handle_create_lobby,    1, 0, 0 },
    { CMD_JOIN_LOBBY,      handle_join_lobby,      1, 0, 0 },
    { CMD_LEAVE_LOBBY,     handle_leave_lobby,     1, 0, 0 },
    { CMD_CREATE_TEAM,     handle_create_team,     1, 0, 0 },
    { CMD_DISBAND_TEAM,    handle_disband_team,    1, 1, 0 },
    { CMD_INVITE_PLAYER,   handle_invite_player,   1, 1, 0 }, /* Chỉ Leader được mời */
    { CMD_REQUEST_JOIN,    handle_request_join,    1, 0, 0 },
    { CMD_APPROVE_JOIN,    handle_approve_join,    1, 1, 0 }, /* Chỉ Leader được duyệt */
    { CMD_RESPOND_INVITE,  handle_respond_invite,  1, 0, 0 },
    { CMD_LEAVE_TEAM,      handle_leave_team,      1, 0, 0 },
    { CMD_KICK_MEMBER,     handle_kick_member,     1, 1, 0 }, /* Chỉ Leader được kick */
    { CMD_LIST_TEAMS,      handle_list_teams,      1, 0, 0 },
    { CMD_LIST_MEMBERS,    handle_list_members,    1, 0, 0 },
    { CMD_TOGGLE_READY,    handle_toggle_ready,    1, 0, 0 },

    /* ---- TV3: Vòng đời trận đấu & Kinh tế mỏ ---- */
    { CMD_START_GAME,      handle_start_game,      1, 0, 0 }, /* Lobby owner is checked by handler */
    { CMD_GET_QUESTION,    handle_get_question,    1, 0, 1 }, /* Phải trong trận */
    { CMD_SUBMIT_ANSWER,   handle_submit_answer,   1, 0, 1 }, /* Phải trong trận */
    { CMD_BUY_ITEM,        handle_buy_item,        1, 0, 1 }, /* Phải trong trận */
    { CMD_GET_RESOURCES,   handle_get_resources,   1, 0, 1 }, /* Phải trong trận */

    /* ---- TV4: Công - Thủ Lâu Đài ---- */
    { CMD_ATTACK_CASTLE,   handle_attack_castle,   1, 0, 1 }, /* Phải trong trận */
    { CMD_EQUIP_DEFENSE,   handle_equip_defense,   1, 0, 1 }, /* Phải trong trận */
    { CMD_GET_CASTLE_INFO, handle_get_castle_info, 1, 0, 1 }, /* Phải trong trận */

    /* Ký hiệu kết thúc bảng */
    { NULL, NULL, 0, 0, 0 }
};

void router_dispatch(ClientSession *session, cJSON *request) {
    if (!session || !request) return;

    // 1. Kiểm tra và trích xuất trường "cmd"
    cJSON *cmd_item = cJSON_GetObjectItem(request, "cmd");
    if (!cmd_item || !cJSON_IsString(cmd_item)) {
        log_event(LOG_WARNING, session->client_ip, session->username,
                  "Request rejected: missing or invalid 'cmd' field");
        send_error(session, STATUS_BAD_REQUEST, ERR_INVALID_CMD,
                   "A valid 'cmd' field is required", NULL);
        return;
    }

    const char *cmd_str = cmd_item->valuestring;

    // 2. Tra cứu lệnh trong bảng s_routes[]
    const CommandRoute *matched_route = NULL;
    for (int i = 0; s_routes[i].cmd != NULL; i++) {
        if (strcmp(s_routes[i].cmd, cmd_str) == 0) {
            matched_route = &s_routes[i];
            break;
        }
    }

    // Nếu không tìm thấy lệnh trong danh mục hỗ trợ
    if (!matched_route) {
        log_event(LOG_WARNING, session->client_ip, session->username,
                  "Invalid or unsupported command: %s", cmd_str);
        send_error(session, STATUS_BAD_REQUEST, ERR_UNSUPPORTED_CMD,
                   "Invalid or unsupported command", NULL);
        return;
    }

    // 3. BỘ LỌC AN NINH 3 TẦNG (ACCESS CONTROL & PERMISSIONS)

    // Tầng 3.1: Kiểm tra quyền Đăng nhập (Authentication)
    if (matched_route->require_auth) {
        if (session->state == STATE_UNAUTHENTICATED) {
            log_event(LOG_WARNING, session->client_ip, session->username,
                      "Execution rejected: command '%s' requires login", cmd_str);
            send_error(session, STATUS_UNAUTHORIZED, ERR_AUTH_REQUIRED,
                       "You must log in before performing this action", NULL);
            return;
        }

        // Token phải ở cấp cao nhất và phải thuộc chính session của kết nối này.
        cJSON *tok_item = cJSON_GetObjectItem(request, "token");
        ClientSession *token_session = NULL;
        if (tok_item && cJSON_IsString(tok_item)) {
            token_session = session_find_by_token(tok_item->valuestring);
        }
        if (!tok_item || !cJSON_IsString(tok_item) ||
            !token_session || token_session != session ||
            strcmp(tok_item->valuestring, session->token) != 0) {
            log_event(LOG_WARNING, session->client_ip, session->username,
                      "Execution rejected: token is missing, invalid, or belongs to another session");
            send_error(session, STATUS_UNAUTHORIZED, ERR_INVALID_TOKEN,
                       "Invalid authentication token", NULL);
            return;
        }
    }

    // Tầng 3.2: Kiểm tra quyền Đội trưởng (Role-based / Leader check)
    if (matched_route->require_leader) {
        if (session->role != ROLE_LEADER) {
            log_event(LOG_WARNING, session->client_ip, session->username,
                      "Execution rejected: command '%s' requires Leader privileges", cmd_str);
            send_error(session, STATUS_FORBIDDEN, ERR_NOT_TEAM_LEADER,
                       "Only the team Leader can perform this action", NULL);
            return;
        }
    }

    // Tầng 3.3: Kiểm tra Trạng thái trận đấu (State-based / In-game check)
    if (matched_route->require_in_game) {
        pthread_mutex_lock(&g_game_state.state_mutex);
        int is_running = session->state == STATE_IN_GAME;
        pthread_mutex_unlock(&g_game_state.state_mutex);

        if (!is_running) {
            log_event(LOG_WARNING, session->client_ip, session->username,
                      "Execution rejected: command '%s' is only available during a match", cmd_str);
            send_error(session, STATUS_BAD_REQUEST, ERR_MATCH_NOT_RUNNING,
                       "The match has not started or has already ended", NULL);
            return;
        }
    }

    // 4. Kiểm tra tính sẵn sàng của Module (tránh crash khi tính năng đang code dở)
    if (matched_route->handler == NULL) {
        log_event(LOG_INFO, session->client_ip, session->username,
                  "Command '%s' has not been implemented by its module", cmd_str);
        send_error(session, STATUS_ERROR, ERR_NOT_IMPLEMENTED,
                   "This feature is not yet implemented", NULL);
        return;
    }

    // 5. Ghi log hành động và chuyển tiếp sang Handler tương ứng
    log_event(LOG_ACTION, session->client_ip, session->username, "EXECUTE_CMD: %s", cmd_str);

    // Payload chỉ được nhận trong object "data"; không hỗ trợ trường ở root.
    cJSON *data_payload = cJSON_GetObjectItem(request, "data");
    if (!data_payload || !cJSON_IsObject(data_payload)) {
        send_error(session, STATUS_BAD_REQUEST, ERR_INVALID_DATA,
                   "The 'data' field must be an object", NULL);
        return;
    }
    matched_route->handler(session, data_payload);
}
