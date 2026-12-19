// =============================================================================
// File   : client/ui/view.c
// Purpose: Mutex-backed client snapshot. The receiver thread applies lobby
//          messages and in-game economy replies and events. It never draws.
// =============================================================================

#include "view.h"
#include "../../common/member4_radar.h"
#include <limits.h>
#include <pthread.h>
#include <stdbool.h>
#include <stdio.h>
#include <string.h>

static ClientView       g_view;
static char             g_pending[32];
static int              g_refresh_teams_after_join;
static pthread_mutex_t  g_mu = PTHREAD_MUTEX_INITIALIZER;

static void toast_locked(const char *msg, int kind) {
    if (!msg) msg = "";
    snprintf(g_view.toast, sizeof(g_view.toast), "%s", msg);
    g_view.toast_kind = kind;
}

static void note_unwired_event(const char *name) {
    char line[96];
    snprintf(line, sizeof(line), "NOT WIRED: event %s", name ? name : "?");
    toast_locked(line, TOAST_UNWIRED);
}

static int json_int(const cJSON *object, const char *key, int fallback) {
    cJSON *item = cJSON_GetObjectItem(object, key);
    return cJSON_IsNumber(item) ? item->valueint : fallback;
}

static const char *json_string(const cJSON *object, const char *key) {
    cJSON *item = cJSON_GetObjectItem(object, key);
    return cJSON_IsString(item) && item->valuestring ? item->valuestring : "";
}

static void clear_my_team_locked(void) {
    g_view.my_team_id = -1;
    g_view.my_team_ready = 0;
    g_view.my_team_leader = 0;
}

static void reset_team_state_locked(void) {
    clear_my_team_locked();
    g_view.selected_team_id = -1;
    g_view.team_count = 0;
    g_view.teams_known = 0;
    g_view.incoming_request_id = 0;
    g_view.incoming_requester[0] = '\0';
    g_view.incoming_invite_id = 0;
    g_view.incoming_inviter[0] = '\0';
}

static const char *ITEM_NAMES[ITEM_COUNT] = {
    "fence", "wood_wall", "stone_wall", "legend_wall",
    "ballista", "catapult", "cannon"
};

static int item_index(const char *name) {
    if (!name) return -1;
    for (int i = 0; i < ITEM_COUNT; i++) {
        if (strcmp(name, ITEM_NAMES[i]) == 0) return i;
    }
    return -1;
}

static void clear_question_locked(void) {
    g_view.question_known = 0;
    g_view.question_site = 0;
    g_view.question_castle = 0;
    g_view.question_count = 0;
    g_view.question_id[0] = '\0';
    g_view.question_prompt[0] = '\0';
}

static void reset_match_state_locked(void) {
    g_view.wood = 0;
    g_view.stone = 0;
    g_view.iron = 0;
    g_view.gold = 0;
    g_view.resources_known = 0;
    g_view.delta_wood = 0;
    g_view.delta_stone = 0;
    g_view.delta_iron = 0;
    g_view.delta_gold = 0;
    g_view.delta_known = 0;
    g_view.standing_count = 0;
    g_view.standings_known = 0;
    g_view.match_over = 0;
    g_view.match_start = 0;
    g_view.match_clock_known = 0;
    g_view.match_elapsed_frozen = 0;
    g_view.match_elapsed_sec = 0;
    memset(g_view.stock, 0, sizeof(g_view.stock));
    g_view.stock_known = 0;
    g_view.mines_known = 0;
    for (int i = 0; i < MINE_COUNT; i++) {
        memset(&g_view.mines[i], 0, sizeof(g_view.mines[i]));
        g_view.mines[i].site_id = i + 1;
    }
    memset(g_view.castles, 0, sizeof(g_view.castles));
    clear_question_locked();
}

static int current_castle_question(const CastleView *castle, const char *question_id) {
    char expected[MEMBER4_QUESTION_ID_CAPACITY];
    member4_question_id(expected, castle->castle_id, castle->revision);
    return castle->question_open && castle->owner_team_id != g_view.my_team_id &&
           strcmp(question_id, expected) == 0;
}

static bool apply_castle_locked(const cJSON *data) {
    int id = json_int(data, "castle_id", 0);
    double revision = cJSON_GetNumberValue(cJSON_GetObjectItem(data, "revision"));
    const cJSON *layers = cJSON_GetObjectItem(data, "def_layers");
    int count = cJSON_GetArraySize(layers);
    if (id < 1 || id > CASTLE_COUNT || !(revision >= 1 && revision <= MEMBER4_MAX_REVISION) ||
        !cJSON_IsArray(layers) || count > MAX_DEF_LAYERS) return false;

    CastleView *castle = &g_view.castles[id - 1];
    if (revision < (double)castle->revision) return false;
    *castle = (CastleView){
        .castle_id = id,
        .owner_team_id = json_int(data, "owner_team_id", -1),
        .def_total = json_int(data, "def_total", 0),
        .revision = (uint64_t)revision,
        .question_open = cJSON_IsTrue(cJSON_GetObjectItem(data, "question_open")),
        .layer_count = count
    };
    snprintf(castle->owner_name, sizeof(castle->owner_name), "%s", json_string(data, "owner_name"));
    for (int i = 0; i < count; i++) {
        const cJSON *layer = cJSON_GetArrayItem(layers, i);
        snprintf(castle->layers[i].item, sizeof(castle->layers[i].item), "%s", json_string(layer, "item"));
        castle->layers[i].defense = json_int(layer, "def", 0);
    }
    if (g_view.question_castle == id && !current_castle_question(castle, g_view.question_id)) {
        clear_question_locked();
    }
    return true;
}

