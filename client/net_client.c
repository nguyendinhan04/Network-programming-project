// =============================================================================
// File   : client/net_client.c
// Author : TV1 (Hạ tầng mạng)
// Purpose: Client network connection, send commands, and async receiver thread
// =============================================================================

#include "net_client.h"
#include "terminal_ui.h"
#include "../common/protocol.h"
#include "../common/ring_buffer.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <pthread.h>
#include <unistd.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>

static int        s_sock_fd = -1;
static RingBuffer s_rx_buf;
static volatile int s_client_running = 1;
static volatile int s_link_up = 0;
static char       s_auth_token[TOKEN_LEN];
static pthread_mutex_t s_token_mutex = PTHREAD_MUTEX_INITIALIZER;
static ClientMessageFn s_on_message = NULL;

void client_set_message_handler(ClientMessageFn fn) {
    s_on_message = fn;
}

int client_is_connected(void) {
    return s_link_up;
}

int client_connect(const char *host, int port) {
    if (!host || port <= 0) return -1;

    s_sock_fd = socket(AF_INET, SOCK_STREAM, 0);
    if (s_sock_fd < 0) {
        perror("Could not create client socket");
        return -1;
    }

    struct sockaddr_in serv_addr;
    memset(&serv_addr, 0, sizeof(serv_addr));
    serv_addr.sin_family = AF_INET;
    serv_addr.sin_port   = htons(port);

    if (inet_pton(AF_INET, host, &serv_addr.sin_addr) <= 0) {
        perror("Invalid IP address");
        close(s_sock_fd);
        s_sock_fd = -1;
        return -1;
    }

    if (connect(s_sock_fd, (struct sockaddr *)&serv_addr, sizeof(serv_addr)) < 0) {
        perror("Could not connect to server");
        close(s_sock_fd);
        s_sock_fd = -1;
        return -1;
    }

    ring_buffer_init(&s_rx_buf);
    s_client_running = 1;
    s_link_up = 1;
    pthread_mutex_lock(&s_token_mutex);
    s_auth_token[0] = '\0';
    pthread_mutex_unlock(&s_token_mutex);
    return s_sock_fd;
}

void client_disconnect(void) {
    s_client_running = 0;
    s_link_up = 0;
    pthread_mutex_lock(&s_token_mutex);
    s_auth_token[0] = '\0';
    pthread_mutex_unlock(&s_token_mutex);
    if (s_sock_fd >= 0) {
        close(s_sock_fd);
        s_sock_fd = -1;
    }
}

void client_send_command(cJSON *cmd) {
    if (s_sock_fd < 0 || !cmd) return;

    char *original_json = cJSON_PrintUnformatted(cmd);
    if (!original_json) return;

    cJSON *request = cJSON_Parse(original_json);
    free(original_json);
    if (!request) return;

    cJSON *cmd_item = cJSON_GetObjectItem(request, "cmd");
    const char *cmd_name = (cmd_item && cJSON_IsString(cmd_item)) ?
                           cmd_item->valuestring : "";
    if (strcmp(cmd_name, CMD_REGISTER) != 0 && strcmp(cmd_name, CMD_LOGIN) != 0) {
        char token[TOKEN_LEN];
        pthread_mutex_lock(&s_token_mutex);
        strncpy(token, s_auth_token, sizeof(token) - 1);
        token[sizeof(token) - 1] = '\0';
        pthread_mutex_unlock(&s_token_mutex);

        if (token[0] != '\0' && !cJSON_GetObjectItem(request, "token")) {
            cJSON_AddStringToObject(request, "token", token);
        }
    }

    char *json_str = cJSON_PrintUnformatted(request);
    cJSON_Delete(request);
    if (!json_str) return;

    size_t len = strlen(json_str);
    char *buf = (char *)malloc(len + 3);
    if (buf) {
        memcpy(buf, json_str, len);
        buf[len]     = '\r';
        buf[len + 1] = '\n';
        buf[len + 2] = '\0';

        send(s_sock_fd, buf, len + 2, 0);
        free(buf);
    }

    free(json_str);
}

