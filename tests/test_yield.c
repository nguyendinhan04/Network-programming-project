#include <assert.h>
#include <pthread.h>
#include <stdio.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include <sys/socket.h>

#include "game_state.h"
#include "session.h"
#include "modules/economy.h"
#include "../common/cJSON.h"
#include "../common/logger.h"
#include "../common/protocol.h"

GameState g_game_state;

static void drain(int fd) {
    char buf[8192];
    recv(fd, buf, sizeof(buf) - 1, 0);
}

static void submit(ClientSession *session, const char *json) {
    cJSON *req = cJSON_Parse(json);
    handle_submit_answer(session, req);
    cJSON_Delete(req);
}

int main(void) {
    logger_init("/tmp/yield_test.log");
    session_manager_init();
    memset(&g_game_state, 0, sizeof(g_game_state));
    pthread_mutex_init(&g_game_state.state_mutex, NULL);

    int sv[2];
    assert(socketpair(AF_UNIX, SOCK_STREAM, 0, sv) == 0);

    g_game_state.team_count = 1;
    Team *a = &g_game_state.teams[0];
    a->team_id = 0;
    a->member_count = 1;
    a->is_ready = 1;
    snprintf(a->members[0], 32, "alice");

    ClientSession session;
    memset(&session, 0, sizeof(session));
    session.socket_fd = sv[0];
    session.team_id = 0;
    session.role = ROLE_LEADER;
    session.state = STATE_IN_TEAM;
    snprintf(session.username, sizeof(session.username), "alice");
    snprintf(session.client_ip, sizeof(session.client_ip), "127.0.0.1");

    cJSON *req = cJSON_Parse("{}");
    handle_start_game(&session, req);
    cJSON_Delete(req);
    drain(sv[1]);

    submit(&session, "{\"scope\":\"mine\",\"question_id\":\"mine-2-wood\",\"answer\":3}");
    drain(sv[1]);
    time_t first = a->mines[1].next_yield_at;
    time_t now = time(NULL);
    assert(a->mines[1].has_target == 1);
    assert(a->mines[1].target == RES_WOOD);
    assert(first >= now + TICK_INTERVAL_SEC - 1);
    assert(first <= now + TICK_INTERVAL_SEC + 1);
    printf("open wood schedules +30s\n");

    submit(&session, "{\"scope\":\"mine\",\"question_id\":\"mine-2-wood\",\"answer\":3}");
    drain(sv[1]);
    assert(a->mines[1].next_yield_at == first);
    printf("same resource keeps deadline\n");

    a->mines[1].next_yield_at = 1;
    submit(&session, "{\"scope\":\"mine\",\"question_id\":\"mine-2-iron\",\"answer\":2}");
    drain(sv[1]);
    now = time(NULL);
    assert(a->mines[1].target == RES_IRON);
    assert(a->mines[1].next_yield_at >= now + TICK_INTERVAL_SEC - 1);
    assert(a->mines[1].next_yield_at <= now + TICK_INTERVAL_SEC + 1);
    printf("type change restarts deadline\n");

    submit(&session, "{\"scope\":\"mine\",\"question_id\":\"mine-2-iron\",\"answer\":0}");
    drain(sv[1]);
    assert(a->mines[1].has_target == 0);
    assert(a->mines[1].next_yield_at == 0);
    assert(a->mines[1].unlock_at > time(NULL));
    printf("wrong answer clears schedule\n");

    a->mines[1].unlock_at = 0;
    a->mines[1].has_target = 1;
    a->mines[1].target = RES_IRON;
    a->mines[1].miner_idx = 0;
    a->mines[1].next_yield_at = time(NULL) - 90;
    a->resources.iron = 0;

    pthread_mutex_lock(&g_game_state.state_mutex);
    economy_on_castle_owner(1, 0);
    pthread_mutex_unlock(&g_game_state.state_mutex);
    time_t gold_at = g_game_state.castles[0].next_gold_at;
    now = time(NULL);
    assert(g_game_state.castles[0].owner_team_id == 0);
    assert(g_game_state.castles[0].gold_owner_id == 0);
    assert(gold_at >= now + TICK_INTERVAL_SEC - 1);
    assert(a->resources.gold == 0);
    printf("capture schedules gold +30s, no immediate gold\n");

    g_game_state.castles[0].next_gold_at = time(NULL) - 80;

    pthread_t ticker;
    assert(pthread_create(&ticker, NULL, ticker_thread_func, NULL) == 0);
    sleep(2);

    pthread_mutex_lock(&g_game_state.state_mutex);
    assert(a->resources.iron == YIELD_IRON);
    assert(a->resources.gold == YIELD_GOLD);
    assert(a->mines[1].next_yield_at > time(NULL));
    assert(g_game_state.castles[0].next_gold_at > time(NULL));
    int iron_after = a->resources.iron;
    int gold_after = a->resources.gold;
    pthread_mutex_unlock(&g_game_state.state_mutex);
    printf("late scan pays one iron and one gold\n");

    sleep(2);
    pthread_mutex_lock(&g_game_state.state_mutex);
    assert(a->resources.iron == iron_after);
    assert(a->resources.gold == gold_after);
    pthread_mutex_unlock(&g_game_state.state_mutex);
    printf("no catch-up on the next scans\n");

    printf("ALL YIELD CHECKS PASSED\n");
    return 0;
}
