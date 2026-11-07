// =============================================================================
// File   : client/main.c
// Author : TV1 (Hạ tầng mạng)
// Purpose: Client entry-point — dual-thread: receiver + command input
// =============================================================================

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <pthread.h>

#include "../common/protocol.h"
#include "../common/cJSON.h"
#include "net_client.h"
#include "terminal_ui.h"

int main(int argc, char *argv[]) {
    if (argc < 3) {
        fprintf(stderr, "Usage: %s <server_ip> <port>\n", argv[0]);
        return 1;
    }

    const char *host = argv[1];
    int         port = atoi(argv[2]);

    // -----------------------------------------------------------------------
    // 1. Connect to server
    // -----------------------------------------------------------------------
    if (client_connect(host, port) < 0) {
        fprintf(stderr, "Failed to connect to %s:%d\n", host, port);
        return 1;
    }
    tui_print_header();

    // -----------------------------------------------------------------------
    // 2. Start receiver thread (handles server push events)
    // -----------------------------------------------------------------------
    pthread_t recv_tid;
    // TODO: pthread_create(&recv_tid, NULL, client_receiver_thread, NULL);
    (void)recv_tid;

    // -----------------------------------------------------------------------
    // 3. Main thread — interactive command input loop
    // -----------------------------------------------------------------------
    char input[BUFFER_SIZE];
    while (1) {
        // TODO: print prompt, fgets(input, sizeof(input), stdin)
        // TODO: parse input -> build cJSON command -> client_send_command(cmd)
        // TODO: handle "quit" / "exit" -> client_disconnect(); break;
        (void)input;
        break; /* remove once implemented */
    }

    // -----------------------------------------------------------------------
    // 4. Cleanup
    // -----------------------------------------------------------------------
    client_disconnect();
    // TODO: pthread_join(recv_tid, NULL);
    return 0;
}
