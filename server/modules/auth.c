// =============================================================================
// File   : server/modules/auth.c
// Author : TV1 (Hạ tầng mạng & Xác thực)
// Purpose: Authentication handlers — REGISTER, LOGIN, LOGOUT & Anti-duplicate login
// =============================================================================

#include "auth.h"
#include "../net_helpers.h"
#include "team.h"
#include "../db_manager.h"
#include "../../common/protocol.h"
#include "../../common/logger.h"
#include <string.h>

void handle_register(ClientSession *session, cJSON *data) {
    if (!session) return;

    if (!data) {
        send_error(session, STATUS_BAD_REQUEST, ERR_INVALID_REQUEST,
                   "Invalid request data", NULL);
        return;
    }

    cJSON *u_item = cJSON_GetObjectItem(data, "username");
    cJSON *p_item = cJSON_GetObjectItem(data, "password");

    if (!u_item || !cJSON_IsString(u_item) || !p_item || !cJSON_IsString(p_item)) {
        send_error(session, STATUS_BAD_REQUEST, ERR_MISSING_CREDENTIALS,
                   "A valid username and password are required", NULL);
        return;
    }

    const char *username = u_item->valuestring;
    const char *password = p_item->valuestring;

    if (strlen(username) < 3 || strlen(username) > 30 || strlen(password) < 1) {
        send_error(session, STATUS_BAD_REQUEST, ERR_INVALID_CREDENTIALS_FORMAT,
                   "Username must be 3 to 30 characters long and password must be nonempty", NULL);
        return;
    }

    int rc = db_register_user(username, password);
    if (rc == 0) {
        log_event(LOG_INFO, session->client_ip, username, "New account registered successfully");
        send_response(session, STATUS_OK, "Account registered successfully", NULL);
    } else if (rc == 1) {
        log_event(LOG_WARNING, session->client_ip, username, "Registration failed: username already exists");
        send_error(session, STATUS_CONFLICT, ERR_USERNAME_EXISTS,
                   "Username already exists", NULL);
    } else {
        log_event(LOG_ERROR, session->client_ip, username, "Database system error during registration");
        send_error(session, STATUS_ERROR, ERR_DATABASE_ERROR,
                   "Database error", NULL);
    }
}

void handle_login(ClientSession *session, cJSON *data) {
    if (!session) return;

    if (!data) {
        send_error(session, STATUS_BAD_REQUEST, ERR_INVALID_REQUEST,
                   "Invalid request data", NULL);
        return;
    }

    cJSON *u_item = cJSON_GetObjectItem(data, "username");
    cJSON *p_item = cJSON_GetObjectItem(data, "password");

    if (!u_item || !cJSON_IsString(u_item) || !p_item || !cJSON_IsString(p_item)) {
        send_error(session, STATUS_BAD_REQUEST, ERR_MISSING_CREDENTIALS,
                   "Username and password are required", NULL);
        return;
    }

    const char *username = u_item->valuestring;
    const char *password = p_item->valuestring;

    // Kiểm tra nếu session hiện tại đã login rồi
    if (session->state != STATE_UNAUTHENTICATED) {
        send_error(session, STATUS_BAD_REQUEST, ERR_SESSION_ALREADY_LOGGED_IN,
                   "This session is already logged in", NULL);
        return;
    }

    // Xác thực tài khoản với Database trước khi kiểm tra session trùng lặp
    int ok = db_verify_user(username, password);
    if (ok == 0) {
        log_event(LOG_WARNING, session->client_ip, username, "Login failed: invalid username or password");
        send_error(session, STATUS_UNAUTHORIZED, ERR_INVALID_CREDENTIALS,
                   "Invalid username or password", NULL);
        return;
    }
    if (ok != 1) {
        log_event(LOG_ERROR, session->client_ip, username, "Database error during authentication");
        send_error(session, STATUS_ERROR, ERR_DATABASE_ERROR,
                   "Database error", NULL);
        return;
    }

    // NGĂN CHẶN ĐĂNG NHẬP TRÙNG LẶP (Single Sign-On Check)
    ClientSession *existing = session_find_by_username(username);
    if (existing != NULL) {
        log_event(LOG_WARNING, session->client_ip, username,
                  "Login rejected: account is already online in another session (fd=%d)", existing->socket_fd);
        send_error(session, STATUS_CONFLICT, ERR_ALREADY_LOGGED_IN,
                   "This account is already logged in on another device or window", NULL);
        return;
    }

    // Cấp phát token UUID v4 cho phiên làm việc
    session_generate_token(session->token);
    strncpy(session->username, username, sizeof(session->username) - 1);
    session->username[sizeof(session->username) - 1] = '\0';
    session->state = STATE_LOBBY;
    session->role = ROLE_MEMBER;
    session->lobby_id = -1;
    session->team_id = -1;

    log_event(LOG_INFO, session->client_ip, session->username,
              "Login successful, issued token: %s", session->token);

    cJSON *res_data = cJSON_CreateObject();
    cJSON_AddStringToObject(res_data, "token", session->token);
    cJSON_AddStringToObject(res_data, "username", session->username);
    cJSON_AddStringToObject(res_data, "role", "MEMBER");

    send_response(session, STATUS_OK, "Logged in successfully", res_data);
}

void handle_logout(ClientSession *session, cJSON *data) {
    (void)data;
    if (!session) return;

    if (session->state == STATE_UNAUTHENTICATED || session->token[0] == '\0' ||
        session_find_by_token(session->token) != session) {
        send_error(session, STATUS_UNAUTHORIZED, ERR_INVALID_SESSION,
                   "Invalid login session", NULL);
        return;
    }

    log_event(LOG_INFO, session->client_ip, session->username, "User logged out");

    team_handle_disconnect(session);
    session->token[0] = '\0';
    session->username[0] = '\0';
    session->state = STATE_UNAUTHENTICATED;
    session->role = ROLE_MEMBER;
    session->lobby_id = -1;
    session->team_id = -1;

    send_response(session, STATUS_OK, "Logged out successfully", NULL);
}
