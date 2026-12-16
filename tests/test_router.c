// =============================================================================
// File   : tests/test_router.c
// Purpose: Unit test for Router & 3-layer Access Control (Tiêu chí 5 - 2 điểm)
// =============================================================================

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <assert.h>
#include <sys/socket.h>
#include <unistd.h>
#include "router.h"
#include "game_state.h"
#include "db_manager.h"
#include "../common/protocol.h"
#include "../common/logger.h"
#include "../common/cJSON.h"

#define TEST_ROUTER_DB "test_router.db"

// Khởi tạo global game state cho test
GameState g_game_state;

static int read_response_status_and_error(int test_fd, char *out_error, size_t out_error_sz) {
    char buf[1024];
    memset(buf, 0, sizeof(buf));
    if (out_error && out_error_sz > 0) out_error[0] = '\0';
    int n = recv(test_fd, buf, sizeof(buf) - 1, 0);
    if (n <= 0) return -1;

    cJSON *json = cJSON_Parse(buf);
    if (!json) return -1;

    cJSON *st = cJSON_GetObjectItem(json, "status");
    cJSON *err = cJSON_GetObjectItem(json, "error");
    if (out_error && out_error_sz > 0 && err && cJSON_IsString(err)) {
        snprintf(out_error, out_error_sz, "%s", err->valuestring);
    }
    int status = st ? st->valueint : -1;
    cJSON_Delete(json);
    return status;
}

static int read_response_status(int test_fd) {
    return read_response_status_and_error(test_fd, NULL, 0);
}

static int read_response_status_and_token(int test_fd, int *has_token) {
    char buf[1024];
    memset(buf, 0, sizeof(buf));
    int n = recv(test_fd, buf, sizeof(buf) - 1, 0);
    if (n <= 0) return -1;

    cJSON *json = cJSON_Parse(buf);
    if (!json) return -1;

    cJSON *status_item = cJSON_GetObjectItem(json, "status");
    cJSON *data = cJSON_GetObjectItem(json, "data");
    cJSON *token = data ? cJSON_GetObjectItem(data, "token") : NULL;
    if (has_token) {
        *has_token = token && cJSON_IsString(token) && token->valuestring[0] != '\0';
    }

    int status = status_item ? status_item->valueint : -1;
    cJSON_Delete(json);
    return status;
}

