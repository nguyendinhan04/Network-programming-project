#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../../common/member4_radar.h"
#include "../../server/game_state.h"
#include "../../server/member4/combat_data.h"
#include "../../server/modules/combat.h"
#include "../../server/modules/economy.h"
#include "../../server/net_helpers.h"

enum { FIXTURE_LOBBY_ID = 7 };
static Lobby fixture_lobby = {.lobby_id = FIXTURE_LOBBY_ID};
static Team fixture_teams[2];

GameState g_game_state = {
    .lobbies = &fixture_lobby, .lobby_count = 1, .teams = fixture_teams,
    .state_mutex = PTHREAD_MUTEX_INITIALIZER,
};

static ClientSession players[2];
static ClientSession *recipient;
static int response_status;
static cJSON *response_data;
static cJSON *event_data;
static const char *event_name;
static int trace_enabled;
static pthread_mutex_t event_mutex = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t event_ready = PTHREAD_COND_INITIALIZER;

static void require(int condition, const char *message) {
    if (!condition) {
        fprintf(stderr, "Combat economy test failed: %s\n", message);
        exit(EXIT_FAILURE);
    }
}

void send_response(ClientSession *session, int status, const char *msg, cJSON *data) {
    require(session == recipient && msg && !response_status, "one response to the correct session");
    response_status = status;
    response_data = data;
    if (trace_enabled) {
        char *json = cJSON_PrintUnformatted(data);
        printf("[OUT] response team=%d status=%d msg=%s data=%s\n",
               session->team_id, status, msg, json ? json : "null");
        free(json);
    }
}

void send_error(ClientSession *session, int status, const char *error,
                const char *msg, cJSON *data) {
    require(error && *error, "structured economy error has a code");
    send_response(session, status, msg, data);
}

static void record_event(const char *event, cJSON *payload) {
    /* The real ticker calls this on its worker thread. Keep the transport
     * capture independent of the game lock and synchronize with the waiter. */
    require(pthread_mutex_lock(&event_mutex) == 0, "lock event capture");
    require(!event_data && payload, "one broadcast between assertions");
    event_data = payload;
    event_name = event;
    if (trace_enabled) {
        char *json = cJSON_PrintUnformatted(payload);
        printf("[OUT] event=%s payload=%s\n", event, json ? json : "null");
        free(json);
    }
    pthread_cond_signal(&event_ready);
    pthread_mutex_unlock(&event_mutex);
}

void broadcast_to_lobby(int lobby_id, const char *event, cJSON *payload) {
    require(lobby_id == FIXTURE_LOBBY_ID, "castle and economy events stay in the fixture lobby");
    record_event(event, payload);
}

void broadcast_to_team(int team_id, const char *event, cJSON *payload) {
    require(recipient && team_id == recipient->team_id && strcmp(event, EVENT_MINE_UPDATE) == 0,
            "mine result must stay within its team");
    record_event(event, payload);
}

static void clear_transport(void) {
    cJSON_Delete(response_data);
    cJSON_Delete(event_data);
    response_data = event_data = NULL;
    response_status = 0;
    event_name = NULL;
}

static const cJSON *call(void (*handler)(ClientSession *, cJSON *), int player, const char *json, int status) {
    clear_transport();
    cJSON *request = cJSON_Parse(json);
    require(request != NULL, "parse fixture request");
    recipient = &players[player];
    handler(recipient, request);
    cJSON_Delete(request);
    if (response_status != status) {
        fprintf(stderr, "Expected status %d, received %d for %s\n", status, response_status, json);
    }
    require(response_status == status && cJSON_IsObject(response_data), "handler status and object payload");
    return response_data;
}

