// save.h - versioned, checksummed, crash-safe save files on the SD card.
//
//   sdmc:/3ds/OpenCity3DS/save.dat   current save
//   sdmc:/3ds/OpenCity3DS/save.bak   previous save (fallback)
//   sdmc:/3ds/OpenCity3DS/save.tmp   in-progress write
//
// Writes happen on a worker thread: the game copies the SaveData and keeps running.
// Sequence: write .tmp -> close -> .dat becomes .bak -> .tmp becomes .dat.
// Loading tries .dat, then .bak, then .tmp, accepting the first with a valid CRC.
#pragma once
#include <3ds.h>
#include <stdbool.h>
#include <stddef.h>

#define SAVE_DIR      "sdmc:/3ds/OpenCity3DS"
#define SAVE_MAGIC    0x4F433344u   /* 'OC3D' */
#define SAVE_VERSION  2

typedef struct {
    u32  magic;
    u16  version;
    u16  size;
    char name[20];
    u32  jacket, pants, skin, hair;
    s32  cash;
    u8   storyDone;        // story missions completed (0..10)
    u8   weaponsOwned;     // bitmask of weapons
    u8   garageVeh;        // vehicle type stored in the safehouse garage, 0xFF = none
    u8   difficulty;
    s16  ammo[8];
    u32  tapes;            // hidden tapes collected (bitmask, 20 bits)
    u32  jumps;            // stunt jumps completed (bitmask)
    u16  racesWon, gigsDone;
    float timeOfDay;
    float posX, posZ;      // where the player saved
    float skills[4];       // driving, stamina, strength, shooting (0..100)
    u32  stats[8];         // see STAT_* in game.h
    u32  playSeconds;
    u32  crc;              // CRC32 of everything before this field
} SaveData;

u32  crc32_calc(const void* data, size_t len);
void save_init(void);              // starts the worker thread
void save_exit(void);              // finishes pending writes, stops the thread
bool save_write_async(const SaveData* d);
bool save_busy(void);
bool save_read(SaveData* out);     // synchronous; true if a valid save was found
bool save_exists(void);
void save_finalize(SaveData* d);   // fills magic/version/size/crc
