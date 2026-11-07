// =============================================================================
// File   : server/db_manager.c
// Author : TV1 (Hạ tầng mạng & Xác thực)
// Purpose: Implementation stubs for the SQLite database layer
// =============================================================================

#include "db_manager.h"
#include <stdio.h>
// #include <sqlite3.h>   /* uncomment once sqlite3 is available */

// static sqlite3 *s_db = NULL;

int db_init(const char *db_path) {
    // TODO: implement
    // 1. sqlite3_open(db_path, &s_db)
    // 2. CREATE TABLE IF NOT EXISTS users (username TEXT PRIMARY KEY, password_hash TEXT)
    (void)db_path;
    return 0;
}

int db_register_user(const char *username, const char *password) {
    // TODO: implement
    // 1. Hash password (e.g. SHA-256 + salt)
    // 2. INSERT OR FAIL INTO users VALUES (?, ?)
    // 3. Return 1 on SQLITE_CONSTRAINT (conflict), -1 on other error, 0 on OK
    (void)username; (void)password;
    return 0;
}

int db_verify_user(const char *username, const char *password) {
    // TODO: implement
    // 1. SELECT password_hash FROM users WHERE username = ?
    // 2. Hash password and compare
    // 3. Return 1 if match, 0 otherwise
    (void)username; (void)password;
    return 0;
}

int db_change_password(const char *username, const char *new_password) {
    // TODO: implement
    (void)username; (void)new_password;
    return 0;
}

void db_close(void) {
    // TODO: implement
    // sqlite3_close(s_db);
}
