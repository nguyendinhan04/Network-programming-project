// =============================================================================
// File   : server/game_state.h
// Author : TV1 (Hạ tầng mạng) - shared with TV2, TV3, TV4
// Purpose: Central game-state structs and global singleton declaration
// =============================================================================

#ifndef GAME_STATE_H
#define GAME_STATE_H

#include <time.h>
#include <pthread.h>
#include "../common/protocol.h"

#define MAX_PENDING_TEAM_ACTIONS 128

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
// Mine node
// ---------------------------------------------------------------------------

typedef struct {
    int          node_id;
    int          team_id_owner;    /* -1 = unclaimed */
    int          is_locked;        /* 1 = locked (cooldown active) */
    time_t       unlock_at;
    ResourceType resource_type;
} MineNode;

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
} Castle;

// ---------------------------------------------------------------------------
// Team
// ---------------------------------------------------------------------------

typedef struct {
    int     team_id;
    char    team_name[32];
    char    members[MAX_MEMBERS_PER_TEAM][32]; /* usernames */
    int     member_ready[MAX_MEMBERS_PER_TEAM];
    int     member_count;
    int     leader_idx;      /* index into members[] */
    Resources resources;
    int     is_ready;        /* 1 = ready to start */
} Team;

// ---------------------------------------------------------------------------
// Global game state (singleton)
// ---------------------------------------------------------------------------

typedef struct {
    Team            teams[MAX_TEAMS];
    int             team_count;
    JoinRequest     join_requests[MAX_PENDING_TEAM_ACTIONS];
    TeamInvitation  invitations[MAX_PENDING_TEAM_ACTIONS];
    int             next_team_id;
    int             next_request_id;
    int             next_invite_id;
    MineNode        mines[6];
    Castle          castles[3];
    int             is_running;
    time_t          start_time;
    pthread_mutex_t state_mutex;
} GameState;

/** Global singleton - defined in server/main.c */
extern GameState g_game_state;

#endif /* GAME_STATE_H */
