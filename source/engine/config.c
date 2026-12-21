// config.c - see config.h
#include "engine/config.h"
#include "engine/save.h"
#include "engine/log.h"
#include "audio/audio.h"
#include "ui/text.h"
#include <stddef.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>

#define CFG_PATH  SAVE_DIR "/config.dat"
#define CFG_MAGIC 0x4F434346u
#define CFG_VER   2

Config cfg;

void config_defaults(void)
{
    memset(&cfg, 0, sizeof cfg);
    cfg.masterVol = 8; cfg.musicVol = 7; cfg.sfxVol = 9;
    cfg.scheme = SCHEME_DEFAULT;
    cfg.difficulty = 1;
    cfg.aimAssist = 2;
    cfg.quality = 1;
    cfg.stereoReduce = 1;
    cfg.colorblind = 0;
    cfg.textSize = 1;
    cfg.skipIntro = 0;
    input_set_scheme(SCHEME_DEFAULT);
    memcpy(cfg.bind, in.bind, sizeof cfg.bind);
}

bool config_load(void)
{
    FILE* f = fopen(CFG_PATH, "rb");
    if (!f) return false;
    Config c;
    size_t r = fread(&c, 1, sizeof c, f);
    fclose(f);
    if (r != sizeof c || c.magic != CFG_MAGIC || c.version != CFG_VER || c.size != sizeof c ||
        c.crc != crc32_calc(&c, offsetof(Config, crc))) {
        LOGW("config invalid, using defaults");
        return false;
    }
    cfg = c;
    return true;
}

void config_save(void)
{
    cfg.magic = CFG_MAGIC;
    cfg.version = CFG_VER;
    cfg.size = sizeof cfg;
    memcpy(cfg.bind, in.bind, sizeof cfg.bind);
    cfg.crc = crc32_calc(&cfg, offsetof(Config, crc));
    mkdir("sdmc:/3ds", 0777);
    mkdir(SAVE_DIR, 0777);
    FILE* f = fopen(CFG_PATH, "wb");
    if (!f) { LOGW("config: cannot write"); return; }
    fwrite(&cfg, 1, sizeof cfg, f);
    fclose(f);
}

void config_apply(void)
{
    in.scheme = cfg.scheme;
    memcpy(in.bind, cfg.bind, sizeof in.bind);
    // never allow pause/map to be unbound (could soft-lock the menus)
    if (!in.bind[ACT_PAUSE]) in.bind[ACT_PAUSE] = KEY_START;
    if (!in.bind[ACT_MAP]) in.bind[ACT_MAP] = KEY_SELECT;
    audio_set_volumes(cfg.masterVol / 10.0f, cfg.musicVol / 10.0f, cfg.sfxVol / 10.0f);
    text_set_size_option(cfg.textSize);
}
