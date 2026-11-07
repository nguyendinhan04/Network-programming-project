// =============================================================================
// File   : common/logger.h
// Author : TV1 (Hạ tầng mạng)
// Purpose: Structured event logger with log-level filtering
// =============================================================================

#ifndef LOGGER_H
#define LOGGER_H

// ---------------------------------------------------------------------------
// Log levels
// ---------------------------------------------------------------------------

typedef enum {
    LOG_DEBUG = 0,
    LOG_INFO,
    LOG_ACTION,   /* user-initiated game actions */
    LOG_WARNING,
    LOG_ERROR
} LogLevel;

// ---------------------------------------------------------------------------
// API
// ---------------------------------------------------------------------------

/**
 * Open (or create) the log file at `log_file_path`.
 * Must be called once before any log_event() calls.
 */
void logger_init(const char *log_file_path);

/** Flush and close the log file. */
void logger_close(void);

/**
 * Write a formatted log entry.
 * @param level      Severity level.
 * @param client_ip  IP address of the originating client (may be NULL).
 * @param username   Authenticated username (may be NULL or "?").
 * @param format     printf-style format string.
 */
void log_event(LogLevel level, const char *client_ip,
               const char *username, const char *format, ...);

// ---------------------------------------------------------------------------
// Convenience macros
// ---------------------------------------------------------------------------
#define LOG_DEBUG_EV(ip, user, fmt, ...)   log_event(LOG_DEBUG,   ip, user, fmt, ##__VA_ARGS__)
#define LOG_INFO_EV(ip, user, fmt, ...)    log_event(LOG_INFO,    ip, user, fmt, ##__VA_ARGS__)
#define LOG_ACTION_EV(ip, user, fmt, ...)  log_event(LOG_ACTION,  ip, user, fmt, ##__VA_ARGS__)
#define LOG_WARN_EV(ip, user, fmt, ...)    log_event(LOG_WARNING, ip, user, fmt, ##__VA_ARGS__)
#define LOG_ERROR_EV(ip, user, fmt, ...)   log_event(LOG_ERROR,   ip, user, fmt, ##__VA_ARGS__)

#endif /* LOGGER_H */