static void prepare(void) {
    require(member4_load_questions(MEMBER4_QUESTION_FILE), "load the castle question bank");
    pthread_mutex_lock(&g_game_state.state_mutex);
    g_game_state.team_count = 2;
    for (int i = 0; i < 2; ++i) {
        Team *team = &g_game_state.teams[i];
        team->lobby_id = FIXTURE_LOBBY_ID;
        team->team_id = 41 + i;
        snprintf(team->team_name, sizeof(team->team_name), "Fixture Team %d", i + 1);
        snprintf(players[i].username, sizeof(players[i].username), "fixture_player%d", i + 1);
        strcpy(team->members[0], players[i].username);
        team->member_count = 1;
        team->resources = (Resources){.wood = 500, .stone = 100, .iron = 100};
        team->stock[ITEM_BALLISTA] = 1;
        for (int j = 0; j < MINE_COUNT; ++j) {
            team->mines[j] = (TeamMine){.site_id = j + 1, .miner_idx = -1};
        }
        players[i].lobby_id = FIXTURE_LOBBY_ID;
        players[i].team_id = team->team_id;
        players[i].state = STATE_IN_GAME;
    }
    combat_prepare_castles(fixture_lobby.castles);
    fixture_lobby.start_time = time(NULL);
    fixture_lobby.end_time = fixture_lobby.start_time + GAME_DURATION_SEC;
    fixture_lobby.is_running = 1;
    /* Seed an old owner whose payment is due. A new owner must receive
     * a fresh deadline even when claiming just before that payment. */
    economy_on_castle_owner(FIXTURE_LOBBY_ID, 1, players[0].team_id);
    fixture_lobby.castles[0].next_gold_at = fixture_lobby.start_time - 1;
    pthread_mutex_unlock(&g_game_state.state_mutex);
}

static double number(const cJSON *object, const char *field) {
    return cJSON_GetNumberValue(cJSON_GetObjectItemCaseSensitive(object, field));
}

static void test_gold_transfer(void) {
    Castle *castle = &fixture_lobby.castles[0];
    Team *old = &g_game_state.teams[0];
    Team *winner = &g_game_state.teams[1];
    const cJSON *question = call(handle_get_question, 1, "{\"scope\":\"castle\",\"castle_id\":1}", STATUS_OK);
    const char *id = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(question, "question_id"));
    require(id && !event_data, "TV3 forwards the castle question request");
    char json[180];
    snprintf(json, sizeof(json), "{\"scope\":\"castle\",\"castle_id\":1,\"question_id\":\"%s\",\"answer\":2}", id);
    const time_t before = time(NULL);
    const cJSON *capture = call(handle_submit_answer, 1, json, STATUS_OK);
    const time_t after = time(NULL);
    const cJSON *snapshot = cJSON_GetObjectItemCaseSensitive(capture, "castle");
    require(cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(capture, "captured")) &&
            event_name && strcmp(event_name, EVENT_CASTLE_OCCUPIED) == 0 &&
            number(event_data, "previous_owner_team_id") == old->team_id &&
            cJSON_Compare(snapshot, cJSON_GetObjectItemCaseSensitive(event_data, "castle"), true),
            "TV3 forwards the answer and capture broadcasts matching public state");
    require(castle->owner_team_id == winner->team_id && castle->gold_owner_id == winner->team_id &&
            castle->next_gold_at >= before + TICK_INTERVAL_SEC &&
            castle->next_gold_at <= after + TICK_INTERVAL_SEC &&
            old->resources.gold == 0 && winner->resources.gold == 0,
            "real economy replaces the old due payment with a fresh deadline for the winner");
    double revision = number(snapshot, "revision");
    time_t gold_due = castle->next_gold_at;
    int wood = winner->resources.wood;
    const cJSON *bought = call(handle_buy_item, 1, "{\"item\":\"fence\"}", STATUS_OK);
    require(number(bought, "stock") == 1 && winner->stock[ITEM_FENCE] == 1 &&
            winner->resources.wood < wood && !event_data, "BUY_ITEM still supplies castle inventory");
    snprintf(json, sizeof(json), "{\"castle_id\":1,\"item\":\"fence\",\"expected_revision\":%.0f}", revision);
    const cJSON *equipped = call(handle_equip_defense, 1, json, STATUS_OK);
    require(castle->next_gold_at == gold_due, "equipping must preserve the real gold deadline");
    revision = number(cJSON_GetObjectItemCaseSensitive(equipped, "castle"), "revision");
    snprintf(json, sizeof(json), "{\"castle_id\":1,\"item\":\"ballista\",\"expected_revision\":%.0f}", revision);
    call(handle_attack_castle, 0, json, STATUS_OK);
    require(castle->next_gold_at == gold_due && castle->gold_owner_id == winner->team_id,
            "breaching must preserve the real gold deadline and owner");
    clear_transport();

    /* Make exactly this castle due before starting the actual ticker.
     * The condition wait observes its public result without a 30s sleep. */
    pthread_mutex_lock(&g_game_state.state_mutex);
    castle->next_gold_at = time(NULL) - 1;
    pthread_mutex_unlock(&g_game_state.state_mutex);
    pthread_t ticker;
    require(pthread_create(&ticker, NULL, ticker_thread_func, NULL) == 0, "start the real economy ticker");
    const struct timespec until = {.tv_sec = time(NULL) + 6};
    pthread_mutex_lock(&event_mutex);
    while (!event_data) {
        require(pthread_cond_timedwait(&event_ready, &event_mutex, &until) == 0, "wait for gold tick");
    }
    pthread_mutex_unlock(&event_mutex);
    require(pthread_cancel(ticker) == 0 && pthread_join(ticker, NULL) == 0, "stop the test ticker");
    require(event_name && strcmp(event_name, EVENT_RESOURCE_TICK) == 0, "ticker emits a resource event");
    const cJSON *teams = cJSON_GetObjectItemCaseSensitive(event_data, "teams");
    const cJSON *old_delta = cJSON_GetObjectItemCaseSensitive(cJSON_GetArrayItem(teams, 0), "delta");
    const cJSON *winner_delta = cJSON_GetObjectItemCaseSensitive(cJSON_GetArrayItem(teams, 1), "delta");
    require(number(old_delta, "gold") == 0 && number(winner_delta, "gold") == YIELD_GOLD &&
            old->resources.gold == 0 && winner->resources.gold == YIELD_GOLD &&
            castle->next_gold_at == (time_t)number(event_data, "server_time") + TICK_INTERVAL_SEC,
            "the real ticker credits only the new owner and reschedules the next payment");
}