static void apply_castle_mutation_locked(const cJSON *data) {
    apply_castle_locked(cJSON_GetObjectItem(data, "castle"));
    int item = item_index(json_string(data, "item"));
    int remaining = json_int(data, "stock_remaining", -1);
    if (item >= 0 && remaining >= 0) g_view.stock[item] = remaining;
}

static void note_match_start_locked(const cJSON *payload) {
    cJSON *start = payload ? cJSON_GetObjectItem(payload, "start_time") : NULL;
    if (!cJSON_IsNumber(start)) return;
    g_view.match_start = (time_t)start->valuedouble;
    g_view.match_clock_known = g_view.match_start > 0;
    g_view.match_elapsed_frozen = 0;
}

static void reset_lobby_state_locked(void) {
    g_refresh_teams_after_join = 0;
    g_view.my_lobby_id = -1;
    g_view.my_lobby_name[0] = '\0';
    g_view.lobby_owner[0] = '\0';
    g_view.lobby_is_running = 0;
    g_view.selected_lobby_id = -1;
    g_view.lobby_count = 0;
    g_view.lobbies_known = 0;
    g_view.lobby_page_offset = 0;
    g_view.lobby_page_limit = 0;
    g_view.lobby_total = 0;
    g_view.lobby_page_has_more = 0;
    reset_team_state_locked();
    reset_match_state_locked();
}

static void update_lobby_page_has_more_locked(void) {
    if (!g_view.lobbies_known) return;
    int page_count = g_view.lobby_count;
    if (g_view.lobby_page_limit > 0 && page_count > g_view.lobby_page_limit) {
        page_count = g_view.lobby_page_limit;
    }
    g_view.lobby_page_has_more =
        page_count < g_view.lobby_total &&
        g_view.lobby_page_offset < g_view.lobby_total - page_count;
}

static void sync_my_resources_locked(void) {
    if (g_view.my_team_id < 0) return;
    for (int i = 0; i < g_view.standing_count; i++) {
        StandingRow *row = &g_view.standings[i];
        if (row->team_id != g_view.my_team_id) continue;
        g_view.wood = row->wood;
        g_view.stone = row->stone;
        g_view.iron = row->iron;
        g_view.gold = row->gold;
        g_view.delta_wood = row->delta_wood;
        g_view.delta_stone = row->delta_stone;
        g_view.delta_iron = row->delta_iron;
        g_view.delta_gold = row->delta_gold;
        g_view.resources_known = 1;
        return;
    }
}

static StandingRow *find_standing_locked(int team_id) {
    for (int i = 0; i < g_view.standing_count; i++) {
        if (g_view.standings[i].team_id == team_id) return &g_view.standings[i];
    }
    return NULL;
}

static void read_totals_locked(StandingRow *row, const cJSON *item) {
    if (cJSON_GetObjectItem(item, "wood")) row->wood = json_int(item, "wood", 0);
    if (cJSON_GetObjectItem(item, "stone")) row->stone = json_int(item, "stone", 0);
    if (cJSON_GetObjectItem(item, "iron")) row->iron = json_int(item, "iron", 0);
    if (cJSON_GetObjectItem(item, "gold")) row->gold = json_int(item, "gold", 0);
}

static void read_delta_locked(StandingRow *row, const cJSON *delta) {
    row->delta_wood = json_int(delta, "wood", 0);
    row->delta_stone = json_int(delta, "stone", 0);
    row->delta_iron = json_int(delta, "iron", 0);
    row->delta_gold = json_int(delta, "gold", 0);
}

static void apply_mine_object_locked(const cJSON *obj) {
    if (!obj) return;
    int site = json_int(obj, "site_id", 0);
    if (site < 1 || site > MINE_COUNT) return;
    MineView *mine = &g_view.mines[site - 1];
    mine->site_id = site;
    const char *state = json_string(obj, "state");
    if (state[0]) snprintf(mine->state, sizeof(mine->state), "%s", state);
    snprintf(mine->miner, sizeof(mine->miner), "%s", json_string(obj, "miner"));
    cJSON *resource = cJSON_GetObjectItem(obj, "resource");
    if (cJSON_IsString(resource) && resource->valuestring) {
        snprintf(mine->resource, sizeof(mine->resource), "%s", resource->valuestring);
    } else {
        mine->resource[0] = '\0';
    }
    cJSON *unlock = cJSON_GetObjectItem(obj, "unlock_at");
    if (cJSON_IsNumber(unlock)) mine->unlock_at = (time_t)unlock->valuedouble;
}

