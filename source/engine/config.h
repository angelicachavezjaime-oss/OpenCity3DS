// config.h - player settings saved to sdmc:/3ds/OpenCity3DS/config.dat
#pragma once
#include <3ds.h>
#include <stdbool.h>
#include "engine/input.h"

typedef struct {
    u32 magic;
    u16 version;
    u16 size;
    u8  masterVol, musicVol, sfxVol;   // 0..10
    u8  scheme;                        // ControlScheme
    u8  invertCamX;
    u8  gyroAim;                       // gyro fine aim in first-person aim mode
    u8  difficulty;                    // 0 easy, 1 normal, 2 hard
    u8  aimAssist;                     // 0 off, 1 low, 2 high
    u8  subtitleSize;                  // 0 normal, 1 large
    u8  quality;                       // 0 low, 1 medium, 2 high
    u8  stereoReduce;                  // 1 = lower draw distance while 3D is on
    u8  minimapTop;                    // swap: small radar on the top screen
    u8  colorblind;                    // shapes + high-contrast markers
    u8  sprintToggle;                  // hold-to-toggle sprint
    u8  showFps;
    u8  textSize;                      // 0 small, 1 normal, 2 large
    u8  skipIntro;                     // skip the studio/legal cards at boot
    u8  mapOnBottom;                   // full map on the bottom screen (panel on top)
    u8  fogOfWar;                      // map hides cells you haven't visited
    u8  showCollectibles;              // map shows hidden tapes before they're found
    u32 bind[ACT_COUNT];
    u32 crc;
} Config;

extern Config cfg;

void config_defaults(void);
bool config_load(void);
void config_save(void);
void config_apply(void);   // pushes settings to input/audio
