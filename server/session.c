// =============================================================================
// File   : server/session.c
// Author : TV1 (Hạ tầng mạng & Xác thực)
// Purpose: Thread-safe client session management & UUID token generation
// =============================================================================

#include "session.h"
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <time.h>
#include <pthread.h>
#include <fcntl.h>
#include <unistd.h>
#include <stdint.h>

static ClientSession s_sessions[MAX_CLIENTS];
static pthread_mutex_t s_session_mutex = PTHREAD_MUTEX_INITIALIZER;

void session_manager_init(void) {
    pthread_mutex_lock(&s_session_mutex);

    for (int i = 0; i < MAX_CLIENTS; i++) {
        s_sessions[i].socket_fd = -1;
        s_sessions[i].username[0] = '\0';
        s_sessions[i].token[0] = '\0';
        s_sessions[i].client_ip[0] = '\0';
        s_sessions[i].role = ROLE_MEMBER;
        s_sessions[i].state = STATE_UNAUTHENTICATED;
        s_sessions[i].lobby_id = -1;
        s_sessions[i].team_id = -1;
        ring_buffer_init(&s_sessions[i].rx_buf);
    }

    pthread_mutex_unlock(&s_session_mutex);
}

ClientSession *session_create(int socket_fd, const char *client_ip) {
    if (socket_fd < 0) return NULL;

    pthread_mutex_lock(&s_session_mutex);

    for (int i = 0; i < MAX_CLIENTS; i++) {
        if (s_sessions[i].socket_fd == -1) {
            s_sessions[i].socket_fd = socket_fd;
            s_sessions[i].username[0] = '\0';
            s_sessions[i].token[0] = '\0';
            s_sessions[i].role = ROLE_MEMBER;
            s_sessions[i].state = STATE_UNAUTHENTICATED;
            s_sessions[i].lobby_id = -1;
            s_sessions[i].team_id = -1;

            if (client_ip && strlen(client_ip) > 0) {
                strncpy(s_sessions[i].client_ip, client_ip, sizeof(s_sessions[i].client_ip) - 1);
                s_sessions[i].client_ip[sizeof(s_sessions[i].client_ip) - 1] = '\0';
            } else {
                strncpy(s_sessions[i].client_ip, "127.0.0.1", sizeof(s_sessions[i].client_ip) - 1);
            }

            ring_buffer_init(&s_sessions[i].rx_buf);

            ClientSession *ret = &s_sessions[i];
            pthread_mutex_unlock(&s_session_mutex);
            return ret;
        }
    }

    pthread_mutex_unlock(&s_session_mutex);
    return NULL; // Hết slot kết nối (đạt ngưỡng MAX_CLIENTS)
}

ClientSession *session_find_by_token(const char *token) {
    if (!token || strlen(token) == 0) return NULL;

    pthread_mutex_lock(&s_session_mutex);

    for (int i = 0; i < MAX_CLIENTS; i++) {
        if (s_sessions[i].socket_fd != -1 &&
            s_sessions[i].state != STATE_UNAUTHENTICATED &&
            strcmp(s_sessions[i].token, token) == 0) {

            ClientSession *ret = &s_sessions[i];
            pthread_mutex_unlock(&s_session_mutex);
            return ret;
        }
    }

    pthread_mutex_unlock(&s_session_mutex);
    return NULL;
}

ClientSession *session_find_by_username(const char *username) {
    if (!username || strlen(username) == 0) return NULL;

    pthread_mutex_lock(&s_session_mutex);

    for (int i = 0; i < MAX_CLIENTS; i++) {
        if (s_sessions[i].socket_fd != -1 &&
            s_sessions[i].state != STATE_UNAUTHENTICATED &&
            strcmp(s_sessions[i].username, username) == 0) {

            ClientSession *ret = &s_sessions[i];
            pthread_mutex_unlock(&s_session_mutex);
            return ret;
        }
    }

    pthread_mutex_unlock(&s_session_mutex);
    return NULL;
}

ClientSession *session_find_by_fd(int fd) {
    if (fd < 0) return NULL;

    pthread_mutex_lock(&s_session_mutex);

    for (int i = 0; i < MAX_CLIENTS; i++) {
        if (s_sessions[i].socket_fd == fd) {
            ClientSession *ret = &s_sessions[i];
            pthread_mutex_unlock(&s_session_mutex);
            return ret;
        }
    }

    pthread_mutex_unlock(&s_session_mutex);
    return NULL;
}

void session_destroy(int socket_fd) {
    if (socket_fd < 0) return;

    pthread_mutex_lock(&s_session_mutex);

    for (int i = 0; i < MAX_CLIENTS; i++) {
        if (s_sessions[i].socket_fd == socket_fd) {
            s_sessions[i].socket_fd = -1;
            s_sessions[i].username[0] = '\0';
            s_sessions[i].token[0] = '\0';
            s_sessions[i].client_ip[0] = '\0';
            s_sessions[i].state = STATE_UNAUTHENTICATED;
            s_sessions[i].role = ROLE_MEMBER;
            s_sessions[i].lobby_id = -1;
            s_sessions[i].team_id = -1;
            ring_buffer_init(&s_sessions[i].rx_buf);
            break;
        }
    }

    pthread_mutex_unlock(&s_session_mutex);
}

void session_list_all(ClientSession **out, int *count) {
    if (!out || !count) return;

    pthread_mutex_lock(&s_session_mutex);

    int c = 0;
    for (int i = 0; i < MAX_CLIENTS; i++) {
        if (s_sessions[i].socket_fd != -1) {
            out[c++] = &s_sessions[i];
        }
    }
    *count = c;

    pthread_mutex_unlock(&s_session_mutex);
}

void session_generate_token(char out_token[TOKEN_LEN]) {
    uint8_t bytes[16];
    int fd = open("/dev/urandom", O_RDONLY);
    int read_ok = 0;

    if (fd >= 0) {
        if (read(fd, bytes, sizeof(bytes)) == (ssize_t)sizeof(bytes)) {
            read_ok = 1;
        }
        close(fd);
    }

    // Dự phòng fallback nếu không mở được /dev/urandom
    if (!read_ok) {
        srand((unsigned int)(time(NULL) ^ (uintptr_t)&out_token));
        for (int i = 0; i < 16; i++) {
            bytes[i] = (uint8_t)(rand() % 256);
        }
    }

    // Thiết lập các bit chuẩn UUID v4:
    bytes[6] = (bytes[6] & 0x0f) | 0x40; // Version 4 (0100)
    bytes[8] = (bytes[8] & 0x3f) | 0x80; // Variant 10xxxxxx

    snprintf(out_token, TOKEN_LEN,
             "%02x%02x%02x%02x-%02x%02x-%02x%02x-%02x%02x-%02x%02x%02x%02x%02x%02x",
             bytes[0], bytes[1], bytes[2], bytes[3],
             bytes[4], bytes[5],
             bytes[6], bytes[7],
             bytes[8], bytes[9],
             bytes[10], bytes[11], bytes[12], bytes[13], bytes[14], bytes[15]);
}
