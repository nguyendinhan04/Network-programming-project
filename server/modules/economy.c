// =============================================================================
// File   : server/modules/economy.c
// Author : TV3 (Vòng đời trận đấu, Bản đồ, Khai thác mỏ & Shop)
// Purpose: Start match, private mines, shop, per-site yield scan, final ranking
// =============================================================================

#include "economy.h"
#include "combat.h"
#include "../net_helpers.h"
#include "../game_state.h"
#include "../../common/protocol.h"
#include "../../common/logger.h"
#include "../../common/cJSON.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#define Q_PROMPT 256
#define Q_CHOICE 96
#define MINE_Q_COUNT (MINE_COUNT * 3)

typedef struct {
    int          site_id;
    ResourceType resource;
    char         prompt[Q_PROMPT];
    char         choices[4][Q_CHOICE];
    int          answer;
} MineQuestion;

typedef struct {
    const char *name;
    int         wood;
    int         stone;
    int         iron;
} ItemPrice;

static const ItemPrice ITEM_PRICES[ITEM_COUNT] = {
    { "fence",       200,   50,    0 },
    { "wood_wall",  1000,  100,  100 },
    { "stone_wall",  200, 1000,  200 },
    { "legend_wall",1000, 2000, 1000 },
    { "ballista",   1500,    0,  200 },
    { "catapult",    400, 1500,  300 },
    { "cannon",      500, 2500, 1800 }
};

static MineQuestion g_questions[MINE_Q_COUNT];
static int          g_question_count = 0;
static int          g_questions_ready = 0;

//Temporary questions, use from database later
static const struct {
    int         site;
    const char *res;
    const char *prompt;
    const char *c0, *c1, *c2, *c3;
    int         answer;
} SEED[] = {
    { 1, "wood",  "Which of these is commonly used to make wooden goods?", "Moss", "Mushroom", "Ironwood", "Seaweed", 2 },
    { 1, "stone", "Which material is quarried from rock?", "Wood", "Granite", "Leaves", "Water", 1 },
    { 1, "iron",  "Which metal has the chemical symbol Fe?", "Iron", "Gold", "Silver", "Copper", 0 },
    { 2, "wood",  "Which product is made of wood?", "Iron", "Stone", "Gold", "Chair", 3 },
    { 2, "stone", "What is the main component of limestone?", "CaCO3", "NaCl", "H2O", "Fe", 0 },
    { 2, "iron",  "What happens to iron in water and oxygen?", "It burns", "It dissolves in wood", "It rusts", "It turns into gold", 2 },
    { 3, "wood",  "Which resource do forests produce in large amounts?", "Iron", "Wood", "Salt", "Oil", 1 },
    { 3, "stone", "What is cement mainly made from?", "Wood", "Iron", "Limestone", "Leaves", 2 },
    { 3, "iron",  "Steel is an alloy of iron and which element?", "Carbon", "Salt", "Water", "Wood", 0 },
    { 4, "wood",  "Paper can be made from which pulp?", "Wood pulp", "Stone pulp", "Iron pulp", "Gold pulp", 0 },
    { 4, "stone", "Which material is common in solid stone buildings?", "Fabric", "Leaves", "Paper", "Concrete", 3 },
    { 4, "iron",  "In which furnace is iron ore usually smelted?", "Bakery oven", "Blast furnace", "Kettle", "Microwave", 1 },
    { 5, "wood",  "Which piece of furniture is commonly made of wood?", "Iron cabinet", "Stone cabinet", "Wooden cabinet", "Water cabinet", 2 },
    { 5, "stone", "Marble belongs to which group?", "Metamorphic rock", "Softwood", "Molten metal", "Gas", 0 },
    { 5, "iron",  "Which tool is made of iron?", "Ceramic bowl", "Wooden chair", "Glass", "Knife", 3 },
    { 6, "wood",  "Charcoal is made from which resource?", "Stone", "Wood", "Iron", "Salt", 1 },
    { 6, "stone", "Stone floors are usually covered with what?", "Fabric", "Paper", "Stone tiles", "Leaves", 2 },
    { 6, "iron",  "What are wall nails usually made of?", "Iron", "Softwood", "Ice", "Dried leaves", 0 }
};

static void copy_str(char *dst, size_t n, const char *src) {
    if (!dst || n == 0) return;
    snprintf(dst, n, "%s", src ? src : "");
}

static int name_eq(const char *slot, const char *username) {
    char tmp[32];
    memcpy(tmp, slot, sizeof(tmp));
    tmp[sizeof(tmp) - 1] = '\0';
    return strcmp(tmp, username) == 0;
}

static void member_name(const Team *team, int idx, char *out, size_t n) {
    if (!out || n == 0) return;
    out[0] = '\0';
    if (!team || idx < 0 || idx >= team->member_count || idx >= MAX_MEMBERS_PER_TEAM) return;
    char tmp[32];
    memcpy(tmp, team->members[idx], sizeof(tmp));
    tmp[sizeof(tmp) - 1] = '\0';
    copy_str(out, n, tmp);
}

static const char *resource_name(ResourceType t) {
    switch (t) {
        case RES_WOOD:  return "wood";
        case RES_STONE: return "stone";
        case RES_IRON:  return "iron";
        case RES_GOLD:  return "gold";
        default:        return "";
    }
}

static int parse_resource(const char *s, ResourceType *out) {
    if (!s || !out) return 0;
    if (strcmp(s, "wood") == 0)  { *out = RES_WOOD;  return 1; }
    if (strcmp(s, "stone") == 0) { *out = RES_STONE; return 1; }
    if (strcmp(s, "iron") == 0)  { *out = RES_IRON;  return 1; }
    return 0;
}

static int yield_of(ResourceType t) {
    if (t == RES_WOOD)  return YIELD_WOOD;
    if (t == RES_STONE) return YIELD_STONE;
    if (t == RES_IRON)  return YIELD_IRON;
    return 0;
}

static int item_index(const char *name) {
    if (!name) return -1;
    for (int i = 0; i < ITEM_COUNT; i++) {
        if (strcmp(name, ITEM_PRICES[i].name) == 0) return i;
    }
    return -1;
}

/*
 * session->team_id should equal Team.team_id (TV2 sets both).
 * If TV2 leaves Team.team_id at 0 and stores the array index on the session,
 * the index fallback still finds the team.
 */
