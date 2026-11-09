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

static int read_response_status(int test_fd) {
    char buf[1024];
    memset(buf, 0, sizeof(buf));
    int n = recv(test_fd, buf, sizeof(buf) - 1, 0);
    if (n <= 0) return -1;

    cJSON *json = cJSON_Parse(buf);
    if (!json) return -1;

    cJSON *st = cJSON_GetObjectItem(json, "status");
    int status = st ? st->valueint : -1;
    cJSON_Delete(json);
    return status;
}

void test_access_control() {
    int sv[2];
    assert(socketpair(AF_UNIX, SOCK_STREAM, 0, sv) == 0);

    // Khởi tạo Database cho test
    remove(TEST_ROUTER_DB);
    assert(db_init(TEST_ROUTER_DB) == 0);

    ClientSession session;
    memset(&session, 0, sizeof(session));
    session.socket_fd = sv[0];
    strcpy(session.client_ip, "127.0.0.1");

    // Khởi tạo trạng thái game: chưa diễn ra
    memset(&g_game_state, 0, sizeof(g_game_state));
    pthread_mutex_init(&g_game_state.state_mutex, NULL);
    g_game_state.is_running = 0;

    printf("[TEST 1] Kiểm tra gói tin thiếu trường 'cmd' ... ");
    cJSON *req1 = cJSON_Parse("{\"data\":\"hello\"}");
    router_dispatch(&session, req1);
    cJSON_Delete(req1);
    assert(read_response_status(sv[1]) == STATUS_BAD_REQUEST);
    printf("PASSED (400 Bad Request)\n");

    printf("[TEST 2] Kiểm tra lệnh không tồn tại ... ");
    cJSON *req2 = cJSON_Parse("{\"cmd\":\"HACK_DATABASE\"}");
    router_dispatch(&session, req2);
    cJSON_Delete(req2);
    assert(read_response_status(sv[1]) == STATUS_BAD_REQUEST);
    printf("PASSED (400 Bad Request)\n");

    printf("[TEST 3] Tầng 1: Chặn khi chưa đăng nhập (require_auth) ... ");
    session.state = STATE_UNAUTHENTICATED;
    cJSON *req3 = cJSON_Parse("{\"cmd\":\"CREATE_TEAM\",\"team_name\":\"Dragon\"}");
    router_dispatch(&session, req3);
    cJSON_Delete(req3);
    assert(read_response_status(sv[1]) == STATUS_UNAUTHORIZED);
    printf("PASSED (401 Unauthorized)\n");

    printf("[TEST 4] Tầng 2: Chặn khi không phải Đội trưởng (require_leader) ... ");
    session.state = STATE_LOBBY;
    session.role = ROLE_MEMBER; // Chỉ là member
    strcpy(session.username, "bob");
    strcpy(session.token, "fake-token-123");

    cJSON *req4 = cJSON_Parse("{\"cmd\":\"KICK_MEMBER\",\"target\":\"alice\"}");
    router_dispatch(&session, req4);
    cJSON_Delete(req4);
    assert(read_response_status(sv[1]) == STATUS_FORBIDDEN);
    printf("PASSED (403 Forbidden - Chỉ Leader mới có quyền)\n");

    printf("[TEST 5] Tầng 3: Chặn khi trận đấu chưa bắt đầu (require_in_game) ... ");
    session.role = ROLE_LEADER;
    g_game_state.is_running = 0; // Trận đấu chưa chạy

    cJSON *req5 = cJSON_Parse("{\"cmd\":\"ATTACK_CASTLE\",\"castle_id\":1}");
    router_dispatch(&session, req5);
    cJSON_Delete(req5);
    assert(read_response_status(sv[1]) == STATUS_BAD_REQUEST);
    printf("PASSED (400 Bad Request - Trận đấu chưa diễn ra)\n");

    printf("[TEST 6] Đăng ký / Đăng nhập được đi qua mà không cần login trước ... ");
    session.state = STATE_UNAUTHENTICATED;
    session.username[0] = '\0';
    session.token[0] = '\0';

    // Gửi lệnh REGISTER (TV1 handler đã có sẵn)
    cJSON *req6 = cJSON_Parse("{\"cmd\":\"REGISTER\",\"username\":\"testuser\",\"password\":\"123456\"}");
    router_dispatch(&session, req6);
    cJSON_Delete(req6);
    // Nhận phản hồi từ handle_register
    int status6 = read_response_status(sv[1]);
    assert(status6 == STATUS_OK || status6 == STATUS_CONFLICT);
    printf("PASSED (Không bị chặn bởi require_auth)\n");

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

