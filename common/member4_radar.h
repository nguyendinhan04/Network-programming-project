#ifndef MEMBER4_RADAR_H
#define MEMBER4_RADAR_H

#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>

/* TV4-only status values on the shared TCP response envelope. The reason
 * string identifies the specific rejection within a status group. */
enum {
    MEMBER4_STATUS_STALE = 460,
    MEMBER4_STATUS_ALREADY_CAPTURED = 461,
    MEMBER4_STATUS_WALL_STATE = 462,
    MEMBER4_STATUS_DEFENSE_LIMIT = 463,
    MEMBER4_STATUS_OUT_OF_STOCK = 464,
    MEMBER4_STATUS_INSUFFICIENT_ATK = 465,
    MEMBER4_STATUS_CASTLE_PERMISSION = 466,
    MEMBER4_STATUS_CASTLE_UNAVAILABLE = 560
};

/* cJSON represents wire integers as doubles. Keep revisions within the exact range. */
#define MEMBER4_MAX_REVISION UINT64_C(9007199254740991)
#define MEMBER4_EVENT_CASTLE_UPDATED "CASTLE_UPDATED"
#define MEMBER4_REASON_CASTLE_ALREADY_CAPTURED "CASTLE_ALREADY_CAPTURED"
#define MEMBER4_CASTLE_SCOPE "castle"
#define MEMBER4_QUESTION_ID_CAPACITY 32
#define MEMBER4_PROMPT_CAPACITY 160
#define MEMBER4_CHOICE_COUNT 4
#define MEMBER4_CHOICE_CAPACITY 48

/* TV4 derives an opening ID from the revision of an undefended castle. */
static inline void member4_question_id(char id[MEMBER4_QUESTION_ID_CAPACITY],
                                       int castle_id, uint64_t revision) {
    snprintf(id, MEMBER4_QUESTION_ID_CAPACITY, "castle:%d:%" PRIu64, castle_id, revision);
}

/* Localhost demo values. The regular game router authenticates sessions through
 * its existing login flow and never uses this fixture token. */
#define MEMBER4_RADAR_DEMO_PORT 8894
#define MEMBER4_RADAR_DEMO_TOKEN "member4-radar-demo"
#define MEMBER4_RADAR_DEMO_TEAM_ID 12
#define MEMBER4_RADAR_DEMO_RED_TOKEN "member4-radar-demo-red"
#define MEMBER4_RADAR_DEMO_RED_TEAM_ID 13

static inline int member4_parse_port(const char *arg) {
    char *end;
    long port = strtol(arg, &end, 10);
    return end != arg && *end == '\0' && port > 0 && port <= 65535 ? (int)port : 0;
}

#endif
