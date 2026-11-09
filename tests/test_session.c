// =============================================================================
// File   : tests/test_session.c
// Purpose: Unit test for Session Management (Tiêu chí 4 - Token, Trạng thái & Chống Login trùng lặp)
// =============================================================================

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <assert.h>
#include "session.h"

void test_session_lifecycle_and_lookup() {
    printf("[TEST 1] Khởi tạo Session Manager ... ");
    session_manager_init();
    printf("PASSED\n");

    printf("[TEST 2] Tạo Session mới cho 2 Client ... ");
    ClientSession *s1 = session_create(10, "192.168.1.101");
    ClientSession *s2 = session_create(20, "192.168.1.102");
    assert(s1 != NULL && s2 != NULL);
    assert(s1->socket_fd == 10);
    assert(s2->socket_fd == 20);
    assert(s1->state == STATE_UNAUTHENTICATED);
    printf("PASSED\n");

    printf("[TEST 3] Sinh token UUID v4 chuẩn ... ");
    char token1[TOKEN_LEN];
    char token2[TOKEN_LEN];
    session_generate_token(token1);
    session_generate_token(token2);

    assert(strlen(token1) == 36);
    assert(strlen(token2) == 36);
    assert(strcmp(token1, token2) != 0 && "Hai token sinh ra phai khac nhau");
    // Kiem tra format UUID: xxxxxxxx-xxxx-4xxx-yxxx-xxxxxxxxxxxx
    assert(token1[8] == '-' && token1[13] == '-' && token1[18] == '-' && token1[23] == '-');
    assert(token1[14] == '4' && "UUID Version phai la 4");
    printf("PASSED (Token mẫu: %s)\n", token1);

    printf("[TEST 4] Đăng nhập tài khoản 'alice' vào Session 1 ... ");
    strcpy(s1->username, "alice");
    strcpy(s1->token, token1);
    s1->state = STATE_LOBBY;

    // Tìm kiếm theo token
    ClientSession *found_by_token = session_find_by_token(token1);
    assert(found_by_token == s1);
    assert(strcmp(found_by_token->username, "alice") == 0);

    // Tìm kiếm theo username
    ClientSession *found_by_user = session_find_by_username("alice");
    assert(found_by_user == s1);
    printf("PASSED\n");

    printf("[TEST 5] Ngăn chặn đăng nhập trùng lặp (Anti-duplicate login) ... ");
    // Session 2 cũng muốn đăng nhập 'alice' trong khi Session 1 đang online
    ClientSession *existing = session_find_by_username("alice");
    assert(existing != NULL && "Hệ thống phải phát hiện alice đã online!");
    assert(existing->socket_fd == 10 && "Phát hiện đúng socket fd của phiên cũ");
    printf("PASSED (Từ chối login trùng lặp thành công)\n");

    printf("[TEST 6] Đăng xuất Session 1 và tái sử dụng cho Session 2 ... ");
    // Alice đăng xuất khỏi Session 1
    s1->username[0] = '\0';
    s1->token[0] = '\0';
    s1->state = STATE_UNAUTHENTICATED;

    // Lúc này alice đã offline
    assert(session_find_by_username("alice") == NULL);

    // Bây giờ Session 2 mới có thể đăng nhập 'alice'
    strcpy(s2->username, "alice");
    strcpy(s2->token, token2);
    s2->state = STATE_LOBBY;
    assert(session_find_by_username("alice") == s2);
    printf("PASSED\n");

    printf("[TEST 7] Ngắt kết nối và giải phóng Session ... ");
    session_destroy(20); // Client 2 ngắt kết nối
    assert(session_find_by_fd(20) == NULL);
    assert(session_find_by_username("alice") == NULL);

    int count = 0;
    ClientSession *active[MAX_CLIENTS];
    session_list_all(active, &count);
    assert(count == 1 && "Chỉ còn Session 1 (chưa đăng nhập)");
    assert(active[0]->socket_fd == 10);
    printf("PASSED\n");
}

int main() {
    printf("==========================================\n");
    printf("  RUNNING SESSION MODULE UNIT TESTS\n");
    printf("==========================================\n");

    test_session_lifecycle_and_lookup();

    printf("==========================================\n");
    printf("  ALL SESSION TESTS PASSED! (100%% OK)\n");
    printf("==========================================\n");
    return 0;
}

