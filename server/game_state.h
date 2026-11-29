// =============================================================================
// File   : server/game_state.h
// Author : TV1 (Hạ tầng mạng) - shared with TV2, TV3, TV4
// Purpose: Central game-state structs and global singleton declaration
// =============================================================================

#ifndef GAME_STATE_H
#define GAME_STATE_H

#include <stdint.h>
#include <time.h>
#include <pthread.h>
#include "../common/protocol.h"

#define MAX_PENDING_TEAM_ACTIONS 128
#define LOBBY_NAME_LEN 32

typedef struct {
    int  request_id;
    int  team_id;
    char username[32];
    int  active;
} JoinRequest;

typedef struct {
    int  invite_id;
    int  team_id;
    char username[32];
    int  active;
} TeamInvitation;

// ---------------------------------------------------------------------------
// Private mine site (one copy of 6 sites per team — not contested)
// ---------------------------------------------------------------------------

typedef struct {
    int          site_id;      /* 1..MINE_COUNT */
    int          miner_idx;    /* index into Team.members[], -1 = nobody */
    int          has_target;   /* 1 = producing `target` */
    ResourceType target;       /* valid only when has_target == 1 */
    time_t       unlock_at;    /* 0 = not locked; > now = locked until then */
    time_t       next_yield_at;/* 0 = no credit scheduled; else credit once at this time */
} TeamMine;

// ---------------------------------------------------------------------------
// Castle defense layer
// ---------------------------------------------------------------------------

typedef struct {
    char item_name[32];
    int  def_value;
} DefLayer;

// ---------------------------------------------------------------------------
// Castle
// ---------------------------------------------------------------------------

#define MAX_DEF_LAYERS 8

typedef struct {
    int      castle_id;
    int      owner_team_id;   /* -1 = neutral */
    int      def_total;
    DefLayer def_layers[MAX_DEF_LAYERS];
    int      def_layer_count;
    int      active_question_id; /* TV4: current castle question, -1 if unset */
    int      gold_owner_id;      /* owner the gold schedule belongs to, -1 if none */
    uint64_t revision;           /* TV4: current public state revision */
    uint64_t captured_revision;  /* last question revision that led to a capture */
    int      capturing_team_id;
    time_t   next_gold_at;       /* 0 = no gold scheduled; else first/next credit */
} Castle;

// ---------------------------------------------------------------------------
// Lobby
// ---------------------------------------------------------------------------

typedef struct {
    int      lobby_id;
    char     lobby_name[LOBBY_NAME_LEN];
    char     owner_username[32];
    int      is_running;
    time_t   start_time;
    time_t   end_time;
    Castle   castles[CASTLE_COUNT];
} Lobby;

// ---------------------------------------------------------------------------
// Team
// ---------------------------------------------------------------------------

typedef struct {
    int     team_id;
    int     lobby_id;
    char    team_name[32];
    char    members[MAX_MEMBERS_PER_TEAM][32]; /* usernames */
    int     member_ready[MAX_MEMBERS_PER_TEAM];
    int     member_count;
    int     leader_idx;      /* index into members[] */
    Resources resources;
    int     stock[ITEM_COUNT];          /* walls and weapons bought, not yet used */
    TeamMine mines[MINE_COUNT];         /* private sites; not shared with other teams */
    int     is_ready;        /* 1 = ready to start. TV2 sets this; TV3 only reads it */
} Team;

// ---------------------------------------------------------------------------
// Global game state (singleton)
// ---------------------------------------------------------------------------

typedef struct {
    Lobby          *lobbies;
    int             lobby_count;
    int             lobby_capacity;
    Team           *teams;
    int             team_count;
    int             team_capacity;
    JoinRequest     join_requests[MAX_PENDING_TEAM_ACTIONS];
    TeamInvitation  invitations[MAX_PENDING_TEAM_ACTIONS];
    int             next_lobby_id;
    int             next_team_id;
    int             next_request_id;
    int             next_invite_id;
    pthread_mutex_t state_mutex;
} GameState;

/** Global singleton - defined in server/main.c */
extern GameState g_game_state;

/* These helpers are called while state_mutex is held. */
Lobby *game_state_find_lobby(int lobby_id);
Team *game_state_find_team(int team_id);
int game_state_team_count_for_lobby(int lobby_id);
void game_state_release_dynamic_state(void);

#endif /* GAME_STATE_H */
