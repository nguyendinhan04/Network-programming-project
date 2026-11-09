// =============================================================================
// File   : server/main.c
// Author : TV1 (Hạ tầng mạng & Xác thực)
// Purpose: Server entry-point — select() I/O Multiplexing + pthread Ticker
// =============================================================================

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <errno.h>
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
// Global Singleton State (khai báo extern trong game_state.h)
// ---------------------------------------------------------------------------
GameState g_game_state;

// Cờ điều khiển tắt server an toàn (Graceful shutdown)
static volatile sig_atomic_t s_server_running = 1;

static void handle_sigint(int sig) {
    (void)sig;
    s_server_running = 0;
}

// Khởi tạo các thông số bản đồ và trận đấu ban đầu
static void init_game_world(void) {
    memset(&g_game_state, 0, sizeof(g_game_state));
    pthread_mutex_init(&g_game_state.state_mutex, NULL);

    g_game_state.is_running = 0;
    g_game_state.team_count = 0;

    // Khởi tạo 6 bãi khai thác tài nguyên
    ResourceType types[6] = {
        RES_WOOD, RES_STONE, RES_IRON,
        RES_WOOD, RES_STONE, RES_IRON
    };

    for (int i = 0; i < 6; i++) {
        g_game_state.mines[i].node_id = i + 1;
        g_game_state.mines[i].team_id_owner = -1;
        g_game_state.mines[i].is_locked = 0;
        g_game_state.mines[i].unlock_at = 0;
        g_game_state.mines[i].resource_type = types[i];
    }

    // Khởi tạo 3 lâu đài trung lập ban đầu
    for (int i = 0; i < 3; i++) {
        g_game_state.castles[i].castle_id = i + 1;
        g_game_state.castles[i].owner_team_id = -1; // Chưa đội nào chiếm
        g_game_state.castles[i].def_total = 0;
        g_game_state.castles[i].def_layer_count = 0;
    }
}

