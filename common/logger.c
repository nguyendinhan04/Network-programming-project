// =============================================================================
// File   : common/logger.c
// Author : TV1 (Hạ tầng mạng)
// Purpose: Thread-safe structured event logger with dual output (Console + File)
// =============================================================================

#include "logger.h"
#include <stdio.h>
#include <stdlib.h>
#include <stdarg.h>
#include <time.h>
#include <string.h>
#include <pthread.h>

static FILE *s_log_fp = NULL;
static pthread_mutex_t s_log_mutex = PTHREAD_MUTEX_INITIALIZER;

static const char *level_str[] = {
    "DEBUG", "INFO", "ACTION", "WARNING", "ERROR"
};

// ANSI color codes cho màn hình Console
#define COLOR_RESET   "\033[0m"
#define COLOR_DEBUG   "\033[0;36m"  // Cyan
#define COLOR_INFO    "\033[0;32m"  // Green
#define COLOR_ACTION  "\033[1;35m"  // Magenta
#define COLOR_WARNING "\033[1;33m"  // Yellow
#define COLOR_ERROR   "\033[1;31m"  // Red

static const char *level_color[] = {
    COLOR_DEBUG, COLOR_INFO, COLOR_ACTION, COLOR_WARNING, COLOR_ERROR
};

void logger_init(const char *log_file_path) {
    pthread_mutex_lock(&s_log_mutex);

    if (s_log_fp != NULL) {
        fclose(s_log_fp);
        s_log_fp = NULL;
    }

    if (log_file_path != NULL && strlen(log_file_path) > 0) {
        s_log_fp = fopen(log_file_path, "a"); // Ghi nối tiếp (append mode)
        if (s_log_fp == NULL) {
            fprintf(stderr, "[LOGGER WARNING] Không thể mở file log: %s. Chỉ ghi ra màn hình console.\n", log_file_path);
        }
    }

    pthread_mutex_unlock(&s_log_mutex);
}

void logger_close(void) {
    pthread_mutex_lock(&s_log_mutex);

    if (s_log_fp != NULL) {
        fflush(s_log_fp);
        fclose(s_log_fp);
        s_log_fp = NULL;
    }

    pthread_mutex_unlock(&s_log_mutex);
}

void log_event(LogLevel level, const char *client_ip,
               const char *username, const char *format, ...) {
    // 1. Lấy timestamp hiện tại định dạng YYYY-MM-DD HH:MM:SS
    time_t now = time(NULL);
    struct tm tm_info;
#if defined(_WIN32)
    localtime_s(&tm_info, &now);
#else
    localtime_r(&now, &tm_info);
#endif

    char time_buf[32];
    strftime(time_buf, sizeof(time_buf), "%Y-%m-%d %H:%M:%S", &tm_info);

    // Chuẩn hóa IP và Username nếu là NULL
    const char *ip_str = (client_ip && strlen(client_ip) > 0) ? client_ip : "SYSTEM";
    const char *user_str = (username && strlen(username) > 0) ? username : "-";
    int lvl_idx = (level >= LOG_DEBUG && level <= LOG_ERROR) ? level : LOG_INFO;

    // 2. Format chuỗi message từ format string và va_list
    char msg_buf[1024];
    va_list args;
    va_start(args, format);
    vsnprintf(msg_buf, sizeof(msg_buf), format, args);
    va_end(args);

    // 3. Khóa mutex để đảm bảo thread-safe khi ghi
    pthread_mutex_lock(&s_log_mutex);

    // Ghi ra Console (có mã màu ANSI)
    FILE *console_stream = (level >= LOG_WARNING) ? stderr : stdout;
    fprintf(console_stream, "[%s] %s[%-7s]%s [%s] [%s] %s\n",
            time_buf,
            level_color[lvl_idx],
            level_str[lvl_idx],
            COLOR_RESET,
            ip_str,
            user_str,
            msg_buf);
    fflush(console_stream);

    // Ghi ra File log (chữ thuần không có mã màu ANSI)
    if (s_log_fp != NULL) {
        fprintf(s_log_fp, "[%s] [%-7s] [%s] [%s] %s\n",
                time_buf,
                level_str[lvl_idx],
                ip_str,
                user_str,
                msg_buf);
        fflush(s_log_fp); // Đẩy ngay xuống đĩa tránh mất log khi crash
    }

    pthread_mutex_unlock(&s_log_mutex);
}
