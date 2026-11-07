// =============================================================================
// File   : client/net_client.h
// Author : TV1 (Hạ tầng mạng)
// Purpose: Client-side network connection and send/receive helpers
// =============================================================================

#ifndef NET_CLIENT_H
#define NET_CLIENT_H

#include "../common/cJSON.h"

/**
 * Connect to `host`:`port` via TCP.
 * @return socket fd on success, -1 on error.
 */
int client_connect(const char *host, int port);

/** Cleanly shut down and close the connection. */
void client_disconnect(void);

/**
 * Serialise `cmd` to JSON + \r\n and send over the established connection.
 * Does NOT take ownership of `cmd`.
 */
void client_send_command(cJSON *cmd);

/**
 * Receiver thread entry-point.
 * Reads newline-delimited JSON from the server, parses it, and delegates to
 * the terminal UI for display.
 * @param arg unused (pass NULL)
 */
void *client_receiver_thread(void *arg);

#endif /* NET_CLIENT_H */
