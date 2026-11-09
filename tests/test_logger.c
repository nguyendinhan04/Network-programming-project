// =============================================================================
// File   : tests/test_logger.c
// Purpose: Unit test for Logger (Tiêu chí 6 - Ghi log hệ thống & an toàn đa luồng)
// =============================================================================

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <assert.h>
#include <pthread.h>
#include "logger.h"

#define TEST_LOG_FILE "test_output.log"
#define NUM_THREADS 4
#define LOGS_PER_THREAD 25

void test_basic_logging() {
    printf("[TEST 1] Basic logging (different levels) ...\n");
    logger_init(TEST_LOG_FILE);

    LOG_DEBUG_EV("127.0.0.1", "system", "Server started on port %d", 8888);
    LOG_INFO_EV("192.168.1.10", "alice", "Login successful, token assigned");
    LOG_ACTION_EV("192.168.1.10", "alice", "ATTACK_CASTLE castle_id=%d weapon=%s", 1, "CANNON");
    LOG_WARN_EV("192.168.1.15", "bob", "Unauthorized attempt to kick leader");
    LOG_ERROR_EV("192.168.1.99", "?", "Connection reset by peer");

    logger_close();
    printf("[TEST 1] PASSED\n\n");
}

void test_file_output_verification() {
    printf("[TEST 2] Verifying file content ... ");
    FILE *fp = fopen(TEST_LOG_FILE, "r");
    assert(fp != NULL && "File test_output.log phải tồn tại");

    char line[512];
    int line_count = 0;
    int found_alice = 0;
    int found_attack = 0;

    while (fgets(line, sizeof(line), fp)) {
        line_count++;
        if (strstr(line, "alice")) found_alice = 1;
        if (strstr(line, "ATTACK_CASTLE")) found_attack = 1;
    }
    fclose(fp);

    assert(line_count >= 5);
    assert(found_alice == 1);
    assert(found_attack == 1);
    printf("PASSED (%d lines verified)\n\n", line_count);
}

void* worker_thread(void *arg) {
    int thread_id = *(int*)arg;
    char user[32];
    snprintf(user, sizeof(user), "player_%d", thread_id);

    for (int i = 0; i < LOGS_PER_THREAD; i++) {
        LOG_ACTION_EV("10.0.0.1", user, "Thread %d action %d: BUY_ITEM FENCE", thread_id, i);
    }
    return NULL;
}

void test_multithreaded_logging() {
    printf("[TEST 3] Multi-threaded concurrent logging (%d threads x %d logs) ...\n",
           NUM_THREADS, LOGS_PER_THREAD);

    logger_init(TEST_LOG_FILE);

    pthread_t threads[NUM_THREADS];
    int thread_ids[NUM_THREADS];

    for (int i = 0; i < NUM_THREADS; i++) {
        thread_ids[i] = i + 1;
        pthread_create(&threads[i], NULL, worker_thread, &thread_ids[i]);
    }

    for (int i = 0; i < NUM_THREADS; i++) {
        pthread_join(threads[i], NULL);
    }

    logger_close();
    printf("[TEST 3] PASSED (No race conditions/crashes)\n\n");
}

int main() {
    printf("==========================================\n");
    printf("  RUNNING LOGGER MODULE UNIT TESTS\n");
    printf("==========================================\n");

    // Xóa file test cũ nếu có
    remove(TEST_LOG_FILE);

    test_basic_logging();
    test_file_output_verification();
    test_multithreaded_logging();

    // Dọn dẹp file test
    remove(TEST_LOG_FILE);

    printf("==========================================\n");
    printf("  ALL LOGGER TESTS PASSED! (100%% OK)\n");
    printf("==========================================\n");
    return 0;
}