static Team *find_team(int team_id) {
    if (team_id < 0 || g_game_state.team_count <= 0) return NULL;
    for (int i = 0; i < g_game_state.team_count; i++) {
        if (g_game_state.teams[i].team_id == team_id) {
            return &g_game_state.teams[i];
        }
    }
    return NULL;
}

static int member_index(const Team *team, const char *username) {
    if (!team || !username || username[0] == '\0') return -1;
    int n = team->member_count;
    if (n > MAX_MEMBERS_PER_TEAM) n = MAX_MEMBERS_PER_TEAM;
    for (int i = 0; i < n; i++) {
        if (name_eq(team->members[i], username)) return i;
    }
    return -1;
}

static const char *mine_state_name(const TeamMine *mine, time_t now) {
    if (mine->unlock_at > now) return "locked";
    if (mine->has_target) return "active";
    return "idle";
}

static void reset_team_economy(Team *team) {
    memset(&team->resources, 0, sizeof(team->resources));
    memset(team->stock, 0, sizeof(team->stock));
    for (int i = 0; i < MINE_COUNT; i++) {
        team->mines[i].site_id = i + 1;
        team->mines[i].miner_idx = -1;
        team->mines[i].has_target = 0;
        team->mines[i].target = RES_WOOD;
        team->mines[i].unlock_at = 0;
        team->mines[i].next_yield_at = 0;
    }
}

static void reset_castles(Lobby *lobby) {
    if (!lobby) return;
    for (int i = 0; i < CASTLE_COUNT; i++) {
        Castle *c = &lobby->castles[i];
        c->castle_id = i + 1;
        c->owner_team_id = -1;
        c->def_total = 0;
        c->def_layer_count = 0;
        c->active_question_id = -1;
        c->gold_owner_id = -1;
        c->next_gold_at = 0;
        memset(c->def_layers, 0, sizeof(c->def_layers));
    }
    combat_prepare_castles(lobby->castles);
}

static void mark_sessions_in_game(int lobby_id) {
    ClientSession *all[MAX_CLIENTS];
    int count = 0;
    session_list_all(all, &count);
    for (int i = 0; i < count; i++) {
        if (all[i]->lobby_id == lobby_id && all[i]->team_id >= 0 &&
            all[i]->state != STATE_UNAUTHENTICATED) {
            all[i]->state = STATE_IN_GAME;
        }
    }
}

static void mark_sessions_back_to_team(int lobby_id) {
    ClientSession *all[MAX_CLIENTS];
    int count = 0;
    session_list_all(all, &count);
    for (int i = 0; i < count; i++) {
        if (all[i]->lobby_id == lobby_id && all[i]->state == STATE_IN_GAME) {
            all[i]->state = all[i]->team_id >= 0 ? STATE_IN_TEAM : STATE_LOBBY;
        }
    }
}

static cJSON *resources_json(const Resources *r) {
    cJSON *o = cJSON_CreateObject();
    if (!o) return NULL;
    cJSON_AddNumberToObject(o, "wood", r->wood);
    cJSON_AddNumberToObject(o, "stone", r->stone);
    cJSON_AddNumberToObject(o, "iron", r->iron);
    cJSON_AddNumberToObject(o, "gold", r->gold);
    return o;
}

static cJSON *mine_json(const Team *team, int idx, time_t now) {
    const TeamMine *mine = &team->mines[idx];
    cJSON *o = cJSON_CreateObject();
    if (!o) return NULL;
    cJSON_AddNumberToObject(o, "site_id", mine->site_id);
    cJSON_AddStringToObject(o, "state", mine_state_name(mine, now));
    cJSON_AddNumberToObject(o, "unlock_at", (double)mine->unlock_at);
    if (mine->has_target && mine->unlock_at <= now) {
        cJSON_AddStringToObject(o, "resource", resource_name(mine->target));
    }
    char miner[32];
    member_name(team, mine->miner_idx, miner, sizeof(miner));
    cJSON_AddStringToObject(o, "miner", miner);
    return o;
}

static void fill_question(MineQuestion *q, int site, ResourceType res,
                          const char *prompt,
                          const char *c0, const char *c1, const char *c2, const char *c3,
                          int answer) {
    q->site_id = site;
    q->resource = res;
    copy_str(q->prompt, sizeof(q->prompt), prompt);
    copy_str(q->choices[0], Q_CHOICE, c0);
    copy_str(q->choices[1], Q_CHOICE, c1);
    copy_str(q->choices[2], Q_CHOICE, c2);
    copy_str(q->choices[3], Q_CHOICE, c3);
    q->answer = answer;
}

static void load_seed_questions(void) {
    int n = (int)(sizeof(SEED) / sizeof(SEED[0]));
    if (n > MINE_Q_COUNT) n = MINE_Q_COUNT;
    for (int i = 0; i < n; i++) {
        ResourceType res;
        if (!parse_resource(SEED[i].res, &res)) continue;
        fill_question(&g_questions[i], SEED[i].site, res, SEED[i].prompt,
                      SEED[i].c0, SEED[i].c1, SEED[i].c2, SEED[i].c3,
                      SEED[i].answer);
    }
    g_question_count = n;
}

static char *read_text_file(const char *path) {
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    if (fseek(f, 0, SEEK_END) != 0) { fclose(f); return NULL; }
    long n = ftell(f);
    if (n <= 0 || n > 256 * 1024) { fclose(f); return NULL; }
    if (fseek(f, 0, SEEK_SET) != 0) { fclose(f); return NULL; }
    char *buf = (char *)malloc((size_t)n + 1);
    if (!buf) { fclose(f); return NULL; }
    if (fread(buf, 1, (size_t)n, f) != (size_t)n) {
        free(buf);
        fclose(f);
        return NULL;
    }
    buf[n] = '\0';
    fclose(f);
    return buf;
}

static int questions_cover_all(const MineQuestion *qs, int n) {
    if (n != MINE_Q_COUNT) return 0;
    int seen[MINE_COUNT][3];
    memset(seen, 0, sizeof(seen));
    for (int i = 0; i < n; i++) {
        if (qs[i].site_id < 1 || qs[i].site_id > MINE_COUNT) return 0;
        if (qs[i].resource != RES_WOOD && qs[i].resource != RES_STONE &&
            qs[i].resource != RES_IRON) return 0;
        if (qs[i].answer < 0 || qs[i].answer > 3) return 0;
        if (qs[i].prompt[0] == '\0') return 0;
        int col = (int)qs[i].resource;
        if (col < 0 || col > 2) return 0;
        seen[qs[i].site_id - 1][col] += 1;
    }
    for (int s = 0; s < MINE_COUNT; s++) {
        for (int r = 0; r < 3; r++) {
            if (seen[s][r] != 1) return 0;
        }
    }
    return 1;
}

