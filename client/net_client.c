// =============================================================================
// File   : client/net_client.c
// Author : TV1 (Hạ tầng mạng)
// Purpose: Implementation stubs for client network helpers
// =============================================================================

#include "net_client.h"
#include "terminal_ui.h"
#include "../common/protocol.h"
#include "../common/ring_buffer.h"
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>

static int        s_sock_fd  = -1;
static RingBuffer s_rx_buf;

int client_connect(const char *host, int port) {
    // TODO: implement
    // 1. socket(AF_INET, SOCK_STREAM, 0)
    // 2. Build sockaddr_in with host + port
    // 3. connect()
    // 4. ring_buffer_init(&s_rx_buf)
    // 5. Store fd in s_sock_fd, return fd
    (void)host; (void)port;
    return -1;
}

void client_disconnect(void) {
    // TODO: implement
    // close(s_sock_fd); s_sock_fd = -1;
}

void client_send_command(cJSON *cmd) {
    // TODO: implement
    // 1. cJSON_PrintUnformatted(cmd) -> str
    // 2. append \r\n
    // 3. send(s_sock_fd, ...)
    (void)cmd;
}

void *client_receiver_thread(void *arg) {
    // TODO: implement
    // Loop:
    //   recv() into tmp buffer
    //   ring_buffer_write(&s_rx_buf, ...)
    //   while ring_buffer_read_line -> cJSON_Parse -> tui_print_log / handle event
    (void)arg;
    return NULL;
}
