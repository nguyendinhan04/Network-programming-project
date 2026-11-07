// =============================================================================
// File   : server/net_helpers.c
// Author : TV1 (Hạ tầng mạng)
// Purpose: Implementation stubs for JSON send helpers
// =============================================================================

#include "net_helpers.h"
#include "../common/cJSON.h"
#include <string.h>
#include <unistd.h>

void send_json(int socket_fd, cJSON *json) {
    // TODO: implement
    // 1. cJSON_PrintUnformatted(json) -> str
    // 2. append "\r\n"
    // 3. send(socket_fd, str, len, 0)
    // 4. free str
    (void)socket_fd; (void)json;
}

void send_response(ClientSession *session, int status,
                   const char *msg, cJSON *data) {
    // TODO: implement
    (void)session; (void)status; (void)msg; (void)data;
}

void send_to_user(const char *username, const char *event, cJSON *payload) {
    // TODO: implement
    (void)username; (void)event; (void)payload;
}

void broadcast_to_team(int team_id, const char *event, cJSON *payload) {
    // TODO: implement
    (void)team_id; (void)event; (void)payload;
}

void broadcast_all(const char *event, cJSON *payload) {
    // TODO: implement
    (void)event; (void)payload;
}