void test_access_control() {
    int sv[2];
    assert(socketpair(AF_UNIX, SOCK_STREAM, 0, sv) == 0);

    // Khởi tạo Database cho test
    remove(TEST_ROUTER_DB);
    assert(db_init(TEST_ROUTER_DB) == 0);

    session_manager_init();
    ClientSession *managed_session = session_create(sv[0], "127.0.0.1");
    assert(managed_session != NULL);
    ClientSession *session_ptr = managed_session;
    strcpy(session_ptr->client_ip, "127.0.0.1");

    // Khởi tạo trạng thái game: chưa diễn ra
    memset(&g_game_state, 0, sizeof(g_game_state));
    pthread_mutex_init(&g_game_state.state_mutex, NULL);

    char err_code[64];

    printf("[TEST 1] Reject packet missing 'cmd' field ... ");
    cJSON *req1 = cJSON_Parse("{\"data\":\"hello\"}");
    router_dispatch(session_ptr, req1);
    cJSON_Delete(req1);
    assert(read_response_status_and_error(sv[1], err_code, sizeof(err_code)) == STATUS_BAD_REQUEST);
    assert(strcmp(err_code, ERR_INVALID_CMD) == 0);
    printf("PASSED (400 Bad Request)\n");

    printf("[TEST 2] Reject unsupported command ... ");
    cJSON *req2 = cJSON_Parse("{\"cmd\":\"HACK_DATABASE\"}");
    router_dispatch(session_ptr, req2);
    cJSON_Delete(req2);
    assert(read_response_status_and_error(sv[1], err_code, sizeof(err_code)) == STATUS_BAD_REQUEST);
    assert(strcmp(err_code, ERR_UNSUPPORTED_CMD) == 0);
    printf("PASSED (400 Bad Request)\n");

    printf("[TEST 3] Layer 1: Block unauthenticated request (require_auth) ... ");
    session_ptr->state = STATE_UNAUTHENTICATED;
    cJSON *req3 = cJSON_Parse("{\"cmd\":\"CREATE_TEAM\",\"team_name\":\"Dragon\"}");
    router_dispatch(session_ptr, req3);
    cJSON_Delete(req3);
    assert(read_response_status_and_error(sv[1], err_code, sizeof(err_code)) == STATUS_UNAUTHORIZED);
    assert(strcmp(err_code, ERR_AUTH_REQUIRED) == 0);
    printf("PASSED (401 Unauthorized)\n");

    printf("[TEST 4] Layer 2: Block non-Leader request (require_leader) ... ");
    session_ptr->state = STATE_LOBBY;
    session_ptr->role = ROLE_MEMBER; // Chỉ là member
    strcpy(session_ptr->username, "bob");
    strcpy(session_ptr->token, "fake-token-123");

    cJSON *req4 = cJSON_Parse("{\"cmd\":\"KICK_MEMBER\",\"token\":\"fake-token-123\",\"data\":{\"target\":\"alice\"}}");
    router_dispatch(session_ptr, req4);
    cJSON_Delete(req4);
    assert(read_response_status_and_error(sv[1], err_code, sizeof(err_code)) == STATUS_FORBIDDEN);
    assert(strcmp(err_code, ERR_NOT_TEAM_LEADER) == 0);
    printf("PASSED (403 Forbidden - Valid token without Leader privileges)\n");

    printf("[TEST 5] Block authenticated session request missing token ... ");
    cJSON *req5 = cJSON_Parse("{\"cmd\":\"LIST_TEAMS\",\"data\":{}}");
    router_dispatch(session_ptr, req5);
    cJSON_Delete(req5);
    assert(read_response_status_and_error(sv[1], err_code, sizeof(err_code)) == STATUS_UNAUTHORIZED);
    assert(strcmp(err_code, ERR_INVALID_TOKEN) == 0);
    printf("PASSED (401 Unauthorized)\n");

    printf("[TEST 6] Block command with invalid token ... ");
    cJSON *req6 = cJSON_Parse("{\"cmd\":\"LIST_TEAMS\",\"token\":\"invalid-token\",\"data\":{}}");
    router_dispatch(session_ptr, req6);
    cJSON_Delete(req6);
    assert(read_response_status_and_error(sv[1], err_code, sizeof(err_code)) == STATUS_UNAUTHORIZED);
    assert(strcmp(err_code, ERR_INVALID_TOKEN) == 0);
    printf("PASSED (401 Unauthorized)\n");

    printf("[TEST 7] Reject token belonging to another session ... ");
    int other_sv[2];
    assert(socketpair(AF_UNIX, SOCK_STREAM, 0, other_sv) == 0);
    ClientSession *other_session = session_create(other_sv[0], "127.0.0.1");
    assert(other_session != NULL);
    other_session->state = STATE_LOBBY;
    strcpy(other_session->username, "charlie");
    strcpy(other_session->token, "other-session-token");
    cJSON *req7 = cJSON_Parse("{\"cmd\":\"LIST_TEAMS\",\"token\":\"fake-token-123\",\"data\":{}}");
    router_dispatch(other_session, req7);
    cJSON_Delete(req7);
    assert(read_response_status_and_error(other_sv[1], err_code, sizeof(err_code)) == STATUS_UNAUTHORIZED);
    assert(strcmp(err_code, ERR_INVALID_TOKEN) == 0);
    session_destroy(other_sv[0]);
    close(other_sv[0]);
    close(other_sv[1]);
    printf("PASSED (401 Unauthorized)\n");

    printf("[TEST 8] Layer 3: Block command before match starts ... ");
    session_ptr->role = ROLE_LEADER;
    strcpy(session_ptr->token, "valid-test-token");
    session_ptr->state = STATE_LOBBY;
    cJSON *req8 = cJSON_Parse("{\"cmd\":\"ATTACK_CASTLE\",\"token\":\"valid-test-token\",\"data\":{\"castle_id\":1}}");
    router_dispatch(session_ptr, req8);
    cJSON_Delete(req8);
    assert(read_response_status_and_error(sv[1], err_code, sizeof(err_code)) == STATUS_BAD_REQUEST);
    assert(strcmp(err_code, ERR_MATCH_NOT_RUNNING) == 0);
    printf("PASSED (400 Bad Request - Match not in progress)\n");

    printf("[TEST 9] REGISTER uses data payload and requires no token ... ");
    session_ptr->state = STATE_UNAUTHENTICATED;
    session_ptr->username[0] = '\0';
    session_ptr->token[0] = '\0';
    cJSON *req9 = cJSON_Parse("{\"cmd\":\"REGISTER\",\"data\":{\"username\":\"testuser\",\"password\":\"123456\"}}");
    router_dispatch(session_ptr, req9);
    cJSON_Delete(req9);
    int status9 = read_response_status(sv[1]);
    assert(status9 == STATUS_OK || status9 == STATUS_CONFLICT);
    printf("PASSED\n");

    printf("[TEST 10] LOGIN returns token inside data ... ");
    cJSON *req10 = cJSON_Parse("{\"cmd\":\"LOGIN\",\"data\":{\"username\":\"testuser\",\"password\":\"123456\"}}");
    router_dispatch(session_ptr, req10);
    cJSON_Delete(req10);
    int has_token = 0;
    assert(read_response_status_and_token(sv[1], &has_token) == STATUS_OK);
    assert(has_token);
    printf("PASSED\n");

    printf("[TEST 11] DISBAND_TEAM is restricted to Leader ... ");
    char disband_request[128];
    snprintf(disband_request, sizeof(disband_request),
             "{\"cmd\":\"DISBAND_TEAM\",\"token\":\"%s\",\"data\":{}}",
             session_ptr->token);
    cJSON *req11 = cJSON_Parse(disband_request);
    router_dispatch(session_ptr, req11);
    cJSON_Delete(req11);
    assert(read_response_status(sv[1]) == STATUS_FORBIDDEN);
    printf("PASSED (403 Forbidden)\n");

    printf("[TEST 12] RESPOND_INVITE is routed to handler ... ");
    char respond_request[128];
    snprintf(respond_request, sizeof(respond_request),
             "{\"cmd\":\"RESPOND_INVITE\",\"token\":\"%s\",\"data\":{}}",
             session_ptr->token);
    cJSON *req12 = cJSON_Parse(respond_request);
    router_dispatch(session_ptr, req12);
    cJSON_Delete(req12);
    assert(read_response_status(sv[1]) == STATUS_BAD_REQUEST);
    printf("PASSED (Handler returned missing-data error)\n");

    printf("[TEST 13] TOGGLE_READY is routed to handler ... ");
    char ready_request[128];
    snprintf(ready_request, sizeof(ready_request),
             "{\"cmd\":\"TOGGLE_READY\",\"token\":\"%s\",\"data\":{}}",
             session_ptr->token);
    cJSON *req13 = cJSON_Parse(ready_request);
    router_dispatch(session_ptr, req13);
    cJSON_Delete(req13);
    assert(read_response_status(sv[1]) == STATUS_BAD_REQUEST);
    printf("PASSED (Handler returned missing-data error)\n");

    printf("[TEST 14] LOGOUT invalidates session token ... ");
    char logout_request[128];
    snprintf(logout_request, sizeof(logout_request),
             "{\"cmd\":\"LOGOUT\",\"token\":\"%s\",\"data\":{}}",
             session_ptr->token);
    cJSON *req14 = cJSON_Parse(logout_request);
    router_dispatch(session_ptr, req14);
    cJSON_Delete(req14);
    assert(read_response_status(sv[1]) == STATUS_OK);
    assert(session_ptr->token[0] == '\0');
    assert(session_ptr->state == STATE_UNAUTHENTICATED);
    printf("PASSED\n");

    printf("[TEST 15] Legacy root payload is rejected ... ");
    cJSON *req15 = cJSON_Parse("{\"cmd\":\"REGISTER\",\"data\":{},\"username\":\"legacyuser\",\"password\":\"123456\"}");
    router_dispatch(session_ptr, req15);
    cJSON_Delete(req15);
    assert(read_response_status_and_error(sv[1], err_code, sizeof(err_code)) == STATUS_BAD_REQUEST);
    assert(strcmp(err_code, ERR_MISSING_CREDENTIALS) == 0);
    printf("PASSED (400 Bad Request)\n");

    printf("[TEST 16] Non-object data returns INVALID_DATA error ... ");
    cJSON *req16 = cJSON_Parse("{\"cmd\":\"REGISTER\",\"data\":123}");
    router_dispatch(session_ptr, req16);
    cJSON_Delete(req16);
    assert(read_response_status_and_error(sv[1], err_code, sizeof(err_code)) == STATUS_BAD_REQUEST);
    assert(strcmp(err_code, ERR_INVALID_DATA) == 0);
    printf("PASSED (400 Bad Request)\n");

    printf("[TEST 17] Auth error responses include standardized error codes ... ");
    cJSON *req17 = cJSON_Parse("{\"cmd\":\"LOGIN\",\"data\":{\"username\":\"testuser\",\"password\":\"wrongpass\"}}");
    router_dispatch(session_ptr, req17);
    cJSON_Delete(req17);
    assert(read_response_status_and_error(sv[1], err_code, sizeof(err_code)) == STATUS_UNAUTHORIZED);
    assert(strcmp(err_code, ERR_INVALID_CREDENTIALS) == 0);
    printf("PASSED (401 Unauthorized)\n");

    /* Existing session setup is cleaned up below. */
    session_destroy(sv[0]);

    close(sv[0]);
    close(sv[1]);
    db_close();
    remove(TEST_ROUTER_DB);
}

int main() {
    printf("==========================================\n");
    printf("  RUNNING ROUTER & ACCESS CONTROL TESTS\n");
    printf("==========================================\n");

    test_access_control();

    printf("==========================================\n");
    printf("  ALL ROUTER TESTS PASSED! (100%% OK)\n");
    printf("==========================================\n");
    return 0;
}