static int try_load_question_file(void) {
    const char *paths[] = { "questions.json", "server/questions.json", NULL };
    for (int p = 0; paths[p]; p++) {
        char *text = read_text_file(paths[p]);
        if (!text) continue;
        cJSON *root = cJSON_Parse(text);
        free(text);
        if (!root) continue;

        cJSON *mines = cJSON_GetObjectItem(root, "mines");
        MineQuestion tmp[MINE_Q_COUNT];
        memset(tmp, 0, sizeof(tmp));
        int n = 0;
        int ok = cJSON_IsArray(mines);
        if (ok) {
            cJSON *item = NULL;
            cJSON_ArrayForEach(item, mines) {
                if (n >= MINE_Q_COUNT) { ok = 0; break; }
                cJSON *site = cJSON_GetObjectItem(item, "site_id");
                cJSON *res = cJSON_GetObjectItem(item, "resource");
                cJSON *prompt = cJSON_GetObjectItem(item, "prompt");
                cJSON *choices = cJSON_GetObjectItem(item, "choices");
                cJSON *answer = cJSON_GetObjectItem(item, "answer");
                ResourceType rt;
                if (!cJSON_IsNumber(site) || !cJSON_IsString(res) ||
                    !cJSON_IsString(prompt) || !cJSON_IsArray(choices) ||
                    !cJSON_IsNumber(answer) || cJSON_GetArraySize(choices) != 4 ||
                    !parse_resource(res->valuestring, &rt)) {
                    ok = 0;
                    break;
                }
                const char *cs[4];
                for (int k = 0; k < 4; k++) {
                    cJSON *ch = cJSON_GetArrayItem(choices, k);
                    if (!cJSON_IsString(ch)) { ok = 0; break; }
                    cs[k] = ch->valuestring;
                }
                if (!ok) break;
                fill_question(&tmp[n], site->valueint, rt, prompt->valuestring,
                              cs[0], cs[1], cs[2], cs[3], answer->valueint);
                n++;
            }
        }
        cJSON_Delete(root);
        if (ok && questions_cover_all(tmp, n)) {
            memcpy(g_questions, tmp, sizeof(tmp));
            g_question_count = n;
            log_event(LOG_INFO, "0.0.0.0", "SYSTEM",
                      "Loaded %d mine questions from %s", n, paths[p]);
            return 1;
        }
        log_event(LOG_WARNING, "0.0.0.0", "SYSTEM",
                  "Ignored %s: need exactly 18 mine questions (6 sites x wood/stone/iron)", paths[p]);
    }
    return 0;
}

static void ensure_questions(void) {
    if (g_questions_ready) return;
    load_seed_questions();
    try_load_question_file();
    g_questions_ready = 1;
}

static const MineQuestion *find_question(int site_id, ResourceType res) {
    for (int i = 0; i < g_question_count; i++) {
        if (g_questions[i].site_id == site_id && g_questions[i].resource == res) {
            return &g_questions[i];
        }
    }
    return NULL;
}

static int parse_question_id(const char *id, int *site, ResourceType *res) {
    if (!id || !site || !res) return 0;
    int s = 0;
    char name[16];
    if (sscanf(id, "mine-%d-%15s", &s, name) != 2) return 0;
    if (!parse_resource(name, res)) return 0;
    *site = s;
    return 1;
}

static void make_question_id(char *out, size_t n, int site, ResourceType res) {
    snprintf(out, n, "mine-%d-%s", site, resource_name(res));
}

static cJSON *question_payload(const MineQuestion *q) {
    cJSON *o = cJSON_CreateObject();
    if (!o) return NULL;
    char qid[32];
    make_question_id(qid, sizeof(qid), q->site_id, q->resource);
    cJSON_AddStringToObject(o, "scope", "mine");
    cJSON_AddNumberToObject(o, "site_id", q->site_id);
    cJSON_AddStringToObject(o, "resource", resource_name(q->resource));
    cJSON_AddStringToObject(o, "question_id", qid);
    cJSON_AddStringToObject(o, "prompt", q->prompt);
    cJSON *choices = cJSON_CreateArray();
    for (int i = 0; i < 4; i++) {
        cJSON_AddItemToArray(choices, cJSON_CreateString(q->choices[i]));
    }
    cJSON_AddItemToObject(o, "choices", choices);
    return o;
}

static cJSON *game_started_payload(const Lobby *lobby) {
    cJSON *o = cJSON_CreateObject();
    if (!o) return NULL;
    cJSON_AddNumberToObject(o, "lobby_id", lobby->lobby_id);
    cJSON_AddNumberToObject(o, "start_time", (double)lobby->start_time);
    cJSON_AddNumberToObject(o, "end_time", (double)lobby->end_time);
    cJSON_AddNumberToObject(o, "duration_sec", GAME_DURATION_SEC);
    cJSON_AddNumberToObject(o, "tick_sec", TICK_INTERVAL_SEC);
    cJSON *sites = cJSON_CreateArray();
    for (int i = 1; i <= MINE_COUNT; i++) {
        cJSON_AddItemToArray(sites, cJSON_CreateNumber(i));
    }
    cJSON_AddItemToObject(o, "sites", sites);
    cJSON *castles = cJSON_CreateArray();
    for (int i = 0; i < CASTLE_COUNT; i++) {
        cJSON *c = cJSON_CreateObject();
        cJSON_AddNumberToObject(c, "castle_id", lobby->castles[i].castle_id);
        cJSON_AddNumberToObject(c, "owner_team_id", lobby->castles[i].owner_team_id);
        cJSON_AddNumberToObject(c, "def_total", lobby->castles[i].def_total);
        cJSON_AddItemToArray(castles, c);
    }
    cJSON_AddItemToObject(o, "castles", castles);
    return o;
}

static int playing_team_count(int lobby_id) {
    int n = 0;
    for (int i = 0; i < g_game_state.team_count; i++) {
        if (g_game_state.teams[i].lobby_id == lobby_id &&
            g_game_state.teams[i].member_count > 0) n++;
    }
    return n;
}

static int all_playing_teams_ready(int lobby_id) {
    for (int i = 0; i < g_game_state.team_count; i++) {
        Team *t = &g_game_state.teams[i];
        if (t->lobby_id == lobby_id && t->member_count > 0 && !t->is_ready) return 0;
    }
    return 1;
}

