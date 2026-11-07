// =============================================================================
// File   : server/db_manager.h
// Author : TV1 (Hạ tầng mạng & Xác thực)
// Purpose: SQLite database abstraction layer for user management
// =============================================================================

#ifndef DB_MANAGER_H
#define DB_MANAGER_H

/**
 * Open (or create) the SQLite database at `db_path` and ensure the schema
 * exists.
 * @return 0 on success, non-zero on error.
 */
int db_init(const char *db_path);

/**
 * Register a new user with the given credentials.
 * Password should be stored as a salted hash.
 * @return  0 on success,
 *          1 if username already exists,
 *         -1 on database error.
 */
int db_register_user(const char *username, const char *password);

/**
 * Verify that (username, password) is a valid credential pair.
 * @return  1 if valid, 0 if invalid, -1 on error.
 */
int db_verify_user(const char *username, const char *password);

/**
 * Update the stored password for `username`.
 * @return 0 on success, non-zero on error.
 */
int db_change_password(const char *username, const char *new_password);

/** Flush and close the database connection. */
void db_close(void);

#endif /* DB_MANAGER_H */
