// log.h - leveled logging to sdmc:/3ds/OpenCity3DS/log.txt (+ ring buffer of
// recent lines that can be dumped on fatal errors). Safe if the SD is missing.
#pragma once

typedef enum { LOG_DEBUG = 0, LOG_INFO, LOG_WARN, LOG_ERROR } LogLevel;

void log_init(void);
void log_shutdown(void);
void log_write(LogLevel lvl, const char* fmt, ...) __attribute__((format(printf, 2, 3)));
void log_flush(void);
int  log_sd_ok(void);               // 1 if the log file could be opened
const char* log_recent(int i);      // i = 0 newest .. LOG_RING-1, NULL if empty

#define LOG_RING 8
#define LOGD(...) log_write(LOG_DEBUG, __VA_ARGS__)
#define LOGI(...) log_write(LOG_INFO,  __VA_ARGS__)
#define LOGW(...) log_write(LOG_WARN,  __VA_ARGS__)
#define LOGE(...) log_write(LOG_ERROR, __VA_ARGS__)