static void test_mine_scope(void) {
    const cJSON *mine = call(handle_get_question, 0, "{\"scope\":\"mine\",\"site_id\":1,\"resource\":\"wood\"}", STATUS_OK);
    const char *scope = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(mine, "scope"));
    const char *id = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(mine, "question_id"));
    require(scope && strcmp(scope, "mine") == 0 && id && strncmp(id, "mine-", 5) == 0 && !event_data,
            "mine scope still returns its own question");
    char json[128];
    snprintf(json, sizeof(json), "{\"scope\":\"mine\",\"question_id\":\"%s\",\"answer\":2}", id);
    const cJSON *answer = call(handle_submit_answer, 0, json, STATUS_OK);
    require(number(answer, "correct") == 1 &&
            event_name && strcmp(event_name, EVENT_MINE_UPDATE) == 0 &&
            g_game_state.teams[0].mines[0].has_target, "mine answer still starts production");
}

int main(void) {
    trace_enabled = getenv("TV4_TRACE") != NULL;
    if (trace_enabled) setvbuf(stdout, NULL, _IOLBF, 0);
    prepare();
    if (trace_enabled) puts("[CASE] Economy integration: capture, gold transfer, stock and unchanged wall deadlines");
    test_gold_transfer();
    if (trace_enabled) puts("[PASS] Gold transfer, stock and wall deadlines");
    if (trace_enabled) puts("[CASE] Economy integration: mine scope remains independent");
    test_mine_scope();
    if (trace_enabled) puts("[PASS] Mine question and production");
    clear_transport();
    pthread_cond_destroy(&event_ready);
    pthread_mutex_destroy(&event_mutex);
    pthread_mutex_destroy(&g_game_state.state_mutex);
    puts("Combat with the real economy: capture, gold ticker, mine and shop tests passed.");
    return EXIT_SUCCESS;
}