static int all_lobby_players_have_teams(int lobby_id) {
    ClientSession *all[MAX_CLIENTS];
    int count = 0;
    session_list_all(all, &count);
    for (int i = 0; i < count; ++i) {
        ClientSession *player = all[i];
        if (player->lobby_id != lobby_id ||
            player->state == STATE_UNAUTHENTICATED) continue;
        Team *team = find_team(player->team_id);
        if (!team || team->lobby_id != lobby_id ||
            member_index(team, player->username) < 0) return 0;
    }
    return 1;
}

void handle_start_game(ClientSession *session, cJSON *data) {
    (void)data;
    if (!session) return;
    if (session->lobby_id < 0) {
        send_error(session, STATUS_FORBIDDEN, ERR_NOT_IN_LOBBY,
                   "You are not in a lobby.", NULL);
        return;
    }

    ensure_questions();

    pthread_mutex_lock(&g_game_state.state_mutex);
    Lobby *lobby = game_state_find_lobby(session->lobby_id);
    if (!lobby) {
        pthread_mutex_unlock(&g_game_state.state_mutex);
        send_error(session, STATUS_NOT_FOUND, ERR_LOBBY_NOT_FOUND,
                   "Lobby no longer exists.", NULL);
        return;
    }
    Team *owner_team = find_team(session->team_id);
    int owner_member_index = member_index(owner_team, session->username);
    int owner_is_leader = owner_team && owner_team->lobby_id == lobby->lobby_id &&
        owner_member_index >= 0 && owner_team->leader_idx >= 0 &&
        owner_member_index == owner_team->leader_idx;
    if (strcmp(lobby->owner_username, session->username) != 0 ||
        !owner_is_leader) {
        pthread_mutex_unlock(&g_game_state.state_mutex);
        send_error(session, STATUS_FORBIDDEN, ERR_NOT_LOBBY_OWNER,
                   "Only the lobby owner can start the match.", NULL);
        return;
    }
    if (lobby->is_running) {
        pthread_mutex_unlock(&g_game_state.state_mutex);
        send_error(session, STATUS_CONFLICT, ERR_MATCH_ALREADY_STARTED,
                   "The match has already started.", NULL);
        return;
    }
    int team_count = playing_team_count(lobby->lobby_id);
    int players_on_teams = all_lobby_players_have_teams(lobby->lobby_id);
    int teams_ready = all_playing_teams_ready(lobby->lobby_id);
    if (team_count < 2) {
        pthread_mutex_unlock(&g_game_state.state_mutex);
        send_error(session, STATUS_CONFLICT, ERR_NOT_ENOUGH_TEAMS,
                   "At least two teams are required.", NULL);
        return;
    }
    if (!players_on_teams) {
        pthread_mutex_unlock(&g_game_state.state_mutex);
        send_error(session, STATUS_CONFLICT, ERR_PLAYER_WITHOUT_TEAM,
                   "Every player in the lobby must be on a team.", NULL);
        return;
    }
    if (!teams_ready) {
        pthread_mutex_unlock(&g_game_state.state_mutex);
        send_error(session, STATUS_CONFLICT, ERR_TEAM_NOT_READY,
                   "Every team must be ready.", NULL);
        return;
    }

    for (int i = 0; i < g_game_state.team_count; i++) {
        if (g_game_state.teams[i].lobby_id == lobby->lobby_id &&
            g_game_state.teams[i].member_count > 0) {
            reset_team_economy(&g_game_state.teams[i]);
        }
    }
    reset_castles(lobby);

    time_t now = time(NULL);
    lobby->start_time = now;
    lobby->end_time = now + GAME_DURATION_SEC;
    lobby->is_running = 1;
    cJSON *payload = game_started_payload(lobby);
    cJSON *event = payload ? cJSON_Duplicate(payload, 1) : NULL;
    if (!payload || !event) {
        cJSON_Delete(payload);
        cJSON_Delete(event);
        lobby->is_running = 0;
        lobby->start_time = 0;
        lobby->end_time = 0;
        pthread_mutex_unlock(&g_game_state.state_mutex);
        send_error(session, STATUS_ERROR, ERR_START_PAYLOAD_FAILED,
                   "Could not build the match start payload.", NULL);
        return;
    }
    mark_sessions_in_game(lobby->lobby_id);
    int lobby_id = lobby->lobby_id;
    pthread_mutex_unlock(&g_game_state.state_mutex);

    log_event(LOG_ACTION, session->client_ip, session->username,
              "START_GAME end_time=%ld", (long)(now + GAME_DURATION_SEC));

    send_response(session, STATUS_OK, "Match started.", payload);
    broadcast_to_lobby(lobby_id, EVENT_GAME_STARTED, event);
}

/*
 * Shared checks for taking or reading a mine question.
 * One player may hold several sites. One site still has one miner.
 * Returns 0 and sends the error response when the action is refused.
 * Caller holds state_mutex.
 */
static int mine_access_ok(ClientSession *session, int my_idx,
                          TeamMine *mine, time_t now) {
    if (mine->unlock_at > now) {
        cJSON *d = cJSON_CreateObject();
        cJSON_AddNumberToObject(d, "site_id", mine->site_id);
        cJSON_AddNumberToObject(d, "unlock_at", (double)mine->unlock_at);
        pthread_mutex_unlock(&g_game_state.state_mutex);
        send_error(session, STATUS_FORBIDDEN, ERR_MINE_LOCKED,
                   "This site is locked.", d);
        return 0;
    }
    if (mine->has_target && mine->miner_idx >= 0 && mine->miner_idx != my_idx) {
        pthread_mutex_unlock(&g_game_state.state_mutex);
        send_error(session, STATUS_CONFLICT, ERR_SITE_TAKEN,
                   "A teammate is already mining this site.", NULL);
        return 0;
    }
    return 1;
}

