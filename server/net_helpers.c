// =============================================================================
// File   : server/net_helpers.c
// Author : TV1 (Hạ tầng mạng)
// Purpose: JSON serialization & network transmission helpers
// =============================================================================

#include "net_helpers.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

void send_json(int socket_fd, cJSON *json) {
    if (socket_fd < 0 || !json) return;

    char *str = cJSON_PrintUnformatted(json);
    if (!str) return;

    size_t len = strlen(str);
    char *buf = (char *)malloc(len + 3);
    if (buf) {
        memcpy(buf, str, len);
        buf[len]     = '\r';
        buf[len + 1] = '\n';
        buf[len + 2] = '\0';

        // Gửi qua socket TCP kèm delimiter \r\n
        send(socket_fd, buf, len + 2, 0);
        free(buf);
    }

    free(str);
}

static void send_envelope(ClientSession *session, int status, const char *error,
                          const char *msg, cJSON *data) {
    if (!session || session->socket_fd < 0) {
        if (data) cJSON_Delete(data);
        return;
    }

    cJSON *resp = cJSON_CreateObject();
    cJSON_AddNumberToObject(resp, "status", status);
    if (error && error[0]) {
        cJSON_AddStringToObject(resp, "error", error);
    }
    cJSON_AddStringToObject(resp, "msg", msg ? msg : "");
    if (data) {
        cJSON_AddItemToObject(resp, "data", data);
    }

    send_json(session->socket_fd, resp);
    cJSON_Delete(resp);
}

void send_response(ClientSession *session, int status,
                   const char *msg, cJSON *data) {
    send_envelope(session, status, NULL, msg, data);
}

void send_error(ClientSession *session, int status, const char *error,
                const char *msg, cJSON *data) {
    send_envelope(session, status, error, msg, data);
}

void send_to_user(const char *username, const char *event, cJSON *payload) {
    if (!username || !event) {
        if (payload) cJSON_Delete(payload);
        return;
    }

    ClientSession *target = session_find_by_username(username);
    if (!target || target->socket_fd < 0) {
        if (payload) cJSON_Delete(payload);
        return;
    }

    cJSON *msg = cJSON_CreateObject();
    cJSON_AddStringToObject(msg, "event", event);
    if (payload) {
        cJSON_AddItemToObject(msg, "payload", payload);
    }

    send_json(target->socket_fd, msg);
    cJSON_Delete(msg);
}

void broadcast_to_team(int team_id, const char *event, cJSON *payload) {
    if (team_id < 0 || !event) {
        if (payload) cJSON_Delete(payload);
        return;
    }

    ClientSession *all[MAX_CLIENTS];
    int count = 0;
    session_list_all(all, &count);

    cJSON *msg = cJSON_CreateObject();
    cJSON_AddStringToObject(msg, "event", event);
    if (payload) {
        cJSON_AddItemToObject(msg, "payload", payload);
    }

    char *json_str = cJSON_PrintUnformatted(msg);
    cJSON_Delete(msg);

    if (!json_str) return;

    size_t len = strlen(json_str);
    char *buf = (char *)malloc(len + 3);
    if (buf) {
        memcpy(buf, json_str, len);
        buf[len]     = '\r';
        buf[len + 1] = '\n';
        buf[len + 2] = '\0';

        for (int i = 0; i < count; i++) {
            if (all[i]->team_id == team_id && all[i]->socket_fd >= 0) {
                send(all[i]->socket_fd, buf, len + 2, 0);
            }
        }
        free(buf);
    }

    free(json_str);
}

void broadcast_to_lobby(int lobby_id, const char *event, cJSON *payload) {
    if (lobby_id < 0 || !event) {
        if (payload) cJSON_Delete(payload);
        return;
    }

    ClientSession *all[MAX_CLIENTS];
    int count = 0;
    session_list_all(all, &count);

    cJSON *msg = cJSON_CreateObject();
    cJSON_AddStringToObject(msg, "event", event);
    if (payload) cJSON_AddItemToObject(msg, "payload", payload);

    char *json_str = cJSON_PrintUnformatted(msg);
    cJSON_Delete(msg);
    if (!json_str) return;

    size_t len = strlen(json_str);
    char *buf = (char *)malloc(len + 3);
    if (buf) {
        memcpy(buf, json_str, len);
        buf[len] = '\r';
        buf[len + 1] = '\n';
        buf[len + 2] = '\0';

        for (int i = 0; i < count; ++i) {
            if (all[i]->lobby_id == lobby_id && all[i]->socket_fd >= 0) {
                send(all[i]->socket_fd, buf, len + 2, 0);
            }
        }
        free(buf);
    }
    free(json_str);
}

void broadcast_all(const char *event, cJSON *payload) {
    if (!event) {
        if (payload) cJSON_Delete(payload);
        return;
    }

    ClientSession *all[MAX_CLIENTS];
    int count = 0;
    session_list_all(all, &count);

    cJSON *msg = cJSON_CreateObject();
    cJSON_AddStringToObject(msg, "event", event);
    if (payload) {
        cJSON_AddItemToObject(msg, "payload", payload);
    }

    char *json_str = cJSON_PrintUnformatted(msg);
    cJSON_Delete(msg);

    if (!json_str) return;

    size_t len = strlen(json_str);
    char *buf = (char *)malloc(len + 3);
    if (buf) {
        memcpy(buf, json_str, len);
        buf[len]     = '\r';
        buf[len + 1] = '\n';
        buf[len + 2] = '\0';

        for (int i = 0; i < count; i++) {
            if (all[i]->state != STATE_UNAUTHENTICATED && all[i]->socket_fd >= 0) {
                send(all[i]->socket_fd, buf, len + 2, 0);
            }
        }
        free(buf);
    }

    free(json_str);
}