static void apply_resources_snapshot_locked(const cJSON *data) {
    if (!data) return;
    cJSON *teams = cJSON_GetObjectItem(data, "teams");
    if (cJSON_IsArray(teams)) {
        g_view.standing_count = 0;
        int count = cJSON_GetArraySize(teams);
        for (int i = 0; i < count && g_view.standing_count < MAX_TEAMS; i++) {
            cJSON *item = cJSON_GetArrayItem(teams, i);
            int team_id = json_int(item, "team_id", -1);
            if (team_id < 0) continue;
            StandingRow *row = &g_view.standings[g_view.standing_count++];
            memset(row, 0, sizeof(*row));
            row->team_id = team_id;
            snprintf(row->team_name, sizeof(row->team_name), "%s",
                     json_string(item, "team_name"));
            read_totals_locked(row, item);
        }
        g_view.standings_known = 1;
        g_view.delta_known = 0;
        sync_my_resources_locked();
    }

    cJSON *stock = cJSON_GetObjectItem(data, "my_stock");
    if (cJSON_IsObject(stock)) {
        for (int i = 0; i < ITEM_COUNT; i++) {
            cJSON *count = cJSON_GetObjectItem(stock, ITEM_NAMES[i]);
            if (cJSON_IsNumber(count)) g_view.stock[i] = count->valueint;
        }
        g_view.stock_known = 1;
    }

    cJSON *mines = cJSON_GetObjectItem(data, "my_mines");
    if (cJSON_IsArray(mines)) {
        int count = cJSON_GetArraySize(mines);
        for (int i = 0; i < count; i++) {
            apply_mine_object_locked(cJSON_GetArrayItem(mines, i));
        }
        g_view.mines_known = 1;
    }
}

static void apply_tick_locked(const cJSON *payload) {
    cJSON *teams = payload ? cJSON_GetObjectItem(payload, "teams") : NULL;
    if (!cJSON_IsArray(teams)) return;
    for (int i = 0; i < g_view.standing_count; i++) {
        g_view.standings[i].delta_wood = 0;
        g_view.standings[i].delta_stone = 0;
        g_view.standings[i].delta_iron = 0;
        g_view.standings[i].delta_gold = 0;
    }
    int count = cJSON_GetArraySize(teams);
    for (int i = 0; i < count; i++) {
        cJSON *item = cJSON_GetArrayItem(teams, i);
        int team_id = json_int(item, "team_id", -1);
        if (team_id < 0) continue;
        StandingRow *row = find_standing_locked(team_id);
        if (!row && g_view.standing_count < MAX_TEAMS) {
            row = &g_view.standings[g_view.standing_count++];
            memset(row, 0, sizeof(*row));
            row->team_id = team_id;
        }
        if (!row) continue;
        const char *name = json_string(item, "team_name");
        if (name[0]) snprintf(row->team_name, sizeof(row->team_name), "%s", name);
        read_totals_locked(row, item);
        cJSON *delta = cJSON_GetObjectItem(item, "delta");
        if (cJSON_IsObject(delta)) read_delta_locked(row, delta);
    }
    g_view.standings_known = 1;
    g_view.delta_known = 1;
    sync_my_resources_locked();
    if (!g_view.match_clock_known) note_match_start_locked(payload);
    if (!g_view.match_clock_known) {
        cJSON *elapsed = cJSON_GetObjectItem(payload, "elapsed_sec");
        cJSON *server_time = cJSON_GetObjectItem(payload, "server_time");
        if (cJSON_IsNumber(elapsed) && cJSON_IsNumber(server_time)) {
            g_view.match_start = (time_t)server_time->valuedouble -
                                 (time_t)elapsed->valuedouble;
            g_view.match_clock_known = g_view.match_start > 0;
        }
    }
}

static void apply_match_result_locked(const cJSON *payload) {
    cJSON *rankings = payload ? cJSON_GetObjectItem(payload, "rankings") : NULL;
    if (!cJSON_IsArray(rankings)) return;
    g_view.standing_count = 0;
    int count = cJSON_GetArraySize(rankings);
    for (int i = 0; i < count && g_view.standing_count < MAX_TEAMS; i++) {
        cJSON *item = cJSON_GetArrayItem(rankings, i);
        int team_id = json_int(item, "team_id", -1);
        if (team_id < 0) continue;
        StandingRow *row = &g_view.standings[g_view.standing_count++];
        memset(row, 0, sizeof(*row));
        row->rank = json_int(item, "rank", 0);
        row->team_id = team_id;
        snprintf(row->team_name, sizeof(row->team_name), "%s",
                 json_string(item, "team_name"));
        read_totals_locked(row, item);
    }
    g_view.standings_known = 1;
    g_view.delta_known = 0;
    g_view.match_over = 1;
    g_view.lobby_is_running = 0;
    g_view.screen = SCREEN_GAME;
    if (g_view.match_clock_known && g_view.match_start > 0 &&
        !g_view.match_elapsed_frozen) {
        long elapsed = (long)(time(NULL) - g_view.match_start);
        if (elapsed < 0) elapsed = 0;
        g_view.match_elapsed_sec = elapsed;
        g_view.match_elapsed_frozen = 1;
    }
    sync_my_resources_locked();
}

