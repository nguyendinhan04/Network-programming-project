// =============================================================================
// File   : server/modules/team.h
// Author : TV2 (Quản lý đội chơi & Sảnh chờ)
// Purpose: Team management command handler declarations
// =============================================================================

#ifndef TEAM_H
#define TEAM_H

#include "../../common/cJSON.h"
#include "../session.h"

/** Lobby lifecycle handlers. */
void handle_list_lobbies(ClientSession *session, cJSON *data);
void handle_create_lobby(ClientSession *session, cJSON *data);
void handle_join_lobby(ClientSession *session, cJSON *data);
void handle_leave_lobby(ClientSession *session, cJSON *data);

/** Create a new team. Caller becomes leader. */
void handle_create_team(ClientSession *session, cJSON *data);

/** Disband the team (leader only). */
void handle_disband_team(ClientSession *session, cJSON *data);

/** List all teams in the lobby. */
void handle_list_teams(ClientSession *session, cJSON *data);

/** List members of a team. */
void handle_list_members(ClientSession *session, cJSON *data);

/** Non-leader requests to join a team. */
void handle_request_join(ClientSession *session, cJSON *data);

/** Leader approves a pending join request. */
void handle_approve_join(ClientSession *session, cJSON *data);

/** Leader invites a player by username. */
void handle_invite_player(ClientSession *session, cJSON *data);

/** Invited player accepts or declines the invite. */
void handle_respond_invite(ClientSession *session, cJSON *data);

/** Current user leaves their team voluntarily. */
void handle_leave_team(ClientSession *session, cJSON *data);

/** Leader kicks a member from the team. */
void handle_kick_member(ClientSession *session, cJSON *data);

/** A team member updates their own ready state. */
void handle_toggle_ready(ClientSession *session, cJSON *data);

/** Remove a disconnected user from the pre-game lobby. */
void team_handle_disconnect(ClientSession *session);

#endif /* TEAM_H */
