// =============================================================================
// File   : server/router.h
// Author : TV1 (Hạ tầng mạng)
// Purpose: Command dispatch table — maps cmd strings to handler functions
// =============================================================================

#ifndef ROUTER_H
#define ROUTER_H

#include "../common/cJSON.h"
#include "session.h"

// ---------------------------------------------------------------------------
// Handler function type
// ---------------------------------------------------------------------------

/** Signature every command handler must conform to. */
typedef void (*CommandHandler)(ClientSession *session, cJSON *data);

// ---------------------------------------------------------------------------
// Route entry
// ---------------------------------------------------------------------------

typedef struct {
    const char     *cmd;             /* CMD_xxx string from protocol.h */
    CommandHandler  handler;         /* NULL = not yet implemented      */
    int             require_auth;    /* 1 = must be authenticated       */
    int             require_leader;  /* 1 = must be team leader         */
    int             require_in_game; /* 1 = game must be running        */
} CommandRoute;

// ---------------------------------------------------------------------------
// API
// ---------------------------------------------------------------------------

/**
 * Parse `request` JSON, look up cmd in the route table, enforce constraints,
 * and call the matching handler.
 */
void router_dispatch(ClientSession *session, cJSON *request);

#endif /* ROUTER_H */
