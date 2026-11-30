// =============================================================================
// File   : server/net_helpers.h
// Author : TV1 (Hạ tầng mạng)
// Purpose: JSON send helpers — used by TV2, TV3, TV4 modules
// =============================================================================

#ifndef NET_HELPERS_H
#define NET_HELPERS_H

#include "../common/cJSON.h"
#include "session.h"

// ---------------------------------------------------------------------------
// API
// ---------------------------------------------------------------------------

/**
 * Serialise `json` to string, append \r\n, and send over `socket_fd`.
 * The caller retains ownership of `json`.
 */
void send_json(int socket_fd, cJSON *json);

/**
 * Build a standard response envelope and send it to `session`.
 * Envelope: { "status": <status>, "msg": "<msg>", "data": <data> }
 * `data` may be NULL.
 */
void send_response(ClientSession *session, int status,
                   const char *msg, cJSON *data);

/**
 * Same envelope as send_response, plus "error" when `error` is non-empty.
 * Economy handlers use this so the client can branch on a stable code.
 */
void send_error(ClientSession *session, int status, const char *error,
                const char *msg, cJSON *data);

/**
 * Send a push event to the session whose username matches `username`.
 * Envelope: { "event": "<event>", "payload": <payload> }
 */
void send_to_user(const char *username, const char *event, cJSON *payload);

/**
 * Broadcast a push event to every member of `team_id`.
 */
void broadcast_to_team(int team_id, const char *event, cJSON *payload);

/** Broadcast a push event to every connected member of `lobby_id`. */
void broadcast_to_lobby(int lobby_id, const char *event, cJSON *payload);

/**
 * Broadcast a push event to ALL connected, authenticated clients.
 */
void broadcast_all(const char *event, cJSON *payload);

#endif /* NET_HELPERS_H */