static void apply_question_locked(const cJSON *data) {
    if (!data) return;
    int castle = 0;
    if (strcmp(json_string(data, "scope"), MEMBER4_CASTLE_SCOPE) == 0) {
        castle = json_int(data, "castle_id", 0);
        if (castle < 1 || castle > CASTLE_COUNT) return;
        const CastleView *snapshot = &g_view.castles[castle - 1];
        if (snapshot->revision && !current_castle_question(snapshot, json_string(data, "question_id"))) return;
    }
    g_view.question_site = castle ? 0 : json_int(data, "site_id", 0);
    g_view.question_castle = castle;
    snprintf(g_view.question_id, sizeof(g_view.question_id), "%s",
             json_string(data, "question_id"));
    snprintf(g_view.question_prompt, sizeof(g_view.question_prompt), "%s",
             json_string(data, "prompt"));
    g_view.question_count = 0;
    cJSON *choices = cJSON_GetObjectItem(data, "choices");
    if (cJSON_IsArray(choices)) {
        int count = cJSON_GetArraySize(choices);
        if (count > 4) count = 4;
        for (int i = 0; i < count; i++) {
            cJSON *choice = cJSON_GetArrayItem(choices, i);
            const char *text = (cJSON_IsString(choice) && choice->valuestring)
                                   ? choice->valuestring : "";
            snprintf(g_view.question_choices[i], sizeof(g_view.question_choices[i]),
                     "%s", text);
        }
        g_view.question_count = count;
    }
    g_view.question_known = g_view.question_id[0] != '\0';
}

static void apply_answer_locked(const cJSON *data) {
    if (!data) return;
    /* Castle replies use a boolean and keep the same question on a wrong answer. */
    const cJSON *captured = cJSON_GetObjectItem(data, "captured");
    if (cJSON_IsBool(captured)) {
        if (cJSON_IsTrue(captured)) apply_castle_locked(cJSON_GetObjectItem(data, "castle"));
        return;
    }
    int site = json_int(data, "site_id", 0);
    if (site >= 1 && site <= MINE_COUNT) {
        MineView *mine = &g_view.mines[site - 1];
        mine->site_id = site;
        if (json_int(data, "correct", 0)) {
            snprintf(mine->state, sizeof(mine->state), "active");
            snprintf(mine->resource, sizeof(mine->resource), "%s",
                     json_string(data, "resource"));
            snprintf(mine->miner, sizeof(mine->miner), "%s", g_view.username);
            mine->unlock_at = 0;
        } else {
            snprintf(mine->state, sizeof(mine->state), "locked");
            mine->resource[0] = '\0';
            mine->miner[0] = '\0';
            cJSON *unlock = cJSON_GetObjectItem(data, "unlock_at");
            if (cJSON_IsNumber(unlock)) mine->unlock_at = (time_t)unlock->valuedouble;
        }
        g_view.mines_known = 1;
    }
    clear_question_locked();
}

static void apply_purchase_locked(const cJSON *data) {
    if (!data) return;
    int index = item_index(json_string(data, "item"));
    if (index >= 0 && cJSON_IsNumber(cJSON_GetObjectItem(data, "stock"))) {
        g_view.stock[index] = json_int(data, "stock", 0);
        g_view.stock_known = 1;
    }
    cJSON *resources = cJSON_GetObjectItem(data, "resources");
    if (!cJSON_IsObject(resources)) return;
    g_view.wood = json_int(resources, "wood", g_view.wood);
    g_view.stone = json_int(resources, "stone", g_view.stone);
    g_view.iron = json_int(resources, "iron", g_view.iron);
    g_view.gold = json_int(resources, "gold", g_view.gold);
    g_view.resources_known = 1;
    g_view.delta_known = 0;
    StandingRow *row = find_standing_locked(g_view.my_team_id);
    if (!row) return;
    row->wood = g_view.wood;
    row->stone = g_view.stone;
    row->iron = g_view.iron;
    row->gold = g_view.gold;
}

/* TEAM_STOCK: shared team inventory and resources, pushed to every teammate. */
static void apply_team_stock_locked(const cJSON *data) {
    if (!data || json_int(data, "team_id", -1) != g_view.my_team_id) return;
    cJSON *stock = cJSON_GetObjectItem(data, "stock");
    if (cJSON_IsObject(stock)) {
        for (int i = 0; i < ITEM_COUNT; i++) {
            cJSON *count = cJSON_GetObjectItem(stock, ITEM_NAMES[i]);
            if (cJSON_IsNumber(count)) g_view.stock[i] = count->valueint;
        }
        g_view.stock_known = 1;
    }
    apply_purchase_locked(data); /* reads "resources" (no "item"/"stock" scalar) */
}

static void clear_current_lobby_locked(void) {
    g_refresh_teams_after_join = 0;
    g_view.my_lobby_id = -1;
    g_view.my_lobby_name[0] = '\0';
    g_view.lobby_owner[0] = '\0';
    g_view.lobby_is_running = 0;
    reset_team_state_locked();
    reset_match_state_locked();
}

