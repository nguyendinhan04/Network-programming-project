#define _POSIX_C_SOURCE 200809L
#include <stdio.h>
#include <stdlib.h>
#include <time.h>
#include <unistd.h>

/* Loaded only into the test server. The fixture advances server time while
 * letting the unmodified production ticker credit each real yield interval. */
time_t time(time_t *result) {
    const char *path = getenv("MEMBER4_TEST_CLOCK");
    FILE *clock = path ? fopen(path, "r") : NULL;
    long long value;
    if (!clock || fscanf(clock, "%lld", &value) != 1) {
        fprintf(stderr, "Could not read the TV4 test clock.\n");
        abort();
    }
    fclose(clock);
    if (result) *result = (time_t)value;
    return (time_t)value;
}

unsigned int sleep(unsigned int seconds) {
    if (seconds) {
        const struct timespec pause = {.tv_nsec = 20000000};
        nanosleep(&pause, NULL);
    }
    return 0;
}
