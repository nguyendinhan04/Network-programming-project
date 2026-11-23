#include <stdio.h>
#include <stdlib.h>

#include "combat_data.h"

/* The TV4 build compiles the original entry point with this name. Preflight
 * can abort before listening even though TV3's prepare hook returns void. */
int member4_base_server_main(int argc, char **argv);

int main(int argc, char **argv) {
    if (!member4_load_questions(MEMBER4_QUESTION_FILE)) {
        fprintf(stderr, "Cannot start: invalid or missing castle questions in %s.\n",
                MEMBER4_QUESTION_FILE);
        return EXIT_FAILURE;
    }
    return member4_base_server_main(argc, argv);
}
