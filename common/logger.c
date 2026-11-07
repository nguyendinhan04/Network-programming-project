// =============================================================================
// File   : common/logger.c
// Author : TV1 (Hạ tầng mạng)
// Purpose: Implementation stubs for logger
// =============================================================================

#include "logger.h"
#include <stdio.h>
#include <stdarg.h>
#include <time.h>

static FILE *s_log_fp = NULL;

static const char *level_str[] = {
    "DEBUG", "INFO", "ACTION", "WARNING", "ERROR"
};

void logger_init(const char *log_file_path) {
    // TODO: implement - open file, set s_log_fp
    (void)log_file_path;
}

void logger_close(void) {
    // TODO: implement - fflush + fclose s_log_fp
}

void log_event(LogLevel level, const char *client_ip,
               const char *username, const char *format, ...) {
    // TODO: implement
    // Format: [TIMESTAMP] [LEVEL] [ip] [user] message
    (void)level; (void)client_ip; (void)username; (void)format;
    (void)level_str; (void)s_log_fp;
}
