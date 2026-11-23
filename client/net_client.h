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
 * Optional hook for the window client. Set it before starting the receiver
 * thread. NULL keeps the terminal printer. The callback runs on the receiver
 * thread and must not draw. `msg` is owned by the receiver and is freed
 * after the callback returns. The bytes on the socket are unchanged.
 */
typedef void (*ClientMessageFn)(cJSON *msg);
void client_set_message_handler(ClientMessageFn fn);

/** 1 while the TCP connection is still up. */
int client_is_connected(void);

/**
 * Receiver thread entry-point.
 * Reads newline-delimited JSON from the server, parses it, and either
 * forwards it to the message handler or prints it on the terminal.
 * @param arg unused (pass NULL)
 */
void *client_receiver_thread(void *arg);

#endif /* NET_CLIENT_H */