static void apply_lobby_locked(const cJSON *payload) {
    int lobby_id = json_int(payload, "lobby_id", -1);
    if (lobby_id < 0) return;
    const char *action = json_string(payload, "action");
    if (strcmp(action, "DELETED") == 0) {
        if (g_view.lobbies_known && g_view.lobby_total > 0) {
            --g_view.lobby_total;
        }
        for (int i = 0; i < g_view.lobby_count; ++i) {
            if (g_view.lobbies[i].lobby_id != lobby_id) continue;
            for (int j = i; j < g_view.lobby_count - 1; ++j) {
                g_view.lobbies[j] = g_view.lobbies[j + 1];
            }
            --g_view.lobby_count;
            break;
        }
        update_lobby_page_has_more_locked();
        if (g_view.my_lobby_id == lobby_id) {
            clear_current_lobby_locked();
            g_view.screen = SCREEN_LOBBY;
            toast_locked("The lobby was closed. You have been returned to the lobby list.",
                         TOAST_INFO);
        }
        return;
    }

    int index = -1;
    for (int i = 0; i < g_view.lobby_count; ++i) {
        if (g_view.lobbies[i].lobby_id == lobby_id) {
            index = i;
            break;
        }
    }
    if (index < 0) {
        int should_add = !g_view.lobbies_known;
        if (g_view.lobbies_known && strcmp(action, "CREATED") == 0) {
            int previous_total = g_view.lobby_total;
            if (g_view.lobby_total < INT_MAX) ++g_view.lobby_total;
            int page_is_last = g_view.lobby_count <= previous_total &&
                               g_view.lobby_page_offset ==
                                   previous_total - g_view.lobby_count;
            int page_has_room = g_view.lobby_page_limit <= 0 ||
                                g_view.lobby_count < g_view.lobby_page_limit;
            should_add = page_is_last && page_has_room;
        }
        if (should_add && g_view.lobby_count < MAX_CLIENTS) {
            index = g_view.lobby_count++;
        }
    }
    if (index >= 0) {
        LobbyRow *row = &g_view.lobbies[index];
        row->lobby_id = lobby_id;
        snprintf(row->lobby_name, sizeof(row->lobby_name), "%s",
                 json_string(payload, "lobby_name"));
        snprintf(row->owner, sizeof(row->owner), "%s", json_string(payload, "owner"));
        row->team_count = json_int(payload, "team_count", row->team_count);
        row->player_count = json_int(payload, "player_count", row->player_count);
        snprintf(row->status, sizeof(row->status), "%s",
                 json_string(payload, "status"));
    }
    update_lobby_page_has_more_locked();
    if (g_view.my_lobby_id == lobby_id) {
        snprintf(g_view.my_lobby_name, sizeof(g_view.my_lobby_name), "%s",
                 json_string(payload, "lobby_name"));
        snprintf(g_view.lobby_owner, sizeof(g_view.lobby_owner), "%s",
                 json_string(payload, "owner"));
        g_view.lobby_is_running = strcmp(json_string(payload, "status"), "PLAYING") == 0;
    }
}

static void apply_team_locked(const cJSON *payload) {
    int team_id = json_int(payload, "team_id", -1);
    int lobby_id = json_int(payload, "lobby_id", g_view.my_lobby_id);
    if (team_id < 0) return;
    const char *action = json_string(payload, "action");
    int index = -1;
    for (int i = 0; i < g_view.team_count; ++i) {
        if (g_view.teams[i].team_id == team_id) {
            index = i;
            break;
        }
    }
    if (strcmp(action, "DISBANDED") == 0) {
        if (index >= 0) {
            for (int i = index; i < g_view.team_count - 1; ++i) {
                g_view.teams[i] = g_view.teams[i + 1];
            }
            --g_view.team_count;
        }
        if (g_view.my_team_id == team_id) clear_my_team_locked();
        return;
    }
    int is_new = index < 0;
    if (is_new && g_view.team_count < MAX_TEAMS) index = g_view.team_count++;
    if (index < 0) return;

    TeamRow *row = &g_view.teams[index];
    if (is_new) memset(row, 0, sizeof(*row));
    row->team_id = team_id;
    row->lobby_id = lobby_id;
    snprintf(row->team_name, sizeof(row->team_name), "%s",
             json_string(payload, "team_name"));
    snprintf(row->leader, sizeof(row->leader), "%s",
             json_string(payload, "leader"));
    row->member_count = json_int(payload, "member_count", row->member_count);
    cJSON *ready = cJSON_GetObjectItem(payload, "is_ready");
    if (cJSON_IsBool(ready)) row->is_ready = cJSON_IsTrue(ready);
    g_view.teams_known = 1;

    cJSON *members = cJSON_GetObjectItem(payload, "members");
    if (cJSON_IsArray(members)) {
        memset(row->members, 0, sizeof(row->members));
        row->roster_count = 0;
        row->members_loaded = 1;
        int is_member = 0;
        int member_total = cJSON_GetArraySize(members);
        for (int i = 0; i < member_total &&
                        row->roster_count < MAX_MEMBERS_PER_TEAM; ++i) {
            cJSON *member = cJSON_GetArrayItem(members, i);
            const char *username = json_string(member, "username");
            if (!username[0]) continue;

            TeamMemberRow *member_row = &row->members[row->roster_count++];
            snprintf(member_row->username, sizeof(member_row->username), "%s",
                     username);
            member_row->is_leader =
                strcmp(json_string(member, "role"), "LEADER") == 0;
            member_row->ready =
                cJSON_IsTrue(cJSON_GetObjectItem(member, "ready"));

            if (strcmp(json_string(member, "role"), "LEADER") == 0) {
                snprintf(row->leader, sizeof(row->leader), "%s",
                         username);
            }
            if (strcmp(username, g_view.username) == 0) {
                is_member = 1;
                g_view.my_team_id = team_id;
                g_view.my_lobby_id = lobby_id;
                g_view.my_team_leader = member_row->is_leader;
                g_view.my_team_ready = member_row->ready;
            }
        }
        if (!is_member && g_view.my_team_id == team_id) {
            int was_kicked = strcmp(action, "MEMBER_KICKED") == 0;
            clear_my_team_locked();
            if (was_kicked) {
                toast_locked("You were kicked from the team.", TOAST_ERROR);
            }
        }
    }
}

