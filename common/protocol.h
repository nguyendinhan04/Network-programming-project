// =============================================================================
// File   : common/protocol.h
// Author : TV1 (Hạ tầng mạng)
// Purpose: Shared constants, enums, structs, and command/event definitions
// =============================================================================

#ifndef PROTOCOL_H
#define PROTOCOL_H

// ---------------------------------------------------------------------------
// Server / buffer limits
// ---------------------------------------------------------------------------
#define MAX_CLIENTS           64
#define BUFFER_SIZE           8192
#define LIST_LOBBIES_DEFAULT_LIMIT 20
#define LIST_LOBBIES_MAX_LIMIT     20
#define TOKEN_LEN             37    /* UUID4 string: 36 chars + '\0' */
#define MAX_TEAMS             8
#define MAX_MEMBERS_PER_TEAM  3
#define TICK_SCAN_SEC         1     /* one thread wakes and scans due yields */
#define TICK_INTERVAL_SEC     30    /* gap between two credits of the same site or castle */
#define MAX_DEF_LAYERS        8
#define GAME_DURATION_SEC     (4 * 3600)
#define MINE_COUNT            6
#define CASTLE_COUNT          3
#define MINE_LOCK_SEC         120
#define YIELD_WOOD            30
#define YIELD_STONE           15
#define YIELD_IRON            5
#define YIELD_GOLD            5

// ---------------------------------------------------------------------------
// HTTP-inspired status codes
// ---------------------------------------------------------------------------
#define STATUS_OK             200
#define STATUS_BAD_REQUEST    400
#define STATUS_UNAUTHORIZED   401
#define STATUS_FORBIDDEN      403
#define STATUS_NOT_FOUND      404
#define STATUS_CONFLICT       409
#define STATUS_ERROR          500

/* Machine-readable codes on non-200 replies. Field name is "error". */
#define ERR_SERVER_FULL                 "SERVER_FULL"
#define ERR_PAYLOAD_TOO_LARGE           "PAYLOAD_TOO_LARGE"
#define ERR_JSON_SYNTAX_ERROR           "JSON_SYNTAX_ERROR"
#define ERR_INVALID_CMD                 "INVALID_CMD"
#define ERR_UNSUPPORTED_CMD             "UNSUPPORTED_CMD"
#define ERR_AUTH_REQUIRED               "AUTH_REQUIRED"
#define ERR_INVALID_TOKEN               "INVALID_TOKEN"
#define ERR_NOT_TEAM_LEADER             "NOT_TEAM_LEADER"
#define ERR_MATCH_NOT_RUNNING           "MATCH_NOT_RUNNING"
#define ERR_NOT_IMPLEMENTED             "NOT_IMPLEMENTED"
#define ERR_INVALID_DATA                "INVALID_DATA"
#define ERR_MISSING_CREDENTIALS         "MISSING_CREDENTIALS"
#define ERR_INVALID_CREDENTIALS_FORMAT  "INVALID_CREDENTIALS_FORMAT"
#define ERR_USERNAME_EXISTS             "USERNAME_EXISTS"
#define ERR_DATABASE_ERROR              "DATABASE_ERROR"
#define ERR_SESSION_ALREADY_LOGGED_IN   "SESSION_ALREADY_LOGGED_IN"
#define ERR_INVALID_CREDENTIALS         "INVALID_CREDENTIALS"
#define ERR_ALREADY_LOGGED_IN           "ALREADY_LOGGED_IN"
#define ERR_INVALID_SESSION             "INVALID_SESSION"
/* Machine-readable codes on non-200 economy replies. Field name is "error". */
#define ERR_INVALID_LOBBY_NAME      "INVALID_LOBBY_NAME"
#define ERR_MISSING_TEAM_NAME       "MISSING_TEAM_NAME"
#define ERR_INVALID_TEAM_NAME       "INVALID_TEAM_NAME"
#define ERR_NOT_IN_LOBBY            "NOT_IN_LOBBY"
#define ERR_LOBBY_NOT_FOUND         "LOBBY_NOT_FOUND"
#define ERR_NOT_LOBBY_OWNER         "NOT_LOBBY_OWNER"
#define ERR_MATCH_ALREADY_STARTED   "MATCH_ALREADY_STARTED"
#define ERR_NOT_ENOUGH_TEAMS        "NOT_ENOUGH_TEAMS"
#define ERR_PLAYER_WITHOUT_TEAM     "PLAYER_WITHOUT_TEAM"
#define ERR_TEAM_NOT_READY          "TEAM_NOT_READY"
#define ERR_START_PAYLOAD_FAILED    "START_PAYLOAD_FAILED"
#define ERR_INVALID_REQUEST         "INVALID_REQUEST"
#define ERR_MISSING_SCOPE           "MISSING_SCOPE"
#define ERR_INVALID_SCOPE           "INVALID_SCOPE"
#define ERR_MISSING_SITE            "MISSING_SITE"
#define ERR_INVALID_SITE            "INVALID_SITE"
#define ERR_QUESTION_UNAVAILABLE    "QUESTION_UNAVAILABLE"
#define ERR_NOT_IN_TEAM             "NOT_IN_TEAM"
#define ERR_NOT_TEAM_MEMBER         "NOT_TEAM_MEMBER"
#define ERR_MINE_LOCKED             "MINE_LOCKED"
#define ERR_SITE_TAKEN              "SITE_TAKEN"
#define ERR_MISSING_ANSWER          "MISSING_ANSWER"
#define ERR_INVALID_QUESTION_ID     "INVALID_QUESTION_ID"
#define ERR_INVALID_ANSWER          "INVALID_ANSWER"
#define ERR_QUESTION_NOT_FOUND      "QUESTION_NOT_FOUND"
#define ERR_MISSING_ITEM            "MISSING_ITEM"
#define ERR_INVALID_ITEM            "INVALID_ITEM"
#define ERR_INSUFFICIENT_RESOURCES  "INSUFFICIENT_RESOURCES"
#define ERR_RESPONSE_FAILED         "RESPONSE_FAILED"

