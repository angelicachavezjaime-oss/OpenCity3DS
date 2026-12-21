// strings.c - see strings.h
#include "ui/strings.h"
#include "engine/log.h"
#include <3ds.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define STR_TEXT(name, text) text,
#define STR_NAME(name, text) #name,
static const char* const kDefault[STR_COUNT] = { STRING_LIST(STR_TEXT) };
static const char* const kNames[STR_COUNT] = { STRING_LIST(STR_NAME) };
#undef STR_TEXT
#undef STR_NAME

static char* s_override[STR_COUNT];
static char  s_lang[8] = "en";

const char* S(StrId id)
{
    if ((unsigned)id >= STR_COUNT) return "";
    return s_override[id] ? s_override[id] : kDefault[id];
}

const char* strings_language(void) { return s_lang; }

static char* read_all(const char* path, size_t* len)
{
    FILE* f = fopen(path, "rb");
    if (!f) return NULL;
    char* buf = (char*)malloc(64 * 1024 + 1);
    if (!buf) { fclose(f); return NULL; }
    size_t n = fread(buf, 1, 64 * 1024, f);
    fclose(f);
    buf[n] = 0;
    *len = n;
    return buf;
}

bool strings_load(const char* lang)
{
    for (int i = 0; i < STR_COUNT; i++) { free(s_override[i]); s_override[i] = NULL; }
    snprintf(s_lang, sizeof s_lang, "%s", lang && lang[0] ? lang : "en");
    if (strcmp(s_lang, "en") == 0) return true;

    char path[96];
    size_t len = 0;
    char* data = NULL;
    bool romfs = R_SUCCEEDED(romfsInit());
    if (romfs) {
        snprintf(path, sizeof path, "romfs:/lang/%s.txt", s_lang);
        data = read_all(path, &len);
        romfsExit();
    }
    if (!data) {
        snprintf(path, sizeof path, "sdmc:/3ds/OpenCity3DS/lang/%s.txt", s_lang);
        data = read_all(path, &len);
    }
    if (!data) { LOGW("strings: no language file for '%s', using English", s_lang); return false; }

    int count = 0;
    char* line = data;
    while (line && *line) {
        char* next = strchr(line, '\n');
        if (next) *next++ = 0;
        size_t l = strlen(line);
        if (l && line[l - 1] == '\r') line[--l] = 0;
        char* eq = strchr(line, '=');
        if (line[0] != '#' && eq) {
            *eq = 0;
            for (int i = 0; i < STR_COUNT; i++) {
                if (strcmp(line, kNames[i]) == 0) {
                    s_override[i] = strdup(eq + 1);
                    count++;
                    break;
                }
            }
        }
        line = next;
    }
    free(data);
    LOGI("strings: loaded %d entries for '%s' from %s", count, s_lang, path);
    return count > 0;
}
