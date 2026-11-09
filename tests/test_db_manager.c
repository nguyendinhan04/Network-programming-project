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
    printf("[TEST 1] Khởi tạo Database và Bảng Users ... ");
    remove(TEST_DB_FILE); // Xóa DB cũ nếu có
    int rc = db_init(TEST_DB_FILE);
    assert(rc == 0 && "db_init() phải trả về 0");
    printf("PASSED\n");

    printf("[TEST 2] Đăng ký người dùng mới (alice) ... ");
    rc = db_register_user("alice", "secret123");
    assert(rc == 0 && "Đăng ký alice lần đầu phải thành công");
    printf("PASSED\n");

    printf("[TEST 3] Kiểm tra chống trùng lặp tài khoản (duplicate username) ... ");
    rc = db_register_user("alice", "another_password");
    assert(rc == 1 && "Đăng ký trùng username phải trả về 1 (Conflict)");
    printf("PASSED\n");

    printf("[TEST 4] Xác thực đăng nhập đúng mật khẩu ... ");
    rc = db_verify_user("alice", "secret123");
    assert(rc == 1 && "Xác thực đúng pass phải trả về 1");
    printf("PASSED\n");

    printf("[TEST 5] Xác thực đăng nhập sai mật khẩu ... ");
    rc = db_verify_user("alice", "wrong_pass");
    assert(rc == 0 && "Xác thực sai pass phải trả về 0");
    printf("PASSED\n");

    printf("[TEST 6] Xác thực tài khoản không tồn tại ... ");
    rc = db_verify_user("non_existent_user", "password");
    assert(rc == 0 && "Tài khoản không tồn tại phải trả về 0");
    printf("PASSED\n");

    printf("[TEST 7] Đổi mật khẩu người dùng ... ");
    rc = db_change_password("alice", "new_secret_456");
    assert(rc == 0 && "Đổi mật khẩu alice phải thành công");

    // Mật khẩu cũ không còn dùng được
    assert(db_verify_user("alice", "secret123") == 0);
    // Mật khẩu mới hoạt động
    assert(db_verify_user("alice", "new_secret_456") == 1);
    printf("PASSED\n");

    printf("[TEST 8] Thử nghiệm tấn công SQL Injection ... ");
    // Kẻ tấn công cố tình nhập chuỗi injection vào username hoặc password
    const char *hack_user = "hacker' OR '1'='1";
    const char *hack_pass = "anything' OR '1'='1";

    rc = db_register_user(hack_user, hack_pass);
    assert(rc == 0 && "Tên có ký tự đặc biệt được xử lý như chuỗi thuần, không inject SQL");

    // Thử bypass login
    rc = db_verify_user("alice' OR '1'='1", "fake");
    assert(rc == 0 && "SQL Injection bypass login bị chặn đứng hoàn toàn");
    printf("PASSED (An toàn tuyệt đối)\n");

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

