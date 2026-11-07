// =============================================================================
// File   : server/main.c
// Author : TV1 (Hạ tầng mạng)
// Purpose: Server entry-point — select() I/O loop + ticker thread
// =============================================================================

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <pthread.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <sys/select.h>
#include <signal.h>

#include "../common/protocol.h"
#include "../common/logger.h"
#include "../common/ring_buffer.h"
#include "game_state.h"
#include "session.h"
#include "net_helpers.h"
#include "router.h"
#include "db_manager.h"
#include "modules/economy.h"   /* ticker_thread_func */

// ---------------------------------------------------------------------------
// Global singleton (declared extern in game_state.h)
// ---------------------------------------------------------------------------
GameState g_game_state;

// ---------------------------------------------------------------------------
// main
// ---------------------------------------------------------------------------
int main(int argc, char *argv[]) {
    if (argc < 2) {
        fprintf(stderr, "Usage: %s <port>\n", argv[0]);
        return 1;
    }
    int port = atoi(argv[1]);

    // -----------------------------------------------------------------------
    // 1. Initialise subsystems
    // -----------------------------------------------------------------------
    logger_init("server.log");
    session_manager_init();
    db_init("game.db");
    pthread_mutex_init(&g_game_state.state_mutex, NULL);
    // TODO: initialise mines, castles, etc.

    // -----------------------------------------------------------------------
    // 2. Create server TCP socket
    // -----------------------------------------------------------------------
    int server_fd = -1;
    // TODO: socket() -> setsockopt(SO_REUSEADDR) -> bind() -> listen()
    (void)port; (void)server_fd;

    // -----------------------------------------------------------------------
    // 3. Start ticker thread (TV3)
    // -----------------------------------------------------------------------
    pthread_t ticker_tid;
    // TODO: pthread_create(&ticker_tid, NULL, ticker_thread_func, NULL);
    (void)ticker_tid;

    // -----------------------------------------------------------------------
    // 4. Main select() loop
    // -----------------------------------------------------------------------
    fd_set master_set, read_fds;
    FD_ZERO(&master_set);
    int fdmax = server_fd;
    FD_SET(server_fd, &master_set);

    while (1) {
        read_fds = master_set;

        // TODO: select(fdmax + 1, &read_fds, NULL, NULL, NULL)

        for (int fd = 0; fd <= fdmax; fd++) {
            if (!FD_ISSET(fd, &read_fds)) continue;

            if (fd == server_fd) {
                // ---- Accept new connection ----
                struct sockaddr_in client_addr;
                socklen_t addrlen = sizeof(client_addr);
                int new_fd = -1;
                // TODO: new_fd = accept(server_fd, ...)
                // TODO: session_create(new_fd, inet_ntoa(client_addr.sin_addr))
                // TODO: FD_SET(new_fd, &master_set); fdmax = MAX(fdmax, new_fd)
                (void)client_addr; (void)addrlen; (void)new_fd;
            } else {
                // ---- Read data from existing client ----
                char tmp[BUFFER_SIZE];
                ssize_t n = -1;
                // TODO: n = recv(fd, tmp, sizeof(tmp), 0)
                // TODO: if (n <= 0) -> session_destroy(fd); FD_CLR(fd, &master_set)
                // TODO: ring_buffer_write(&session->rx_buf, tmp, n)

                // ---- Parse complete lines and dispatch ----
                char line[BUFFER_SIZE];
                // TODO: while (ring_buffer_read_line(&session->rx_buf, line) > 0)
                //         cJSON *req = cJSON_Parse(line);
                //         router_dispatch(session, req);
                //         cJSON_Delete(req);
                (void)tmp; (void)n; (void)line;
            }
        }
    }

    // -----------------------------------------------------------------------
    // 5. Cleanup (unreachable in normal operation)
    // -----------------------------------------------------------------------
    db_close();
    logger_close();
    pthread_mutex_destroy(&g_game_state.state_mutex);
    return 0;
}