void handle_get_question(ClientSession *session, cJSON *data) {
    if (!session) return;
    if (!data) {
        send_error(session, STATUS_BAD_REQUEST, ERR_INVALID_REQUEST,
                   "Request data is invalid.", NULL);
        return;
    }
    cJSON *scope = cJSON_GetObjectItem(data, "scope");
    if (!cJSON_IsString(scope)) {
        send_error(session, STATUS_BAD_REQUEST, ERR_MISSING_SCOPE,
                   "Field scope is required.", NULL);
        return;
    }
    if (strcmp(scope->valuestring, "castle") == 0) {
        handle_castle_question(session, data);
        return;
    }
    if (strcmp(scope->valuestring, "mine") != 0) {
        send_error(session, STATUS_BAD_REQUEST, ERR_INVALID_SCOPE,
                   "Scope must be mine or castle.", NULL);
        return;
    }

    cJSON *site_item = cJSON_GetObjectItem(data, "site_id");
    cJSON *res_item = cJSON_GetObjectItem(data, "resource");
    ResourceType res;
    if (!cJSON_IsNumber(site_item) || !cJSON_IsString(res_item) ||
        !parse_resource(res_item->valuestring, &res)) {
        send_error(session, STATUS_BAD_REQUEST, ERR_MISSING_SITE,
                   "site_id and resource are required.", NULL);
        return;
    }
    int site_id = site_item->valueint;
    if (site_id < 1 || site_id > MINE_COUNT) {
        send_error(session, STATUS_BAD_REQUEST, ERR_INVALID_SITE,
                   "site_id must be from 1 to 6.", NULL);
        return;
    }

    ensure_questions();
    const MineQuestion *q = find_question(site_id, res);
    if (!q) {
        send_error(session, STATUS_NOT_FOUND, ERR_QUESTION_UNAVAILABLE,
                   "No question is available for this site.", NULL);
        return;
    }

    pthread_mutex_lock(&g_game_state.state_mutex);
    Team *team = find_team(session->team_id);
    if (!team || team->lobby_id != session->lobby_id) {
        pthread_mutex_unlock(&g_game_state.state_mutex);
        send_error(session, STATUS_FORBIDDEN, ERR_NOT_IN_TEAM,
                   "You are not on a team.", NULL);
        return;
    }
    int my_idx = member_index(team, session->username);
    if (my_idx < 0) {
        pthread_mutex_unlock(&g_game_state.state_mutex);
        send_error(session, STATUS_FORBIDDEN, ERR_NOT_TEAM_MEMBER,
                   "You are not a member of this team.", NULL);
        return;
    }
    TeamMine *mine = &team->mines[site_id - 1];
    time_t now = time(NULL);
    if (!mine_access_ok(session, my_idx, mine, now)) return;

    cJSON *payload = question_payload(q);
    pthread_mutex_unlock(&g_game_state.state_mutex);
    send_response(session, STATUS_OK, "OK", payload);
}

void handle_submit_answer(ClientSession *session, cJSON *data) {
    if (!session) return;
    if (!data) {
        send_error(session, STATUS_BAD_REQUEST, ERR_INVALID_REQUEST,
                   "Request data is invalid.", NULL);
        return;
    }
    cJSON *scope = cJSON_GetObjectItem(data, "scope");
    if (!cJSON_IsString(scope)) {
        send_error(session, STATUS_BAD_REQUEST, ERR_MISSING_SCOPE,
                   "Field scope is required.", NULL);
        return;
    }
    if (strcmp(scope->valuestring, "castle") == 0) {
        handle_castle_answer(session, data);
        return;
    }
    if (strcmp(scope->valuestring, "mine") != 0) {
        send_error(session, STATUS_BAD_REQUEST, ERR_INVALID_SCOPE,
                   "Scope must be mine or castle.", NULL);
        return;
    }

    cJSON *qid_item = cJSON_GetObjectItem(data, "question_id");
    cJSON *ans_item = cJSON_GetObjectItem(data, "answer");
    if (!cJSON_IsString(qid_item) || !cJSON_IsNumber(ans_item)) {
        send_error(session, STATUS_BAD_REQUEST, ERR_MISSING_ANSWER,
                   "question_id and answer are required.", NULL);
        return;
    }
    int site_id = 0;
    ResourceType res;
    if (!parse_question_id(qid_item->valuestring, &site_id, &res) ||
        site_id < 1 || site_id > MINE_COUNT) {
        send_error(session, STATUS_BAD_REQUEST, ERR_INVALID_QUESTION_ID,
                   "question_id is invalid.", NULL);
        return;
    }
    int answer = ans_item->valueint;
    if (answer < 0 || answer > 3) {
        send_error(session, STATUS_BAD_REQUEST, ERR_INVALID_ANSWER,
                   "Answer must be an integer from 0 to 3.", NULL);
        return;
    }

    ensure_questions();
    const MineQuestion *q = find_question(site_id, res);
    if (!q) {
        send_error(session, STATUS_NOT_FOUND, ERR_QUESTION_NOT_FOUND,
                   "That question does not exist.", NULL);
        return;
    }

    pthread_mutex_lock(&g_game_state.state_mutex);
    Team *team = find_team(session->team_id);
    if (!team || team->lobby_id != session->lobby_id) {
        pthread_mutex_unlock(&g_game_state.state_mutex);
        send_error(session, STATUS_FORBIDDEN, ERR_NOT_IN_TEAM,
                   "You are not on a team.", NULL);
        return;
    }
    int my_idx = member_index(team, session->username);
    if (my_idx < 0) {
        pthread_mutex_unlock(&g_game_state.state_mutex);
        send_error(session, STATUS_FORBIDDEN, ERR_NOT_TEAM_MEMBER,
                   "You are not a member of this team.", NULL);
        return;
    }
    TeamMine *mine = &team->mines[site_id - 1];
    time_t now = time(NULL);
    if (!mine_access_ok(session, my_idx, mine, now)) return;

    int correct = (answer == q->answer);
    cJSON *payload = cJSON_CreateObject();
    cJSON *event = cJSON_CreateObject();
    /* Broadcast by the session's team id so it reaches this team's sockets. */
    int team_id = session->team_id;

    if (correct) {
        /* Same resource on an already running site keeps its deadline.
           A new site or a type change starts a fresh 30s wait. */
        int keep_deadline = mine->has_target && mine->target == res;
        mine->has_target = 1;
        mine->target = res;
        mine->miner_idx = my_idx;
        mine->unlock_at = 0;
        if (!keep_deadline) {
            mine->next_yield_at = now + TICK_INTERVAL_SEC;
        }
        if (payload) {
            cJSON_AddNumberToObject(payload, "correct", 1);
            cJSON_AddNumberToObject(payload, "site_id", site_id);
            cJSON_AddStringToObject(payload, "resource", resource_name(res));
            cJSON_AddNumberToObject(payload, "yield_per_tick", yield_of(res));
        }
    } else {
        mine->has_target = 0;
        mine->miner_idx = -1;
        mine->unlock_at = now + MINE_LOCK_SEC;
        mine->next_yield_at = 0;
        if (payload) {
            cJSON_AddNumberToObject(payload, "correct", 0);
            cJSON_AddNumberToObject(payload, "site_id", site_id);
            cJSON_AddNumberToObject(payload, "locked_sec", MINE_LOCK_SEC);
            cJSON_AddNumberToObject(payload, "unlock_at", (double)mine->unlock_at);
        }
    }

    if (event) {
        char miner[32];
        member_name(team, mine->miner_idx, miner, sizeof(miner));
        cJSON_AddNumberToObject(event, "site_id", site_id);
        cJSON_AddStringToObject(event, "miner", miner);
        cJSON_AddStringToObject(event, "state", mine_state_name(mine, now));
        cJSON_AddNumberToObject(event, "unlock_at", (double)mine->unlock_at);
        if (mine->has_target) {
            cJSON_AddStringToObject(event, "resource", resource_name(mine->target));
        }
    }
    pthread_mutex_unlock(&g_game_state.state_mutex);

    log_event(LOG_ACTION, session->client_ip, session->username,
              "MINE site=%d resource=%s correct=%d",
              site_id, resource_name(res), correct);

    send_response(session, STATUS_OK, correct ? "Correct." : "Incorrect.", payload);
    if (event) broadcast_to_team(team_id, EVENT_MINE_UPDATE, event);
}