// ---------------------------------------------------------------------------
// Enums
// ---------------------------------------------------------------------------

/** State of a connected client session */
typedef enum {
    STATE_UNAUTHENTICATED = 0,
    STATE_LOBBY,
    STATE_IN_TEAM,
    STATE_IN_GAME
} UserState;

/** Role of a user within their team */
typedef enum {
    ROLE_MEMBER = 0,
    ROLE_LEADER
} UserRole;

/** Types of gatherable resources */
typedef enum {
    RES_WOOD = 0,
    RES_STONE,
    RES_IRON,
    RES_GOLD
} ResourceType;

/** Shop items. Walls are equipped by TV4; weapons are consumed by TV4. */
typedef enum {
    ITEM_FENCE = 0,
    ITEM_WOOD_WALL,
    ITEM_STONE_WALL,
    ITEM_LEGEND_WALL,
    ITEM_BALLISTA,
    ITEM_CATAPULT,
    ITEM_CANNON,
    ITEM_COUNT
} ItemId;

// ---------------------------------------------------------------------------
// Structs
// ---------------------------------------------------------------------------

/** Aggregated resource bundle for a team */
typedef struct {
    int wood;
    int stone;
    int iron;
    int gold;
} Resources;

// ---------------------------------------------------------------------------
// Command string defines  (JSON "cmd" field values)
// ---------------------------------------------------------------------------
#define CMD_REGISTER        "REGISTER"
#define CMD_LOGIN           "LOGIN"
#define CMD_LOGOUT          "LOGOUT"
#define CMD_LIST_LOBBIES    "LIST_LOBBIES"
#define CMD_CREATE_LOBBY    "CREATE_LOBBY"
#define CMD_JOIN_LOBBY      "JOIN_LOBBY"
#define CMD_LEAVE_LOBBY     "LEAVE_LOBBY"
#define CMD_CREATE_TEAM     "CREATE_TEAM"
#define CMD_INVITE_PLAYER   "INVITE_PLAYER"
#define CMD_REQUEST_JOIN    "REQUEST_JOIN"
#define CMD_APPROVE_JOIN    "APPROVE_JOIN"
#define CMD_LEAVE_TEAM      "LEAVE_TEAM"
#define CMD_KICK_MEMBER     "KICK_MEMBER"
#define CMD_LIST_TEAMS      "LIST_TEAMS"
#define CMD_LIST_MEMBERS    "LIST_MEMBERS"
#define CMD_START_GAME      "START_GAME"
#define CMD_GET_QUESTION    "GET_QUESTION"
#define CMD_SUBMIT_ANSWER   "SUBMIT_ANSWER"
#define CMD_BUY_ITEM        "BUY_ITEM"
#define CMD_GET_RESOURCES   "GET_RESOURCES"
#define CMD_ATTACK_CASTLE   "ATTACK_CASTLE"
#define CMD_EQUIP_DEFENSE   "EQUIP_DEFENSE"
#define CMD_GET_CASTLE_INFO "GET_CASTLE_INFO"
#define CMD_DISBAND_TEAM    "DISBAND_TEAM"
#define CMD_RESPOND_INVITE  "RESPOND_INVITE"
#define CMD_TOGGLE_READY    "TOGGLE_READY"

// ---------------------------------------------------------------------------
// Server-to-client broadcast event names
// ---------------------------------------------------------------------------
#define EVENT_GAME_STARTED    "GAME_STARTED"
#define EVENT_RESOURCE_TICK   "RESOURCE_TICK"
#define EVENT_CASTLE_OCCUPIED "CASTLE_OCCUPIED"
#define EVENT_TEAM_INVITE     "TEAM_INVITE"
#define EVENT_TEAM_INVITE_RESULT "TEAM_INVITE_RESULT"
#define EVENT_MATCH_RESULT    "MATCH_RESULT"
#define EVENT_MINE_UPDATE     "MINE_UPDATE"
#define EVENT_TEAM_STOCK      "TEAM_STOCK"
#define EVENT_JOIN_REQUEST    "JOIN_REQUEST"
#define EVENT_JOIN_REQUEST_RESULT "JOIN_REQUEST_RESULT"
#define EVENT_JOIN_REQUEST_CANCELLED "JOIN_REQUEST_CANCELLED"
#define EVENT_TEAM_UPDATE     "TEAM_UPDATE"
#define EVENT_LOBBY_UPDATED  "LOBBY_UPDATED"

#endif /* PROTOCOL_H */
