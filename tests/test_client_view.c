#include "../client/ui/view.h"

#include <assert.h>
#include <stdio.h>
#include <string.h>

static void deliver(const char *json) {
    cJSON *message = cJSON_Parse(json);
    assert(message != NULL);
    view_on_message(message);
    cJSON_Delete(message);
}

int main(void) {
    view_init();
    assert(view_begin_command(CMD_LOGIN));
    deliver("{\"status\":200,\"msg\":\"Logged in successfully\","
            "\"data\":{\"username\":\"alice\"}}");

    deliver("{\"event\":\"TEAM_UPDATE\",\"payload\":{"
            "\"team_id\":12,\"lobby_id\":3,\"team_name\":\"Phoenix\","
            "\"member_count\":2,\"is_ready\":false,\"action\":\"CREATED\","
            "\"members\":["
            "{\"username\":\"alice\",\"role\":\"LEADER\",\"ready\":true},"
            "{\"username\":\"bob\",\"role\":\"MEMBER\",\"ready\":false}]}}");

    ClientView view;
    view_copy(&view);
    assert(view.my_team_id == 12);
    assert(view.my_team_leader);
    assert(view.team_count == 1);
    assert(view.teams[0].members_loaded);
    assert(view.teams[0].roster_count == 2);
    assert(strcmp(view.teams[0].members[0].username, "alice") == 0);
    assert(view.teams[0].members[0].is_leader);
    assert(view.teams[0].members[0].ready);
    assert(strcmp(view.teams[0].members[1].username, "bob") == 0);

    deliver("{\"event\":\"TEAM_UPDATE\",\"payload\":{"
            "\"team_id\":12,\"lobby_id\":3,\"team_name\":\"Phoenix\","
            "\"member_count\":1,\"is_ready\":false,\"action\":\"MEMBER_KICKED\","
            "\"members\":["
            "{\"username\":\"alice\",\"role\":\"LEADER\",\"ready\":true}]}}");

    view_copy(&view);
    assert(view.teams[0].member_count == 1);
    assert(view.teams[0].roster_count == 1);
    assert(strcmp(view.teams[0].members[0].username, "alice") == 0);
    assert(view.my_team_id == 12);
    assert(strcmp(view.toast, "You were kicked from the team.") != 0);

    view_init();
    assert(view_begin_command(CMD_LOGIN));
    deliver("{\"status\":200,\"msg\":\"Logged in successfully\","
            "\"data\":{\"username\":\"bob\"}}");
    deliver("{\"event\":\"TEAM_UPDATE\",\"payload\":{"
            "\"team_id\":12,\"lobby_id\":3,\"team_name\":\"Phoenix\","
            "\"member_count\":2,\"is_ready\":false,\"action\":\"MEMBER_JOINED\","
            "\"members\":["
            "{\"username\":\"alice\",\"role\":\"LEADER\",\"ready\":true},"
            "{\"username\":\"bob\",\"role\":\"MEMBER\",\"ready\":false}]}}");
    deliver("{\"event\":\"TEAM_UPDATE\",\"payload\":{"
            "\"team_id\":12,\"lobby_id\":3,\"team_name\":\"Phoenix\","
            "\"member_count\":1,\"is_ready\":true,\"action\":\"MEMBER_KICKED\","
            "\"members\":["
            "{\"username\":\"alice\",\"role\":\"LEADER\",\"ready\":true}]}}");

    view_copy(&view);
    assert(view.my_team_id == -1);
    assert(strcmp(view.toast, "You were kicked from the team.") == 0);
    puts("Client team roster tests passed.");
    return 0;
}