/* Caller holds state_mutex. Shared team inventory + resources snapshot. */
static cJSON *team_stock_event(const Team *team, const char *actor, const char *item) {
    cJSON *o = cJSON_CreateObject();
    if (!o) return NULL;
    cJSON_AddNumberToObject(o, "team_id", team->team_id);
    cJSON_AddStringToObject(o, "actor", actor ? actor : "");
    cJSON_AddStringToObject(o, "item", item ? item : "");
    cJSON *stock = cJSON_CreateObject();
    for (int i = 0; i < ITEM_COUNT; i++) {
        cJSON_AddNumberToObject(stock, ITEM_PRICES[i].name, team->stock[i]);
    }
    cJSON_AddItemToObject(o, "stock", stock);
    cJSON *res = resources_json(&team->resources);
    if (res) cJSON_AddItemToObject(o, "resources", res);
    return o;
}

void economy_broadcast_team_stock(int team_id, const char *actor, const char *item) {
    pthread_mutex_lock(&g_game_state.state_mutex);
    Team *team = find_team(team_id);
    cJSON *event = team ? team_stock_event(team, actor, item) : NULL;
    pthread_mutex_unlock(&g_game_state.state_mutex);
    if (event) broadcast_to_team(team_id, EVENT_TEAM_STOCK, event);
}

void handle_buy_item(ClientSession *session, cJSON *data) {
    if (!session) return;
    if (!data) {
        send_error(session, STATUS_BAD_REQUEST, ERR_INVALID_REQUEST,
                   "Request data is invalid.", NULL);
        return;
    }
    cJSON *item = cJSON_GetObjectItem(data, "item");
    if (!cJSON_IsString(item)) {
        send_error(session, STATUS_BAD_REQUEST, ERR_MISSING_ITEM,
                   "Field item is required.", NULL);
        return;
    }
    int id = item_index(item->valuestring);
    if (id < 0) {
        send_error(session, STATUS_BAD_REQUEST, ERR_INVALID_ITEM,
                   "Item is invalid.", NULL);
        return;
    }
    const ItemPrice *price = &ITEM_PRICES[id];

    pthread_mutex_lock(&g_game_state.state_mutex);
    Team *team = find_team(session->team_id);
    if (!team || team->lobby_id != session->lobby_id) {
        pthread_mutex_unlock(&g_game_state.state_mutex);
        send_error(session, STATUS_FORBIDDEN, ERR_NOT_IN_TEAM,
                   "You are not on a team.", NULL);
        return;
    }
    if (team->resources.wood < price->wood ||
        team->resources.stone < price->stone ||
        team->resources.iron < price->iron) {
        pthread_mutex_unlock(&g_game_state.state_mutex);
        send_error(session, STATUS_CONFLICT, ERR_INSUFFICIENT_RESOURCES,
                   "Not enough resources.", NULL);
        return;
    }
    team->resources.wood -= price->wood;
    team->resources.stone -= price->stone;
    team->resources.iron -= price->iron;
    team->stock[id] += 1;

    cJSON *payload = cJSON_CreateObject();
    if (payload) {
        cJSON_AddStringToObject(payload, "item", price->name);
        cJSON_AddNumberToObject(payload, "stock", team->stock[id]);
        cJSON *res = resources_json(&team->resources);
        if (res) cJSON_AddItemToObject(payload, "resources", res);
    }
    /* Inventory belongs to the team: tell every teammate, not only the buyer. */
    cJSON *event = team_stock_event(team, session->username, price->name);
    int team_id = session->team_id;
    pthread_mutex_unlock(&g_game_state.state_mutex);

    log_event(LOG_ACTION, session->client_ip, session->username,
              "BUY_ITEM %s", price->name);
    send_response(session, STATUS_OK, "Purchase complete.", payload);
    if (event) broadcast_to_team(team_id, EVENT_TEAM_STOCK, event);
}

