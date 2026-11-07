// =============================================================================
// File   : server/modules/auth.c
// Author : TV1 (Hạ tầng mạng & Xác thực)
// Purpose: Implementation stubs for authentication handlers
// =============================================================================

#include "auth.h"
#include "../net_helpers.h"
#include "../db_manager.h"
#include "../../common/protocol.h"
#include "../../common/logger.h"

void handle_register(ClientSession *session, cJSON *data) {
    // TODO: implement
    // 1. Extract "username" and "password" from data
    // 2. Validate fields (non-empty, length, etc.)
    // 3. db_register_user() -> handle conflict
    // 4. send_response(session, STATUS_OK, "Registered", NULL)
    (void)session; (void)data;
}

void handle_login(ClientSession *session, cJSON *data) {
    // TODO: implement
    // 1. Extract "username" and "password"
    // 2. db_verify_user()
    // 3. Generate UUID token, store in session
    // 4. session->state = STATE_LOBBY
    // 5. send_response with token in data
    (void)session; (void)data;
}

void handle_logout(ClientSession *session, cJSON *data) {
    // TODO: implement
    // 1. Clear token from session
    // 2. session->state = STATE_UNAUTHENTICATED
    // 3. send_response OK
    (void)session; (void)data;
}
