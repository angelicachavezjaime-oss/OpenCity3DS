// save.c - see save.h
#include "engine/save.h"
#include "engine/log.h"
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>

#define PATH_DAT SAVE_DIR "/save.dat"
#define PATH_BAK SAVE_DIR "/save.bak"
#define PATH_TMP SAVE_DIR "/save.tmp"

static Thread     s_thread;
static LightEvent s_event;
static LightLock  s_lock;
static SaveData   s_pending;
static volatile bool s_hasPending;
static volatile bool s_writing;
static volatile bool s_quit;

u32 crc32_calc(const void* data, size_t len)
{
    const u8* p = (const u8*)data;
    u32 c = 0xFFFFFFFFu;
    for (size_t i = 0; i < len; i++) {
        c ^= p[i];
        for (int k = 0; k < 8; k++) c = (c >> 1) ^ (0xEDB88320u & (0u - (c & 1u)));
    }
    return ~c;
}

void save_finalize(SaveData* d)
{
    d->magic = SAVE_MAGIC;
    d->version = SAVE_VERSION;
    d->size = (u16)sizeof(SaveData);
    d->crc = crc32_calc(d, offsetof(SaveData, crc));
}

static bool valid(const SaveData* d)
{
    return d->magic == SAVE_MAGIC && d->version == SAVE_VERSION && d->size == sizeof(SaveData) &&
           d->crc == crc32_calc(d, offsetof(SaveData, crc));
}

static bool write_file(const SaveData* d)
{
    mkdir("sdmc:/3ds", 0777);
    mkdir(SAVE_DIR, 0777);
    FILE* f = fopen(PATH_TMP, "wb");
    if (!f) { LOGE("save: cannot open tmp"); return false; }
    size_t w = fwrite(d, 1, sizeof *d, f);
    int closeErr = fclose(f);
    if (w != sizeof *d || closeErr != 0) { LOGE("save: short write"); return false; }
    // rotate: dat -> bak, tmp -> dat
    remove(PATH_BAK);
    rename(PATH_DAT, PATH_BAK);
    if (rename(PATH_TMP, PATH_DAT) != 0) { LOGE("save: rename failed"); return false; }
    LOGI("save: written (%u bytes)", (unsigned)sizeof *d);
    return true;
}

static void worker(void* arg)
{
    (void)arg;
    while (!s_quit) {
        LightEvent_Wait(&s_event);
        for (;;) {
            SaveData copy;
            bool have = false;
            LightLock_Lock(&s_lock);
            if (s_hasPending) { copy = s_pending; s_hasPending = false; have = true; s_writing = true; }
            LightLock_Unlock(&s_lock);
            if (!have) break;
            write_file(&copy);
            s_writing = false;
        }
    }
}

void save_init(void)
{
    LightLock_Init(&s_lock);
    LightEvent_Init(&s_event, RESET_ONESHOT);
    s_quit = false;
    s32 prio = 0x30;
    svcGetThreadPriority(&prio, CUR_THREAD_HANDLE);
    s_thread = threadCreate(worker, NULL, 16 * 1024, prio + 1, -2, false);
    if (!s_thread) LOGW("save: worker thread failed, saving will be synchronous");
}

void save_exit(void)
{
    if (s_thread) {
        s_quit = true;
        LightEvent_Signal(&s_event);
        threadJoin(s_thread, U64_MAX);
        threadFree(s_thread);
        s_thread = NULL;
    }
    // flush anything still pending synchronously
    if (s_hasPending) { write_file(&s_pending); s_hasPending = false; }
}

bool save_write_async(const SaveData* d)
{
    if (!s_thread) return write_file(d);
    LightLock_Lock(&s_lock);
    s_pending = *d;
    s_hasPending = true;
    LightLock_Unlock(&s_lock);
    LightEvent_Signal(&s_event);
    return true;
}

bool save_busy(void) { return s_hasPending || s_writing; }

static bool read_one(const char* path, SaveData* out)
{
    FILE* f = fopen(path, "rb");
    if (!f) return false;
    SaveData d;
    size_t r = fread(&d, 1, sizeof d, f);
    fclose(f);
    if (r != sizeof d || !valid(&d)) { LOGW("save: %s invalid", path); return false; }
    *out = d;
    return true;
}

bool save_read(SaveData* out)
{
    if (read_one(PATH_DAT, out)) return true;
    if (read_one(PATH_BAK, out)) { LOGW("save: using backup"); return true; }
    if (read_one(PATH_TMP, out)) { LOGW("save: using tmp"); return true; }
    return false;
}

bool save_exists(void)
{
    SaveData d;
    return save_read(&d);
}