static void apply_lobby_list_locked(const cJSON *data) {
    cJSON *lobbies = cJSON_GetObjectItem(data, "lobbies");
    if (!cJSON_IsArray(lobbies)) return;
    g_view.lobby_count = 0;
    int count = cJSON_GetArraySize(lobbies);
    for (int i = 0; i < count && g_view.lobby_count < MAX_CLIENTS; ++i) {
        cJSON *item = cJSON_GetArrayItem(lobbies, i);
        int lobby_id = json_int(item, "lobby_id", -1);
        if (lobby_id < 0) continue;
        LobbyRow *row = &g_view.lobbies[g_view.lobby_count++];
        memset(row, 0, sizeof(*row));
        row->lobby_id = lobby_id;
        snprintf(row->lobby_name, sizeof(row->lobby_name), "%s",
                 json_string(item, "lobby_name"));
        snprintf(row->owner, sizeof(row->owner), "%s", json_string(item, "owner"));
        row->team_count = json_int(item, "team_count", 0);
        row->player_count = json_int(item, "player_count", 0);
        snprintf(row->status, sizeof(row->status), "%s", json_string(item, "status"));
    }
    g_view.lobby_page_offset = json_int(data, "offset", 0);
    g_view.lobby_page_limit = json_int(data, "limit", count);
    g_view.lobby_total = json_int(data, "total", count);
    g_view.lobby_page_has_more =
        cJSON_IsTrue(cJSON_GetObjectItem(data, "has_more"));
    g_view.lobbies_known = 1;
}

static void apply_team_list_locked(const cJSON *data) {
    cJSON *teams = cJSON_GetObjectItem(data, "teams");
    if (!cJSON_IsArray(teams)) return;
    TeamRow previous[MAX_TEAMS];
    int previous_count = g_view.team_count;
    memcpy(previous, g_view.teams, sizeof(previous));
    g_view.team_count = 0;
    int count = cJSON_GetArraySize(teams);
    for (int i = 0; i < count && g_view.team_count < MAX_TEAMS; ++i) {
        cJSON *item = cJSON_GetArrayItem(teams, i);
        TeamRow *row = &g_view.teams[g_view.team_count++];
        memset(row, 0, sizeof(*row));
        row->team_id = json_int(item, "team_id", -1);
        row->lobby_id = json_int(item, "lobby_id", g_view.my_lobby_id);
        snprintf(row->team_name, sizeof(row->team_name), "%s",
                 json_string(item, "team_name"));
        snprintf(row->leader, sizeof(row->leader), "%s", json_string(item, "leader"));
        row->member_count = json_int(item, "member_count", 0);
        cJSON *ready = cJSON_GetObjectItem(item, "is_ready");
        row->is_ready = cJSON_IsTrue(ready);
        for (int j = 0; j < previous_count; ++j) {
            if (previous[j].team_id != row->team_id) continue;
            memcpy(row->members, previous[j].members, sizeof(row->members));
            row->roster_count = previous[j].roster_count;
            row->members_loaded = previous[j].members_loaded;
            break;
        }
    }
    g_view.teams_known = 1;
}

