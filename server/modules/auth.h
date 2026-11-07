// =============================================================================
// File   : server/modules/auth.h
// Author : TV1 (Hạ tầng mạng & Xác thực)
// Purpose: Authentication command handlers (register / login / logout)
// =============================================================================

#ifndef AUTH_H
#define AUTH_H

#include "../../common/cJSON.h"
#include "../session.h"

/** Handle CMD_REGISTER — create a new user account. */
void handle_register(ClientSession *session, cJSON *data);

/** Handle CMD_LOGIN — verify credentials and issue a session token. */
void handle_login(ClientSession *session, cJSON *data);

/** Handle logout — invalidate the current session token. */
void handle_logout(ClientSession *session, cJSON *data);

#endif /* AUTH_H */