// ---------------------------------------------------------------------------
// MAIN: Socket I/O Multiplexing Server
// ---------------------------------------------------------------------------
int main(int argc, char *argv[]) {
    int port = 8888; // Port mặc định nếu không truyền tham số
    if (argc >= 2) {
        port = atoi(argv[1]);
        if (port <= 0 || port > 65535) {
            fprintf(stderr, "Port khong hop le. Vui long chon port trong khoang 1024 - 65535.\n");
            return 1;
        }
    }

    // Bắt tín hiệu Ctrl+C để giải phóng tài nguyên an toàn
    signal(SIGINT, handle_sigint);
    signal(SIGTERM, handle_sigint);

    // -----------------------------------------------------------------------
    // 1. Khởi tạo các hệ thống con
    // -----------------------------------------------------------------------
    logger_init("server.log");
    log_event(LOG_INFO, "0.0.0.0", "SYSTEM", "=== HE THONG SERVER DANG KHOI DONG ===");

    session_manager_init();

    if (db_init("game.db") != 0) {
        log_event(LOG_ERROR, "0.0.0.0", "SYSTEM", "Khoi tao Database that bai!");
        logger_close();
        return 1;
    }
    log_event(LOG_INFO, "0.0.0.0", "SYSTEM", "Ket noi Database game.db thanh cong");

    init_game_world();

    // -----------------------------------------------------------------------
    // 2. Tạo Socket TCP Server (IPv4, Non-blocking ReuseAddr)
    // -----------------------------------------------------------------------
    int server_fd = socket(AF_INET, SOCK_STREAM, 0);
    if (server_fd < 0) {
        log_event(LOG_ERROR, "0.0.0.0", "SYSTEM", "Loi tao socket: %s", strerror(errno));
        return 1;
    }

    int opt = 1;
    if (setsockopt(server_fd, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt)) < 0) {
        log_event(LOG_WARNING, "0.0.0.0", "SYSTEM", "Loi setsockopt SO_REUSEADDR");
    }

    struct sockaddr_in server_addr;
    memset(&server_addr, 0, sizeof(server_addr));
    server_addr.sin_family      = AF_INET;
    server_addr.sin_addr.s_addr = INADDR_ANY;
    server_addr.sin_port        = htons(port);

    if (bind(server_fd, (struct sockaddr *)&server_addr, sizeof(server_addr)) < 0) {
        log_event(LOG_ERROR, "0.0.0.0", "SYSTEM", "Loi bind port %d: %s", port, strerror(errno));
        close(server_fd);
        return 1;
    }

    if (listen(server_fd, 32) < 0) {
        log_event(LOG_ERROR, "0.0.0.0", "SYSTEM", "Loi listen socket");
        close(server_fd);
        return 1;
    }

    log_event(LOG_INFO, "0.0.0.0", "SYSTEM", "Socket Server dang lang nghe tren port %d ...", port);

    // -----------------------------------------------------------------------
    // 3. Khởi tạo POSIX Thread (pthread): Luồng Ticker 30 giây chạy nền
    // -----------------------------------------------------------------------
    pthread_t ticker_tid;
    if (pthread_create(&ticker_tid, NULL, ticker_thread_func, NULL) != 0) {
        log_event(LOG_WARNING, "0.0.0.0", "SYSTEM", "Khong the khoi tao ticker thread");
    } else {
        log_event(LOG_INFO, "0.0.0.0", "SYSTEM", "Ticker Thread (30s background loop) khoi tao thanh cong");
    }

    // -----------------------------------------------------------------------
    // 4. Vòng lặp I/O Multiplexing chính với select()
    // -----------------------------------------------------------------------
    fd_set master_set, read_fds;
    FD_ZERO(&master_set);
    FD_SET(server_fd, &master_set);
    int fdmax = server_fd;

    while (s_server_running) {
        read_fds = master_set;

        // Thiết lập timeout 1s để vòng lặp thức dậy định kỳ kiểm tra cờ tắt server (Ctrl+C)
        struct timeval tv;
        tv.tv_sec  = 1;
        tv.tv_usec = 0;

        int activity = select(fdmax + 1, &read_fds, NULL, NULL, &tv);

        if (activity < 0) {
            if (errno == EINTR) continue; // Bị ngắt bởi tín hiệu hệ thống
            log_event(LOG_ERROR, "0.0.0.0", "SYSTEM", "Loi trong select(): %s", strerror(errno));
            break;
        }

        if (activity == 0) {
            continue; // Hết timeout 1s, tiep tuc kiem tra s_server_running
        }

        // Quét danh sách các socket có sự kiện đọc
        for (int fd = 0; fd <= fdmax; fd++) {
            if (!FD_ISSET(fd, &read_fds)) continue;

            if (fd == server_fd) {
                // -----------------------------------------------------------
                // Sự kiện A: Có kết nối Client mới gõ cửa
                // -----------------------------------------------------------
                struct sockaddr_in client_addr;
                socklen_t addrlen = sizeof(client_addr);
                int new_fd = accept(server_fd, (struct sockaddr *)&client_addr, &addrlen);

                if (new_fd < 0) {
                    log_event(LOG_WARNING, "0.0.0.0", "SYSTEM", "Loi accept ket noi moi");
                    continue;
                }

                char *client_ip = inet_ntoa(client_addr.sin_addr);
                ClientSession *session = session_create(new_fd, client_ip);

                if (!session) {
                    // Đạt ngưỡng tối đa kết nối (MAX_CLIENTS)
                    log_event(LOG_WARNING, client_ip, "-", "Tu choi ket noi fd=%d: Server da day (MAX_CLIENTS)", new_fd);
                    const char *full_resp = "{\"status\":503,\"msg\":\"Server full\"}\r\n";
                    send(new_fd, full_resp, strlen(full_resp), 0);
                    close(new_fd);
                } else {
                    FD_SET(new_fd, &master_set);
                    if (new_fd > fdmax) fdmax = new_fd;
                    log_event(LOG_INFO, client_ip, "-", "Client moi ket noi thanh cong (fd=%d)", new_fd);
                }
            } else {
                // -----------------------------------------------------------
                // Sự kiện B: Dữ liệu gửi đến từ một Client đang chơi
                // -----------------------------------------------------------
                ClientSession *session = session_find_by_fd(fd);
                char tmp[BUFFER_SIZE];
                ssize_t n = recv(fd, tmp, sizeof(tmp), 0);

                if (n <= 0) {
                    // Client ngắt kết nối (hoặc tắt ứng dụng)
                    const char *ip_str   = session ? session->client_ip : "UNKNOWN";
                    const char *user_str = session ? session->username  : "-";
                    log_event(LOG_INFO, ip_str, user_str, "Client da ngat ket noi (fd=%d)", fd);

                    close(fd);
                    FD_CLR(fd, &master_set);
                    if (session) session_destroy(fd);
                } else {
                    if (!session) {
                        close(fd);
                        FD_CLR(fd, &master_set);
                        continue;
                    }

                    // 1. Nạp luồng byte vừa nhận vào Ring Buffer chống dính gói
                    ring_buffer_write(&session->rx_buf, tmp, (int)n);

                    // 2. Kiểm tra phòng vệ: Buffer đầy 100% mà không có ranh giới gói \r\n (Anti-DoS)
                    char line[BUFFER_SIZE];
                    int has_line = ring_buffer_read_line(&session->rx_buf, line);

                    if (has_line == 0 && ring_buffer_free_space(&session->rx_buf) == 0) {
                        log_event(LOG_WARNING, session->client_ip, session->username,
                                  "Client gui goi tin vuot nguong 8KB hoac khong dung cu phap. Drop socket!");
                        const char *err_msg = "{\"status\":413,\"msg\":\"Payload Too Large (>8KB)\"}\r\n";
                        send(fd, err_msg, strlen(err_msg), 0);
                        close(fd);
                        FD_CLR(fd, &master_set);
                        session_destroy(fd);
                        continue;
                    }

                    // 3. Tách từng bản tin hoàn chỉnh và chuyển tiếp vào Router
                    while (has_line > 0) {
                        cJSON *req = cJSON_Parse(line);
                        if (req) {
                            router_dispatch(session, req);
                            cJSON_Delete(req);
                        } else {
                            log_event(LOG_WARNING, session->client_ip, session->username,
                                      "Du lieu JSON khong dung cu phap: %s", line);
                            send_response(session, STATUS_BAD_REQUEST, "JSON syntax error", NULL);
                        }

                        has_line = ring_buffer_read_line(&session->rx_buf, line);
                    }
                }
            }
        }
    }

    // -----------------------------------------------------------------------
    // 5. Giải phóng tài nguyên và tắt Server an toàn (Graceful Shutdown)
    // -----------------------------------------------------------------------
    log_event(LOG_INFO, "0.0.0.0", "SYSTEM", "Nhan tin hieu dung server. Dang dong cac ket noi...");

    for (int fd = 0; fd <= fdmax; fd++) {
        if (FD_ISSET(fd, &master_set)) {
            close(fd);
        }
    }

    db_close();
    pthread_mutex_destroy(&g_game_state.state_mutex);
    log_event(LOG_INFO, "0.0.0.0", "SYSTEM", "Server da tat an toan.");
    logger_close();

    printf("\n>>> Server da tat thanh cong.\n");
    return 0;
}