void *client_receiver_thread(void *arg) {
    (void)arg;
    char tmp[BUFFER_SIZE];

    while (s_client_running && s_sock_fd >= 0) {
        ssize_t n = recv(s_sock_fd, tmp, sizeof(tmp), 0);
        if (n <= 0) {
            s_link_up = 0;
            if (s_client_running) {
                printf("\n%s[NOTICE] Disconnected from server.%s\n", ANSI_RED, ANSI_RESET);
            }
            break;
        }

        // Đẩy vào Ring Buffer giải mã dòng \r\n
        ring_buffer_write(&s_rx_buf, tmp, (int)n);

        char line[BUFFER_SIZE];
        while (ring_buffer_read_line(&s_rx_buf, line) > 0) {
            cJSON *resp = cJSON_Parse(line);
            if (!resp) {
                printf("\n[RAW RESPONSE] %s\n", line);
                continue;
            }

            // Xử lý bản tin phản hồi (Response Envelope)
            cJSON *status_item = cJSON_GetObjectItem(resp, "status");
            cJSON *msg_item    = cJSON_GetObjectItem(resp, "msg");
            cJSON *event_item  = cJSON_GetObjectItem(resp, "event");

            if (status_item && cJSON_IsNumber(status_item) &&
                status_item->valueint >= 200 && status_item->valueint < 300) {
                cJSON *response_data = cJSON_GetObjectItem(resp, "data");
                cJSON *token_item = response_data ?
                                    cJSON_GetObjectItem(response_data, "token") : NULL;
                if (token_item && cJSON_IsString(token_item) &&
                    strlen(token_item->valuestring) < sizeof(s_auth_token)) {
                    pthread_mutex_lock(&s_token_mutex);
                    strcpy(s_auth_token, token_item->valuestring);
                    pthread_mutex_unlock(&s_token_mutex);
                } else if (msg_item && cJSON_IsString(msg_item) &&
                           strcmp(msg_item->valuestring, "Logged out successfully") == 0) {
                    pthread_mutex_lock(&s_token_mutex);
                    s_auth_token[0] = '\0';
                    pthread_mutex_unlock(&s_token_mutex);
                }
            }

            if (s_on_message) {
                s_on_message(resp);
            } else if (event_item && cJSON_IsString(event_item)) {
                // Sự kiện Push từ Server (Broadcast / Multicast)
                char event_buf[512];
                cJSON *payload = cJSON_GetObjectItem(resp, "payload");
                char *payload_str = payload ? cJSON_PrintUnformatted(payload) : NULL;
                snprintf(event_buf, sizeof(event_buf), "%s[EVENT: %s]%s %s",
                         ANSI_BOLD ANSI_MAGENTA, event_item->valuestring, ANSI_RESET,
                         payload_str ? payload_str : "");
                tui_print_log(event_buf);
                if (payload_str) free(payload_str);
            } else if (status_item && cJSON_IsNumber(status_item)) {
                int status = status_item->valueint;
                const char *msg = (msg_item && cJSON_IsString(msg_item)) ? msg_item->valuestring : "";
                cJSON *response_data = cJSON_GetObjectItem(resp, "data");
                cJSON *token_item = response_data ?
                                    cJSON_GetObjectItem(response_data, "token") : NULL;

                if (status >= 200 && status < 300 &&
                    token_item && cJSON_IsString(token_item) &&
                    strlen(token_item->valuestring) < sizeof(s_auth_token)) {
                    pthread_mutex_lock(&s_token_mutex);
                    strcpy(s_auth_token, token_item->valuestring);
                    pthread_mutex_unlock(&s_token_mutex);
                } else if (status >= 200 && status < 300 &&
                           strcmp(msg, "Logged out successfully") == 0) {
                    pthread_mutex_lock(&s_token_mutex);
                    s_auth_token[0] = '\0';
                    pthread_mutex_unlock(&s_token_mutex);
                }

                char status_buf[512];
                if (status >= 200 && status < 300) {
                    snprintf(status_buf, sizeof(status_buf), "%s[SUCCESS %d]%s %s",
                             ANSI_BOLD ANSI_GREEN, status, ANSI_RESET, msg);
                } else if (status >= 400 && status < 500) {
                    snprintf(status_buf, sizeof(status_buf), "%s[CLIENT ERROR %d]%s %s",
                             ANSI_BOLD ANSI_YELLOW, status, ANSI_RESET, msg);
                } else {
                    snprintf(status_buf, sizeof(status_buf), "%s[SERVER ERROR %d]%s %s",
                             ANSI_BOLD ANSI_RED, status, ANSI_RESET, msg);
                }
                tui_print_log(status_buf);
            }

            cJSON_Delete(resp);
        }
    }

    return NULL;
}