void handle_get_resources(ClientSession *session, cJSON *data) {
    (void)data;
    if (!session) return;

    pthread_mutex_lock(&g_game_state.state_mutex);
    Team *mine_team = find_team(session->team_id);
    if (!mine_team || mine_team->lobby_id != session->lobby_id) {
        pthread_mutex_unlock(&g_game_state.state_mutex);
        send_error(session, STATUS_FORBIDDEN, ERR_NOT_IN_TEAM,
                   "You are not on a team.", NULL);
        return;
    }
    time_t now = time(NULL);

    cJSON *payload = cJSON_CreateObject();
    cJSON *teams = cJSON_CreateArray();
    if (payload && teams) {
        for (int i = 0; i < g_game_state.team_count; i++) {
            Team *t = &g_game_state.teams[i];
            if (t->lobby_id != session->lobby_id || t->member_count <= 0) continue;
            cJSON *row = cJSON_CreateObject();
            cJSON_AddNumberToObject(row, "team_id", t->team_id);
            cJSON_AddStringToObject(row, "team_name", t->team_name);
            cJSON_AddNumberToObject(row, "wood", t->resources.wood);
            cJSON_AddNumberToObject(row, "stone", t->resources.stone);
            cJSON_AddNumberToObject(row, "iron", t->resources.iron);
            cJSON_AddNumberToObject(row, "gold", t->resources.gold);
            cJSON_AddItemToArray(teams, row);
        }
        cJSON_AddItemToObject(payload, "teams", teams);
    } else {
        cJSON_Delete(teams);
    }

    if (payload && mine_team) {
        cJSON *stock = cJSON_CreateObject();
        for (int i = 0; i < ITEM_COUNT; i++) {
            cJSON_AddNumberToObject(stock, ITEM_PRICES[i].name, mine_team->stock[i]);
        }
        cJSON_AddItemToObject(payload, "my_stock", stock);

        cJSON *mines = cJSON_CreateArray();
        for (int i = 0; i < MINE_COUNT; i++) {
            cJSON *m = mine_json(mine_team, i, now);
            if (m) cJSON_AddItemToArray(mines, m);
        }
        cJSON_AddItemToObject(payload, "my_mines", mines);
    }
    pthread_mutex_unlock(&g_game_state.state_mutex);

    if (!payload) {
        send_error(session, STATUS_ERROR, ERR_RESPONSE_FAILED,
                   "Could not build the response.", NULL);
        return;
    }
    send_response(session, STATUS_OK, "OK", payload);
}

static int score_better(const Team *a, const Team *b) {
    if (a->resources.gold != b->resources.gold) return a->resources.gold > b->resources.gold;
    if (a->resources.iron != b->resources.iron) return a->resources.iron > b->resources.iron;
    if (a->resources.stone != b->resources.stone) return a->resources.stone > b->resources.stone;
    return a->resources.wood > b->resources.wood;
}

static int score_equal(const Team *a, const Team *b) {
    return a->resources.gold == b->resources.gold &&
           a->resources.iron == b->resources.iron &&
           a->resources.stone == b->resources.stone &&
           a->resources.wood == b->resources.wood;
}

/* Caller holds state_mutex. Stops this lobby's match and builds MATCH_RESULT. */
static cJSON *finish_match(Lobby *lobby) {
    int order[MAX_TEAMS];
    int n = 0;
    for (int i = 0; i < g_game_state.team_count; i++) {
        if (g_game_state.teams[i].lobby_id == lobby->lobby_id &&
            g_game_state.teams[i].member_count > 0 && n < MAX_TEAMS) {
            order[n++] = i;
        }
    }
    for (int i = 0; i < n; i++) {
        for (int j = i + 1; j < n; j++) {
            Team *a = &g_game_state.teams[order[i]];
            Team *b = &g_game_state.teams[order[j]];
            if (score_better(b, a)) {
                int tmp = order[i];
                order[i] = order[j];
                order[j] = tmp;
            }
        }
    }

    cJSON *payload = cJSON_CreateObject();
    cJSON *rankings = cJSON_CreateArray();
    if (payload && rankings) {
        cJSON_AddNumberToObject(payload, "lobby_id", lobby->lobby_id);
        int rank = 0;
        for (int i = 0; i < n; i++) {
            Team *t = &g_game_state.teams[order[i]];
            if (i == 0 || !score_equal(t, &g_game_state.teams[order[i - 1]])) {
                rank = i + 1;
            }
            cJSON *row = cJSON_CreateObject();
            cJSON_AddNumberToObject(row, "rank", rank);
            cJSON_AddNumberToObject(row, "team_id", t->team_id);
            cJSON_AddStringToObject(row, "team_name", t->team_name);
            cJSON_AddNumberToObject(row, "gold", t->resources.gold);
            cJSON_AddNumberToObject(row, "iron", t->resources.iron);
            cJSON_AddNumberToObject(row, "stone", t->resources.stone);
            cJSON_AddNumberToObject(row, "wood", t->resources.wood);
            cJSON_AddItemToArray(rankings, row);
        }
        cJSON_AddItemToObject(payload, "rankings", rankings);
    } else {
        cJSON_Delete(rankings);
    }

    lobby->is_running = 0;
    for (int i = 0; i < g_game_state.team_count; i++) {
        if (g_game_state.teams[i].lobby_id == lobby->lobby_id) {
            g_game_state.teams[i].is_ready = 0;
            memset(g_game_state.teams[i].member_ready, 0,
                   sizeof(g_game_state.teams[i].member_ready));
        }
    }
    mark_sessions_back_to_team(lobby->lobby_id);
    return payload;
}

/*
 * Align the gold deadline with the current owner.
 * A new owner waits TICK_INTERVAL_SEC from `now`. The same owner is left alone,
 * including when a payment is already due.
 */
static void schedule_castle_gold(Castle *castle, int new_owner, time_t now) {
    if (!castle) return;
    if (new_owner < 0) {
        castle->next_gold_at = 0;
        castle->gold_owner_id = -1;
        return;
    }
    if (castle->gold_owner_id == new_owner && castle->next_gold_at != 0) return;
    castle->gold_owner_id = new_owner;
    castle->next_gold_at = now + TICK_INTERVAL_SEC;
}

void economy_on_castle_owner(int lobby_id, int castle_id, int new_owner) {
    if (castle_id < 1 || castle_id > CASTLE_COUNT) return;
    Lobby *lobby = game_state_find_lobby(lobby_id);
    if (!lobby) return;
    if (new_owner >= 0) {
        Team *team = find_team(new_owner);
        if (!team || team->lobby_id != lobby_id) return;
    }
    Castle *castle = &lobby->castles[castle_id - 1];
    castle->owner_team_id = new_owner;
    schedule_castle_gold(castle, new_owner, time(NULL));
}

/* One due payment. A stalled scan still pays once, then jumps the deadline forward. */
static void take_one_yield(time_t *deadline, time_t now) {
    *deadline = now + TICK_INTERVAL_SEC;
}

static int lobby_team_index(int lobby_id, int team_id) {
    int index = 0;
    for (int i = 0; i < g_game_state.team_count; ++i) {
        if (g_game_state.teams[i].lobby_id != lobby_id ||
            g_game_state.teams[i].member_count <= 0) continue;
        if (g_game_state.teams[i].team_id == team_id) return index;
        ++index;
    }
    return -1;
}

