// =============================================================================
// File   : server/session.h
// Author : TV1 (Hạ tầng mạng)
// Purpose: Per-client session management
// =============================================================================

#ifndef SESSION_H
#define SESSION_H

#include <netinet/in.h>
#include "../common/protocol.h"
#include "../common/ring_buffer.h"

// ---------------------------------------------------------------------------
// Struct
// ---------------------------------------------------------------------------

typedef struct {
    int        socket_fd;
    char       username[32];
    char       token[TOKEN_LEN];
    UserRole   role;
    UserState  state;
    int        lobby_id;         /* -1 when not in a Lobby */
    int        team_id;          /* -1 if not in a team */
    char       client_ip[INET_ADDRSTRLEN];
    RingBuffer rx_buf;
} ClientSession;

// ---------------------------------------------------------------------------
// API
// ---------------------------------------------------------------------------

/** Initialise the session table. Call once at startup. */
void session_manager_init(void);

/**
 * Allocate a new session for an accepted connection.
 * @return pointer to the new session, or NULL if the table is full.
 */
ClientSession *session_create(int socket_fd, const char *client_ip);

/** Look up a session by its auth token. @return NULL if not found. */
ClientSession *session_find_by_token(const char *token);

/** Look up a session by username. @return NULL if not found. */
ClientSession *session_find_by_username(const char *username);

/** Look up a session by socket file descriptor. @return NULL if not found. */
ClientSession *session_find_by_fd(int fd);

/** Remove and free the session associated with `socket_fd`. */
void session_destroy(int socket_fd);

/**
 * Populate `out` (caller-allocated array of MAX_CLIENTS pointers) with all
 * active sessions and set `*count`.
 */
void session_list_all(ClientSession **out, int *count);

/**
 * Generate a standard cryptographically random UUID v4 string (36 chars + '\0').
 */
void session_generate_token(char out_token[TOKEN_LEN]);

#endif /* SESSION_H */