void view_init(void) {
    pthread_mutex_lock(&g_mu);
    memset(&g_view, 0, sizeof(g_view));
    g_view.screen = SCREEN_LOGIN;
    g_view.my_team_id = -1;
    g_view.my_lobby_id = -1;
    g_view.selected_lobby_id = -1;
    g_view.selected_team_id = -1;
    for (int i = 0; i < MINE_COUNT; i++) {
        g_view.mines[i].site_id = i + 1;
    }
    g_pending[0] = '\0';
    g_refresh_teams_after_join = 0;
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

void view_finish_to_lobby(void) {
    pthread_mutex_lock(&g_mu);
    g_view.match_over = 0;
    g_view.screen = SCREEN_LOBBY;
    pthread_mutex_unlock(&g_mu);
}

void view_leave_local(void) {
    pthread_mutex_lock(&g_mu);
    g_view.logged_in = 0;
    g_view.username[0] = '\0';
    g_view.screen = SCREEN_LOGIN;
    reset_lobby_state_locked();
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

int view_take_team_refresh_request(void) {
    int requested = 0;
    pthread_mutex_lock(&g_mu);
    if (g_refresh_teams_after_join && g_pending[0] == '\0') {
        g_refresh_teams_after_join = 0;
        requested = 1;
    }
    pthread_mutex_unlock(&g_mu);
    return requested;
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
        cJSON *payload = cJSON_GetObjectItem(msg, "payload");
        if (strcmp(event_item->valuestring, EVENT_LOBBY_UPDATED) == 0) {
            apply_lobby_locked(payload);
        } else if (strcmp(event_item->valuestring, EVENT_TEAM_UPDATE) == 0) {
            apply_team_locked(payload);
        } else if (strcmp(event_item->valuestring, EVENT_GAME_STARTED) == 0) {
            reset_match_state_locked();
            note_match_start_locked(payload);
            g_view.lobby_is_running = 1;
            g_view.stock_known = 1; /* every team starts with an empty inventory */
            g_view.screen = SCREEN_GAME;
            toast_locked("Match started.", TOAST_INFO);
        } else if (strcmp(event_item->valuestring, EVENT_RESOURCE_TICK) == 0) {
            apply_tick_locked(payload);
        } else if (strcmp(event_item->valuestring, EVENT_TEAM_STOCK) == 0) {
            apply_team_stock_locked(payload);
        } else if (strcmp(event_item->valuestring, EVENT_MINE_UPDATE) == 0) {
            apply_mine_object_locked(payload);
            g_view.mines_known = 1;
        } else if (strcmp(event_item->valuestring, MEMBER4_EVENT_CASTLE_UPDATED) == 0 ||
                   strcmp(event_item->valuestring, EVENT_CASTLE_OCCUPIED) == 0) {
            const char *message = json_string(payload, "msg");
            if (apply_castle_locked(cJSON_GetObjectItem(payload, "castle")) && message[0]) {
                toast_locked(message, TOAST_INFO);
            }
        } else if (strcmp(event_item->valuestring, EVENT_MATCH_RESULT) == 0) {
            apply_match_result_locked(payload);
            toast_locked("Match finished. Standings stay on screen until you go back.", TOAST_INFO);
        } else if (strcmp(event_item->valuestring, EVENT_JOIN_REQUEST) == 0) {
            g_view.incoming_request_id = json_int(payload, "request_id", 0);
            snprintf(g_view.incoming_requester, sizeof(g_view.incoming_requester),
                     "%s", json_string(payload, "username"));
            toast_locked("A player requested to join your team.", TOAST_INFO);
        } else if (strcmp(event_item->valuestring, EVENT_JOIN_REQUEST_RESULT) == 0) {
            const char *message = json_string(payload, "msg");
            toast_locked(message[0] ? message : "Your team join request was resolved.",
                         cJSON_IsTrue(cJSON_GetObjectItem(payload, "accepted"))
                             ? TOAST_INFO : TOAST_ERROR);
        } else if (strcmp(event_item->valuestring,
                          EVENT_JOIN_REQUEST_CANCELLED) == 0) {
            int request_id = json_int(payload, "request_id", 0);
            if (g_view.incoming_request_id == request_id) {
                g_view.incoming_request_id = 0;
                g_view.incoming_requester[0] = '\0';
            }
            const char *message = json_string(payload, "msg");
            toast_locked(message[0] ? message : "A join request was cancelled.",
                         TOAST_INFO);
        } else if (strcmp(event_item->valuestring, EVENT_TEAM_INVITE) == 0) {
            g_view.incoming_invite_id = json_int(payload, "invite_id", 0);
            snprintf(g_view.incoming_inviter, sizeof(g_view.incoming_inviter),
                     "%s", json_string(payload, "leader"));
            toast_locked("You received a team invitation.", TOAST_INFO);
        } else if (strcmp(event_item->valuestring, EVENT_TEAM_INVITE_RESULT) == 0) {
            const char *message = json_string(payload, "msg");
            toast_locked(message[0] ? message : "Your team invitation was resolved.",
                         cJSON_IsTrue(cJSON_GetObjectItem(payload, "accepted"))
                             ? TOAST_INFO : TOAST_ERROR);
        } else {
            note_unwired_event(event_item->valuestring);
        }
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
        reset_lobby_state_locked();
        toast_locked(text[0] ? text : "Logged in.", TOAST_INFO);
        clear_pending_locked();
        pthread_mutex_unlock(&g_mu);
        return;
    }

    if (strcmp(g_pending, CMD_LOGOUT) == 0 && code == STATUS_OK) {
        g_view.logged_in = 0;
        g_view.username[0] = '\0';
        g_view.screen = SCREEN_LOGIN;
        reset_lobby_state_locked();
        toast_locked(text[0] ? text : "Logged out.", TOAST_INFO);
        clear_pending_locked();
        pthread_mutex_unlock(&g_mu);
        return;
    }

    cJSON *data = cJSON_GetObjectItem(msg, "data");
    if (ok && strcmp(g_pending, CMD_LIST_LOBBIES) == 0) {
        apply_lobby_list_locked(data);
    } else if (ok && (strcmp(g_pending, CMD_CREATE_LOBBY) == 0 ||
                      strcmp(g_pending, CMD_JOIN_LOBBY) == 0)) {
        int lobby_id = json_int(data, "lobby_id", -1);
        if (lobby_id >= 0) {
            if (g_view.my_lobby_id != lobby_id) reset_team_state_locked();
            g_view.my_lobby_id = lobby_id;
            if (json_string(data, "lobby_name")[0]) {
                apply_lobby_locked(data);
            } else {
                for (int i = 0; i < g_view.lobby_count; ++i) {
                    if (g_view.lobbies[i].lobby_id == lobby_id) {
                        snprintf(g_view.my_lobby_name,
                                 sizeof(g_view.my_lobby_name), "%s",
                                 g_view.lobbies[i].lobby_name);
                        snprintf(g_view.lobby_owner, sizeof(g_view.lobby_owner),
                                 "%s", g_view.lobbies[i].owner);
                        g_view.lobby_is_running =
                            strcmp(g_view.lobbies[i].status, "PLAYING") == 0;
                        break;
                    }
                }
            }
            g_view.my_lobby_id = lobby_id;
            if (strcmp(g_pending, CMD_CREATE_LOBBY) == 0) {
                apply_team_locked(cJSON_GetObjectItem(data, "team"));
            } else {
                g_refresh_teams_after_join = 1;
            }
        }
    } else if (ok && strcmp(g_pending, CMD_LEAVE_LOBBY) == 0) {
        clear_current_lobby_locked();
    } else if (ok && strcmp(g_pending, CMD_LIST_TEAMS) == 0) {
        apply_team_list_locked(data);
    } else if (ok && strcmp(g_pending, CMD_CREATE_TEAM) == 0) {
        apply_team_locked(data);
    } else if (ok && strcmp(g_pending, CMD_LIST_MEMBERS) == 0) {
        apply_team_locked(data);
    } else if (ok && strcmp(g_pending, CMD_LEAVE_TEAM) == 0) {
        clear_my_team_locked();
    } else if (ok && strcmp(g_pending, CMD_DISBAND_TEAM) == 0) {
        clear_my_team_locked();
    } else if (ok && strcmp(g_pending, CMD_APPROVE_JOIN) == 0) {
        g_view.incoming_request_id = 0;
        g_view.incoming_requester[0] = '\0';
    } else if (ok && strcmp(g_pending, CMD_RESPOND_INVITE) == 0) {
        g_view.incoming_invite_id = 0;
        g_view.incoming_inviter[0] = '\0';
    } else if (ok && strcmp(g_pending, CMD_TOGGLE_READY) == 0) {
        g_view.my_team_ready = !g_view.my_team_ready;
    } else if (ok && strcmp(g_pending, CMD_START_GAME) == 0) {
        reset_match_state_locked();
        note_match_start_locked(data);
        g_view.lobby_is_running = 1;
        g_view.screen = SCREEN_GAME;
    } else if (ok && strcmp(g_pending, CMD_GET_RESOURCES) == 0) {
        apply_resources_snapshot_locked(data);
    } else if (ok && strcmp(g_pending, CMD_GET_CASTLE_INFO) == 0) {
        const cJSON *castle = NULL;
        cJSON_ArrayForEach(castle, cJSON_GetObjectItem(data, "castles")) {
            apply_castle_locked(castle);
        }
    } else if (ok && (strcmp(g_pending, CMD_EQUIP_DEFENSE) == 0 ||
                      strcmp(g_pending, CMD_ATTACK_CASTLE) == 0)) {
        apply_castle_mutation_locked(data);
    } else if (ok && strcmp(g_pending, CMD_GET_QUESTION) == 0) {
        apply_question_locked(data);
    } else if (ok && strcmp(g_pending, CMD_SUBMIT_ANSWER) == 0) {
        apply_answer_locked(data);
    } else if (ok && strcmp(g_pending, CMD_BUY_ITEM) == 0) {
        apply_purchase_locked(data);
    } else if (!ok) {
        const char *error = json_string(msg, "error");
        if (g_view.question_castle &&
            (strcmp(g_pending, CMD_SUBMIT_ANSWER) == 0 || strcmp(g_pending, CMD_GET_QUESTION) == 0) &&
            (strcmp(error, "STALE_QUESTION") == 0 ||
             strcmp(error, MEMBER4_REASON_CASTLE_ALREADY_CAPTURED) == 0 ||
             strcmp(error, "CASTLE_DEFENDED") == 0 || strcmp(error, "OWN_CASTLE") == 0)) {
            clear_question_locked();
        }
        if (data && strcmp(error, ERR_MINE_LOCKED) == 0) {
            apply_mine_object_locked(data);
            int site = json_int(data, "site_id", 0);
            if (site >= 1 && site <= MINE_COUNT && g_view.mines[site - 1].state[0] == '\0') {
                snprintf(g_view.mines[site - 1].state,
                         sizeof(g_view.mines[site - 1].state), "locked");
            }
            g_view.mines_known = 1;
        }
    }
    toast_locked(text[0] ? text : "Empty response.", ok ? TOAST_INFO : TOAST_ERROR);
    clear_pending_locked();
    pthread_mutex_unlock(&g_mu);
}
