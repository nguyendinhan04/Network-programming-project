// =============================================================================
// File   : client/ui/view.c
// Purpose: Mutex-backed client snapshot. Auth replies are applied. Game and
//          lobby payloads are not, until the handlers that produce them exist.
// =============================================================================

#include "view.h"
#include <pthread.h>
#include <stdio.h>
#include <string.h>

static ClientView       g_view;
static char             g_pending[32];
static pthread_mutex_t  g_mu = PTHREAD_MUTEX_INITIALIZER;

static void toast_locked(const char *msg, int kind) {
    if (!msg) msg = "";
    snprintf(g_view.toast, sizeof(g_view.toast), "%s", msg);
    g_view.toast_kind = kind;
}

static void note_unwired_event(const char *name) {
    /*
     * TODO(ui-wire): apply the payload, then stop using this toast.
     *   GAME_STARTED  -> SCREEN_GAME, store the clock and the 3 castles
     *   RESOURCE_TICK -> teams[] and the local wood/stone/iron/gold
     *   MINE_UPDATE   -> mines[site_id - 1], mines_known = 1
     *   MATCH_RESULT  -> final standings, then a result state
     *   CASTLE_OCCUPIED, TEAM_UPDATE, TEAM_INVITE, JOIN_REQUEST
     * Field names are already fixed in API.md. Do not invent new ones.
     */
    char line[96];
    snprintf(line, sizeof(line), "NOT WIRED: event %s", name ? name : "?");
    toast_locked(line, TOAST_UNWIRED);
}

void view_init(void) {
    pthread_mutex_lock(&g_mu);
    memset(&g_view, 0, sizeof(g_view));
    g_view.screen = SCREEN_LOGIN;
    g_view.my_team_id = -1;
    for (int i = 0; i < MINE_COUNT; i++) {
        g_view.mines[i].site_id = i + 1;
    }
    for (int i = 0; i < CASTLE_COUNT; i++) {
        g_view.castles[i].castle_id = i + 1;
        g_view.castles[i].owner_team_id = -1;
    }
    g_pending[0] = '\0';
    pthread_mutex_unlock(&g_mu);
}

void view_copy(ClientView *out) {
    if (!out) return;
    pthread_mutex_lock(&g_mu);
    *out = g_view;
    pthread_mutex_unlock(&g_mu);
}

void view_set_toast(const char *msg, int kind) {
    pthread_mutex_lock(&g_mu);
    toast_locked(msg, kind);
    pthread_mutex_unlock(&g_mu);
}

void view_set_screen(ScreenId screen) {
    pthread_mutex_lock(&g_mu);
    g_view.screen = screen;
    pthread_mutex_unlock(&g_mu);
}

void view_set_link(int up) {
    pthread_mutex_lock(&g_mu);
    g_view.link_up = up ? 1 : 0;
    pthread_mutex_unlock(&g_mu);
}

void view_observe_link(int up) {
    pthread_mutex_lock(&g_mu);
    if (g_view.link_up && !up) {
        g_view.link_up = 0;
        g_pending[0] = '\0';
        g_view.pending[0] = '\0';
        toast_locked("Disconnected from server.", TOAST_ERROR);
    }
    pthread_mutex_unlock(&g_mu);
}

void view_leave_local(void) {
    pthread_mutex_lock(&g_mu);
    g_view.logged_in = 0;
    g_view.username[0] = '\0';
    g_view.screen = SCREEN_LOGIN;
    g_pending[0] = '\0';
    g_view.pending[0] = '\0';
    g_view.toast[0] = '\0';
    pthread_mutex_unlock(&g_mu);
}

int view_begin_command(const char *cmd) {
    int ok = 0;
    pthread_mutex_lock(&g_mu);
    if (g_pending[0] == '\0' && cmd && cmd[0]) {
        snprintf(g_pending, sizeof(g_pending), "%s", cmd);
        snprintf(g_view.pending, sizeof(g_view.pending), "%s", cmd);
        ok = 1;
    }
    pthread_mutex_unlock(&g_mu);
    return ok;
}

void view_end_command(void) {
    pthread_mutex_lock(&g_mu);
    g_pending[0] = '\0';
    g_view.pending[0] = '\0';
    pthread_mutex_unlock(&g_mu);
}

static void clear_pending_locked(void) {
    g_pending[0] = '\0';
    g_view.pending[0] = '\0';
}

void view_on_message(cJSON *msg) {
    if (!msg) return;

    pthread_mutex_lock(&g_mu);

    cJSON *event_item = cJSON_GetObjectItem(msg, "event");
    if (event_item && cJSON_IsString(event_item)) {
        note_unwired_event(event_item->valuestring);
        pthread_mutex_unlock(&g_mu);
        return;
    }

    cJSON *status_item = cJSON_GetObjectItem(msg, "status");
    cJSON *msg_item = cJSON_GetObjectItem(msg, "msg");
    int code = (status_item && cJSON_IsNumber(status_item)) ? status_item->valueint : 0;
    const char *text = (msg_item && cJSON_IsString(msg_item)) ? msg_item->valuestring : "";
    int ok = (code >= 200 && code < 300);

    if (strcmp(g_pending, CMD_LOGIN) == 0 && code == STATUS_OK) {
        cJSON *data = cJSON_GetObjectItem(msg, "data");
        cJSON *user = data ? cJSON_GetObjectItem(data, "username") : NULL;
        if (user && cJSON_IsString(user)) {
            snprintf(g_view.username, sizeof(g_view.username), "%s", user->valuestring);
        }
        g_view.logged_in = 1;
        g_view.screen = SCREEN_LOBBY;
        toast_locked(text[0] ? text : "Logged in.", TOAST_INFO);
        clear_pending_locked();
        pthread_mutex_unlock(&g_mu);
        return;
    }

    if (strcmp(g_pending, CMD_LOGOUT) == 0 && code == STATUS_OK) {
        g_view.logged_in = 0;
        g_view.username[0] = '\0';
        g_view.screen = SCREEN_LOGIN;
        toast_locked(text[0] ? text : "Logged out.", TOAST_INFO);
        clear_pending_locked();
        pthread_mutex_unlock(&g_mu);
        return;
    }

    /*
     * REGISTER stays on the login screen and shows the server text.
     * TODO(ui-wire): when a gameplay command is actually sent, branch on
     * g_pending here (GET_RESOURCES, BUY_ITEM, GET_QUESTION, SUBMIT_ANSWER)
     * and fill the *_known fields. The JSON shape is already in API.md.
     */
    toast_locked(text[0] ? text : "Empty response.", ok ? TOAST_INFO : TOAST_ERROR);
    clear_pending_locked();
    pthread_mutex_unlock(&g_mu);
}
