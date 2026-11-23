#ifndef MEMBER4_COMBAT_DATA_H
#define MEMBER4_COMBAT_DATA_H

#include <stdbool.h>
#include "../../common/protocol.h"

#define MEMBER4_QUESTION_FILE "server/member4/castle_questions.json"

typedef struct {
    const char *name;
    int defense;
    int attack;
} CombatItem;

/* Load and validate the private question bank before starting game threads.
 * A failed load leaves any previously loaded bank intact. */
bool member4_load_questions(const char *path);

/* The table is indexed by the same ItemId that indexes Team.stock. */
const CombatItem *member4_combat_item(ItemId item);

#endif