/* Caller holds state_mutex. Credits this lobby's due mines and castles. */
static cJSON *apply_resource_tick(Lobby *lobby, time_t now) {
    int d_wood[MAX_TEAMS];
    int d_stone[MAX_TEAMS];
    int d_iron[MAX_TEAMS];
    int d_gold[MAX_TEAMS];
    int any = 0;
    memset(d_wood, 0, sizeof(d_wood));
    memset(d_stone, 0, sizeof(d_stone));
    memset(d_iron, 0, sizeof(d_iron));
    memset(d_gold, 0, sizeof(d_gold));

    for (int ti = 0; ti < g_game_state.team_count; ti++) {
        Team *t = &g_game_state.teams[ti];
        if (t->lobby_id != lobby->lobby_id || t->member_count <= 0) continue;
        int local_index = lobby_team_index(lobby->lobby_id, t->team_id);
        if (local_index < 0 || local_index >= MAX_TEAMS) continue;
        for (int s = 0; s < MINE_COUNT; s++) {
            TeamMine *m = &t->mines[s];
            if (!m->has_target || m->next_yield_at == 0 || m->unlock_at > now) continue;
            if (now < m->next_yield_at) continue;
            int y = yield_of(m->target);
            if (m->target == RES_WOOD) d_wood[local_index] += y;
            else if (m->target == RES_STONE) d_stone[local_index] += y;
            else if (m->target == RES_IRON) d_iron[local_index] += y;
            take_one_yield(&m->next_yield_at, now);
            any = 1;
        }
    }
    for (int c = 0; c < CASTLE_COUNT; c++) {
        Castle *castle = &lobby->castles[c];
        schedule_castle_gold(castle, castle->owner_team_id, now);
        if (castle->owner_team_id < 0 || castle->next_gold_at == 0) continue;
        if (now < castle->next_gold_at) continue;
        int idx = lobby_team_index(lobby->lobby_id, castle->owner_team_id);
        if (idx < 0 || idx >= MAX_TEAMS) continue;
        d_gold[idx] += YIELD_GOLD;
        take_one_yield(&castle->next_gold_at, now);
        any = 1;
    }
    if (!any) return NULL;

    for (int ti = 0; ti < g_game_state.team_count; ti++) {
        Team *t = &g_game_state.teams[ti];
        if (t->lobby_id != lobby->lobby_id || t->member_count <= 0) continue;
        int local_index = lobby_team_index(lobby->lobby_id, t->team_id);
        if (local_index < 0 || local_index >= MAX_TEAMS) continue;
        t->resources.wood += d_wood[local_index];
        t->resources.stone += d_stone[local_index];
        t->resources.iron += d_iron[local_index];
        t->resources.gold += d_gold[local_index];
    }

    cJSON *payload = cJSON_CreateObject();
    if (!payload) return NULL;
    long elapsed = (long)(now - lobby->start_time);
    long remaining = (long)(lobby->end_time - now);
    if (elapsed < 0) elapsed = 0;
    if (remaining < 0) remaining = 0;
    cJSON_AddNumberToObject(payload, "lobby_id", lobby->lobby_id);
    cJSON_AddNumberToObject(payload, "server_time", (double)now);
    cJSON_AddNumberToObject(payload, "elapsed_sec", (double)elapsed);
    cJSON_AddNumberToObject(payload, "remaining_sec", (double)remaining);

    cJSON *teams = cJSON_CreateArray();
    for (int ti = 0; ti < g_game_state.team_count; ti++) {
        Team *t = &g_game_state.teams[ti];
        if (t->lobby_id != lobby->lobby_id || t->member_count <= 0) continue;
        cJSON *row = cJSON_CreateObject();
        cJSON_AddNumberToObject(row, "team_id", t->team_id);
        cJSON_AddNumberToObject(row, "wood", t->resources.wood);
        cJSON_AddNumberToObject(row, "stone", t->resources.stone);
        cJSON_AddNumberToObject(row, "iron", t->resources.iron);
        cJSON_AddNumberToObject(row, "gold", t->resources.gold);
        cJSON *delta = cJSON_CreateObject();
        int local_index = lobby_team_index(lobby->lobby_id, t->team_id);
        if (local_index < 0 || local_index >= MAX_TEAMS) {
            cJSON_Delete(row);
            continue;
        }
        cJSON_AddNumberToObject(delta, "wood", d_wood[local_index]);
        cJSON_AddNumberToObject(delta, "stone", d_stone[local_index]);
        cJSON_AddNumberToObject(delta, "iron", d_iron[local_index]);
        cJSON_AddNumberToObject(delta, "gold", d_gold[local_index]);
        cJSON_AddItemToObject(row, "delta", delta);
        cJSON_AddItemToArray(teams, row);
    }
    cJSON_AddItemToObject(payload, "teams", teams);
    return payload;
}

void *ticker_thread_func(void *arg) {
    (void)arg;
    typedef struct {
        int lobby_id;
        const char *event_name;
        cJSON *payload;
    } PendingEvent;
    while (1) {
        sleep(TICK_SCAN_SEC);

        pthread_mutex_lock(&g_game_state.state_mutex);
        int capacity = g_game_state.lobby_count;
        PendingEvent *events = capacity > 0
            ? calloc((size_t)capacity, sizeof(*events)) : NULL;
        int event_count = 0;
        if (capacity > 0 && !events) {
            log_event(LOG_ERROR, "0.0.0.0", "SYSTEM",
                      "Could not allocate memory for ticker events");
        }
        time_t now = time(NULL);
        for (int i = 0; events && i < g_game_state.lobby_count; ++i) {
            Lobby *lobby = &g_game_state.lobbies[i];
            if (!lobby->is_running) continue;
            cJSON *payload;
            const char *event_name;
            if (lobby->end_time != 0 && now >= lobby->end_time) {
                payload = finish_match(lobby);
                event_name = EVENT_MATCH_RESULT;
                log_event(LOG_ACTION, "0.0.0.0", "SYSTEM",
                          "MATCH_RESULT lobby=%d duration=%d",
                          lobby->lobby_id, GAME_DURATION_SEC);
            } else {
                payload = apply_resource_tick(lobby, now);
                event_name = EVENT_RESOURCE_TICK;
            }
            if (payload) {
                events[event_count].lobby_id = lobby->lobby_id;
                events[event_count].event_name = event_name;
                events[event_count].payload = payload;
                ++event_count;
            }
        }
        pthread_mutex_unlock(&g_game_state.state_mutex);

        for (int i = 0; i < event_count; ++i) {
            broadcast_to_lobby(events[i].lobby_id, events[i].event_name,
                               events[i].payload);
        }
        free(events);
    }
    return NULL;
}
