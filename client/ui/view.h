// =============================================================================
// File   : client/ui/view.h
// Purpose: Thread-safe snapshot the Raylib UI reads. The receiver thread
//          writes it. The window thread copies it once per frame and draws
//          the copy. Nothing in here sends bytes on the socket.
// =============================================================================

#ifndef UI_VIEW_H
#define UI_VIEW_H

#include "../../common/cJSON.h"
#include "../../common/protocol.h"
#include <stdint.h>
#include <time.h>

#define TOAST_INFO     0
#define TOAST_ERROR    1
#define TOAST_UNWIRED  2

typedef enum {
    SCREEN_LOGIN = 0,
    SCREEN_LOBBY,
    SCREEN_GAME
} ScreenId;

typedef struct {
    int  lobby_id;
    char lobby_name[32];
    char owner[32];
    int  team_count;
    int  player_count;
    char status[16];
} LobbyRow;

typedef struct {
    char username[32];
    int  is_leader;
    int  ready;
} TeamMemberRow;

typedef struct {
    int  team_id;
    int  lobby_id;
    char team_name[32];
    char leader[32];
    int  member_count;
    TeamMemberRow members[MAX_MEMBERS_PER_TEAM];
    int  roster_count;
    int  members_loaded;
    int  is_ready;
    int  wood;
    int  stone;
    int  iron;
    int  gold;
} TeamRow;

typedef struct {
    int    site_id;
    char   state[16];
    char   resource[16];
    char   miner[32];
    time_t unlock_at;
} MineView;

typedef struct {
    int  castle_id;
    int  owner_team_id;
    int  def_total;
    char owner_name[32];
    uint64_t revision;     /* zero until a snapshot arrives */
    int question_open;
    int layer_count;
    struct {
        char item[32];
        int defense;
    } layers[MAX_DEF_LAYERS];
} CastleView;

/* Match totals. Separate from lobby TeamRow so a resource push cannot wipe ready state. */
typedef struct {
    int  rank;              /* 0 until MATCH_RESULT assigns a competition rank */
    int  team_id;
    char team_name[32];
    int  wood;
    int  stone;
    int  iron;
    int  gold;
    int  delta_wood;
    int  delta_stone;
    int  delta_iron;
    int  delta_gold;
} StandingRow;

/*
 * Fields named *_known stay 0 until a later change parses a real payload.
 * Screens must print "--" / "No data" while the flag is 0, even if the
 * numbers are zero. Zero would look like a live empty match.
 */
typedef struct {
    ScreenId screen;
    int      logged_in;
    int      link_up;
    char     username[32];
    char     pending[32];       /* command name waiting for a reply, or "" */
    char     toast[256];
    int      toast_kind;

    int      my_lobby_id;
    char     my_lobby_name[32];
    char     lobby_owner[32];
    int      selected_lobby_id;
    LobbyRow lobbies[MAX_CLIENTS];
    int      lobby_count;
    int      lobbies_known;
    int      lobby_page_offset;
    int      lobby_page_limit;
    int      lobby_total;
    int      lobby_page_has_more;

    int my_team_id;
    int selected_team_id;
    int my_team_ready;
    int my_team_leader;
    int lobby_is_running;
    int      incoming_request_id;
    char     incoming_requester[32];
    int      incoming_invite_id;
    char     incoming_inviter[32];
    int wood;
    int stone;
    int iron;
    int gold;
    int resources_known;
    int delta_wood;
    int delta_stone;
    int delta_iron;
    int delta_gold;
    int delta_known;

    TeamRow teams[MAX_TEAMS];
    int     team_count;
    int     teams_known;

    StandingRow standings[MAX_TEAMS];
    int         standing_count;
    int         standings_known;
    int         match_over;
    time_t      match_start;          /* server clock from GAME_STARTED */
    int         match_clock_known;
    int         match_elapsed_frozen; /* 1 after MATCH_RESULT */
    long        match_elapsed_sec;

    int  question_known;
    int  question_site;
    int  question_castle;
    char question_id[40];
    char question_prompt[256];
    char question_choices[4][96];
    int  question_count;

    int stock[ITEM_COUNT];
    int stock_known;

    MineView mines[MINE_COUNT];
    int      mines_known;

    CastleView castles[CASTLE_COUNT];
} ClientView;

void view_init(void);
void view_copy(ClientView *out);

void view_set_toast(const char *msg, int kind);
void view_set_screen(ScreenId screen);
void view_set_link(int up);

/* Falling edge only: a live link that drops becomes a toast. */
void view_observe_link(int up);

/* Local navigation. Does not send LOGOUT. */
void view_leave_local(void);

/* Leave the final-standings overlay and return to the lobby. Sends nothing. */
void view_finish_to_lobby(void);

/* Returns 0 when a command is already waiting. */
int  view_begin_command(const char *cmd);
int view_take_team_refresh_request(void);
void view_end_command(void);

/*
 * Receiver-thread entry. `msg` is borrowed and must not be freed here.
 * Does not draw. Applies auth, lobby, team, and match messages.
 */
void view_on_message(cJSON *msg);

#endif /* UI_VIEW_H */
