// =============================================================================
// File   : tests/test_db_manager.c
// Purpose: Unit test for Database Manager (Tiêu chí 3 - SQLite, Hash & Chống SQL Injection)
// =============================================================================

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <assert.h>
#include "db_manager.h"

#define TEST_DB_FILE "test_game.db"

void test_db_crud_and_auth() {
    printf("[TEST 1] Initialize database and users table ... ");
    remove(TEST_DB_FILE); // Xóa DB cũ nếu có
    int rc = db_init(TEST_DB_FILE);
    assert(rc == 0 && "db_init() must return 0");
    printf("PASSED\n");

    printf("[TEST 2] Register new user (alice) ... ");
    rc = db_register_user("alice", "secret123");
    assert(rc == 0 && "First registration of alice must succeed");
    printf("PASSED\n");

    printf("[TEST 3] Reject duplicate username registration ... ");
    rc = db_register_user("alice", "another_password");
    assert(rc == 1 && "Duplicate username registration must return 1 (Conflict)");
    printf("PASSED\n");

    printf("[TEST 4] Verify login with valid password ... ");
    rc = db_verify_user("alice", "secret123");
    assert(rc == 1 && "Valid password verification must return 1");
    printf("PASSED\n");

    printf("[TEST 5] Reject login with wrong password ... ");
    rc = db_verify_user("alice", "wrong_pass");
    assert(rc == 0 && "Wrong password verification must return 0");
    printf("PASSED\n");

    printf("[TEST 6] Reject login for non-existent user ... ");
    rc = db_verify_user("non_existent_user", "password");
    assert(rc == 0 && "Non-existent account must return 0");
    printf("PASSED\n");

    printf("[TEST 7] Change user password ... ");
    rc = db_change_password("alice", "new_secret_456");
    assert(rc == 0 && "Changing alice's password must succeed");

    // Mật khẩu cũ không còn dùng được
    assert(db_verify_user("alice", "secret123") == 0);
    // Mật khẩu mới hoạt động
    assert(db_verify_user("alice", "new_secret_456") == 1);
    printf("PASSED\n");

    printf("[TEST 8] Test SQL injection resistance ... ");
    // Kẻ tấn công cố tình nhập chuỗi injection vào username hoặc password
    const char *hack_user = "hacker' OR '1'='1";
    const char *hack_pass = "anything' OR '1'='1";

    rc = db_register_user(hack_user, hack_pass);
    assert(rc == 0 && "Username with special characters is treated as plain text, not SQL injection");

    // Thử bypass login
    rc = db_verify_user("alice' OR '1'='1", "fake");
    assert(rc == 0 && "SQL injection login bypass must be completely blocked");
    printf("PASSED (Fully protected)\n");

    db_close();
    remove(TEST_DB_FILE); // Dọn dẹp
}

int main() {
    printf("==========================================\n");
    printf("  RUNNING DB_MANAGER MODULE UNIT TESTS\n");
    printf("==========================================\n");

    test_db_crud_and_auth();

    printf("==========================================\n");
    printf("  ALL DB_MANAGER TESTS PASSED! (100%% OK)\n");
    printf("==========================================\n");
    return 0;
}

