#include <assert.h>
#include <stdio.h>
#include <string.h>

#include "view.h"

static ClientView snap;

static void feed(const char *json) {
    cJSON *msg = cJSON_Parse(json);
    assert(msg);
    view_on_message(msg);
    cJSON_Delete(msg);
    view_copy(&snap);
}

static void reply(const char *cmd, const char *json) {
    assert(view_begin_command(cmd));
    feed(json);
    assert(snap.pending[0] == '\0');
}

int main(void) {
    view_init();

    reply(CMD_LOGIN,
          "{\"status\":200,\"msg\":\"Logged in.\",\"data\":{\"username\":\"ann\"}}");
    assert(snap.logged_in == 1);
    assert(strcmp(snap.username, "ann") == 0);

    feed("{\"event\":\"TEAM_UPDATE\",\"payload\":{"
         "\"team_id\":1,\"lobby_id\":1,\"team_name\":\"Alpha\","
         "\"members\":[{\"username\":\"ann\",\"role\":\"LEADER\",\"ready\":true}]}}");
    assert(snap.my_team_id == 1);

    feed("{\"event\":\"GAME_STARTED\",\"payload\":{\"lobby_id\":1,\"start_time\":1700000000}}");
    assert(snap.screen == SCREEN_GAME);
    assert(snap.lobby_is_running == 1);
    assert(snap.resources_known == 0);
    assert(snap.mines_known == 0);
    assert(snap.match_clock_known == 1);
    assert(snap.match_start == 1700000000);

    /* An event must not consume the outstanding request. The reply has no cmd. */
    assert(view_begin_command(CMD_GET_QUESTION));
    feed("{\"event\":\"MINE_UPDATE\",\"payload\":{"
         "\"site_id\":2,\"miner\":\"\",\"state\":\"locked\",\"unlock_at\":1700000000}}");
    assert(strcmp(snap.pending, CMD_GET_QUESTION) == 0);
    assert(snap.mines_known == 1);
    assert(strcmp(snap.mines[1].state, "locked") == 0);
    assert(snap.mines[1].resource[0] == '\0');
    view_end_command();

    reply(CMD_GET_RESOURCES,
          "{\"status\":200,\"msg\":\"OK\",\"data\":{"
          "\"teams\":["
          "{\"team_id\":1,\"team_name\":\"Alpha\",\"wood\":30,\"stone\":0,\"iron\":0,\"gold\":0},"
          "{\"team_id\":2,\"team_name\":\"Beta\",\"wood\":0,\"stone\":15,\"iron\":0,\"gold\":5}"
          "],"
          "\"my_stock\":{\"fence\":0,\"wood_wall\":0,\"stone_wall\":0,\"legend_wall\":0,"
          "\"ballista\":1,\"catapult\":0,\"cannon\":0},"
          "\"my_mines\":[{\"site_id\":1,\"state\":\"active\",\"resource\":\"wood\","
          "\"miner\":\"ann\",\"unlock_at\":0}]}}");
    assert(snap.resources_known == 1);
    assert(snap.wood == 30);
    assert(snap.stock_known == 1);
    assert(snap.stock[ITEM_BALLISTA] == 1);
    assert(snap.mines_known == 1);
    assert(strcmp(snap.mines[0].state, "active") == 0);
    assert(strcmp(snap.mines[0].resource, "wood") == 0);
    assert(snap.standings_known == 1);
    assert(snap.standing_count == 2);
    assert(strcmp(snap.standings[1].team_name, "Beta") == 0);
    assert(snap.teams_known == 1);
    assert(snap.my_team_id == 1);
    printf("GET_RESOURCES fills stock, mines, and standings\n");

    feed("{\"event\":\"RESOURCE_TICK\",\"payload\":{"
         "\"teams\":[{\"team_id\":1,\"wood\":60,\"stone\":0,\"iron\":0,\"gold\":0,"
         "\"delta\":{\"wood\":30,\"stone\":0,\"iron\":0,\"gold\":0}},"
         "{\"team_id\":2,\"wood\":0,\"stone\":15,\"iron\":0,\"gold\":5,"
         "\"delta\":{\"wood\":0,\"stone\":0,\"iron\":0,\"gold\":0}}]}}");
    assert(snap.wood == 60);
    assert(snap.delta_known == 1);
    assert(snap.delta_wood == 30);
    assert(snap.delta_gold == 0);
    assert(strcmp(snap.standings[0].team_name, "Alpha") == 0);
    assert(snap.standings[1].gold == 5);
    printf("RESOURCE_TICK keeps names and stores the delta\n");

    reply(CMD_GET_QUESTION,
          "{\"status\":200,\"msg\":\"OK\",\"data\":{"
          "\"scope\":\"mine\",\"site_id\":1,\"resource\":\"wood\","
          "\"question_id\":\"mine-1-wood\","
          "\"prompt\":\"Which metal has the chemical symbol Fe?\","
          "\"choices\":[\"Iron\",\"Gold\",\"Silver\",\"Copper\"]}}");
    assert(snap.question_known == 1);
    assert(snap.question_site == 1);
    assert(strcmp(snap.question_id, "mine-1-wood") == 0);
    assert(snap.question_count == 4);
    assert(strcmp(snap.question_choices[0], "Iron") == 0);
    printf("GET_QUESTION stores prompt and choices\n");

    reply(CMD_SUBMIT_ANSWER,
          "{\"status\":200,\"msg\":\"Correct.\",\"data\":{"
          "\"correct\":1,\"site_id\":1,\"resource\":\"wood\",\"yield_per_tick\":30}}");
    assert(strcmp(snap.mines[0].state, "active") == 0);
    assert(strcmp(snap.mines[0].miner, "ann") == 0);
    assert(snap.question_known == 0);
    assert(snap.question_id[0] == '\0');
    printf("SUBMIT_ANSWER updates the mine and clears the question\n");

    reply(CMD_BUY_ITEM,
          "{\"status\":200,\"msg\":\"Purchase complete.\",\"data\":{"
          "\"item\":\"ballista\",\"stock\":2,"
          "\"resources\":{\"wood\":0,\"stone\":0,\"iron\":0,\"gold\":5}}}");
    assert(snap.stock[ITEM_BALLISTA] == 2);
    assert(snap.wood == 0);
    assert(snap.gold == 5);
    assert(snap.standings[0].wood == 0);
    printf("BUY_ITEM updates owned stock and my totals\n");

    feed("{\"event\":\"CASTLE_UPDATED\",\"payload\":{\"action\":\"equip\","
         "\"msg\":\"Team Beta added a wall to Castle 2.\","
         "\"castle\":{\"castle_id\":2,\"owner_team_id\":2,\"revision\":10,"
         "\"def_layers\":[{\"item\":\"wood_wall\",\"def\":1000}]}}}");
    assert(snap.castles[1].layer_count == 1);
    assert(snap.toast_kind == TOAST_INFO);
    assert(strcmp(snap.toast, "Team Beta added a wall to Castle 2.") == 0);

    feed("{\"event\":\"CASTLE_UPDATED\",\"payload\":{\"action\":\"attack\","
         "\"msg\":\"Team Alpha broke the outer wall of Team Beta's Castle 2.\","
         "\"castle\":{\"castle_id\":2,\"owner_team_id\":2,\"revision\":11,"
         "\"question_open\":true,\"def_layers\":[]}}}");
    assert(snap.castles[1].question_open);
    assert(strcmp(snap.toast, "Team Alpha broke the outer wall of Team Beta's Castle 2.") == 0);

    feed("{\"event\":\"CASTLE_OCCUPIED\",\"payload\":{\"previous_owner_team_id\":2,"
         "\"msg\":\"Team Alpha captured Castle 2 from Team Beta.\","
         "\"castle\":{\"castle_id\":2,\"owner_team_id\":1,\"revision\":12,\"def_layers\":[]}}}");
    assert(snap.castles[1].owner_team_id == 1);
    assert(strcmp(snap.toast, "Team Alpha captured Castle 2 from Team Beta.") == 0);

    feed("{\"event\":\"CASTLE_UPDATED\",\"payload\":{\"action\":\"attack\","
         "\"msg\":\"Team Alpha broke the outer wall of Team Beta's Castle 2.\","
         "\"castle\":{\"castle_id\":2,\"owner_team_id\":2,\"revision\":11,\"def_layers\":[]}}}");
    assert(snap.castles[1].owner_team_id == 1);
    assert(strcmp(snap.toast, "Team Alpha captured Castle 2 from Team Beta.") == 0);
    printf("Castle events announce equip, attack, and capture and ignore stale updates\n");

    feed("{\"event\":\"CASTLE_UPDATED\",\"payload\":{\"castle\":{\"castle_id\":3,"
         "\"owner_team_id\":2,\"revision\":17,\"question_open\":true,\"def_layers\":[]}}}");
    reply(CMD_GET_QUESTION,
          "{\"status\":200,\"data\":{\"scope\":\"castle\",\"castle_id\":3,"
          "\"question_id\":\"castle:3:17\",\"prompt\":\"What is 1 + 1?\",\"choices\":[\"1\",\"2\",\"3\",\"4\"]}}");
    assert(snap.question_castle == 3 && snap.question_known);
    reply(CMD_SUBMIT_ANSWER,
          "{\"status\":409,\"error\":\"CASTLE_ALREADY_CAPTURED\",\"msg\":\"Another team already captured the castle.\"}");
    assert(!snap.question_known && !snap.question_castle);
    assert(snap.toast_kind == TOAST_ERROR);
    assert(strcmp(snap.toast, "Another team already captured the castle.") == 0);

    reply(CMD_GET_QUESTION,
          "{\"status\":403,\"error\":\"MINE_LOCKED\",\"msg\":\"This site is locked.\","
          "\"data\":{\"site_id\":3,\"unlock_at\":1700000120}}");
    assert(snap.mines_known == 1);
    assert(strcmp(snap.mines[2].state, "locked") == 0);
    assert(snap.mines[2].unlock_at == 1700000120);
    printf("MINE_LOCKED error still updates that site\n");

    feed("{\"event\":\"MATCH_RESULT\",\"payload\":{\"rankings\":["
         "{\"rank\":1,\"team_id\":1,\"team_name\":\"Alpha\",\"gold\":5,\"iron\":0,\"stone\":0,\"wood\":0},"
         "{\"rank\":1,\"team_id\":2,\"team_name\":\"Beta\",\"gold\":5,\"iron\":0,\"stone\":0,\"wood\":10},"
         "{\"rank\":3,\"team_id\":3,\"team_name\":\"Gamma\",\"gold\":0,\"iron\":0,\"stone\":0,\"wood\":90}"
         "]}}");
    assert(snap.screen == SCREEN_GAME);
    assert(snap.match_over == 1);
    assert(snap.lobby_is_running == 0);
    assert(snap.standing_count == 3);
    assert(snap.standings[0].rank == 1);
    assert(snap.standings[1].rank == 1);
    assert(snap.standings[2].rank == 3);
    printf("MATCH_RESULT stays on the match screen with server ranks\n");

    view_finish_to_lobby();
    view_copy(&snap);
    assert(snap.screen == SCREEN_LOBBY);
    assert(snap.match_over == 0);
    printf("ALL GAME VIEW CHECKS PASSED\n");
    return 0;
}
