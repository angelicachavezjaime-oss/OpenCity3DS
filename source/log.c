// log.c - see log.h
#include "log.h"
#include <3ds.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>

#define LOG_DIR  "sdmc:/3ds/OpenCity3DS"
#define LOG_PATH LOG_DIR "/log.txt"

static FILE* s_file;
static char  s_ring[LOG_RING][96];
static int   s_head;   // next slot to write
static int   s_count;

void log_init(void)
{
    mkdir("sdmc:/3ds", 0777);   // EEXIST is fine
    mkdir(LOG_DIR, 0777);
    s_file = fopen(LOG_PATH, "a");
    LOGI("---- OpenCity3DS M1 start ----");
}

int log_sd_ok(void) { return s_file != NULL; }

void log_write(LogLevel lvl, const char* fmt, ...)
{
    static const char* tags[] = { "DBG", "INF", "WRN", "ERR" };
    char msg[88];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(msg, sizeof msg, fmt, ap);
    va_end(ap);

    u64 ms = osGetTime();
    snprintf(s_ring[s_head], sizeof s_ring[0], "%s %s", tags[lvl & 3], msg);
    s_head = (s_head + 1) % LOG_RING;
    if (s_count < LOG_RING) s_count++;

    if (s_file) {
        fprintf(s_file, "[%llu] %s %s\n", (unsigned long long)ms, tags[lvl & 3], msg);
        if (lvl >= LOG_WARN) fflush(s_file);
    }
}

const char* log_recent(int i)
{
    if (i < 0 || i >= s_count) return NULL;
    int idx = (s_head - 1 - i + LOG_RING) % LOG_RING;
    return s_ring[idx];
}

void log_flush(void) { if (s_file) fflush(s_file); }

void log_shutdown(void)
{
    LOGI("---- shutdown ----");
    if (s_file) { fclose(s_file); s_file = NULL; }
}
