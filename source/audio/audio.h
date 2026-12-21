// audio.h - ndsp mixer: 8 one-shot SFX voices, a looping music/radio channel,
// and pitched loops for engine, siren and helicopter. Every sound is
// synthesized from code at load time (no audio files, nothing copyrighted).
//
// Channels: 0 music, 1-8 sfx, 9 engine, 10 siren, 11 helicopter.
#pragma once
#include <stdbool.h>

enum {
    SFX_BLIP, SFX_COIN, SFX_HORN, SFX_POOF, SFX_PUNCH, SFX_ZAP, SFX_SPLASH, SFX_CONFETTI,
    SFX_NET, SFX_CRASH, SFX_CHECK, SFX_FAIL, SFX_PASS, SFX_DOOR, SFX_PICKUP, SFX_JUMP,
    SFX_WHOOSH, SFX_SELECT, SFX_SWELL, SFX_CLICK, SFX_STINGER, SFX_COUNT
};

enum { SONG_TITLE, SONG_NEON, SONG_GULL, SONG_LOTIDE, SONG_COUNT };
#define RADIO_STATIONS 3   // songs 1..3 are radio stations

bool audio_init(void);          // false if the DSP is unavailable (missing sdmc:/3ds/dspfirm.cdc)
int  audio_build_step(void);    // incremental synthesis; returns work units left (0 = done)
int  audio_build_total(void);
bool audio_song_ready(int song);
void audio_exit(void);
bool audio_ok(void);

void audio_sfx(int id, float vol, float pan);
void audio_play_song(int song); // -1 = stop
int  audio_current_song(void);
const char* audio_song_name(int song);
const char* audio_station_name(int song);
void audio_set_volumes(float master, float music, float sfx);
void audio_music_duck(float mul);  // 0..1 extra music multiplier (e.g. quieter on foot)
void audio_engine(bool on, float rpm01);
void audio_siren(bool on);
void audio_heli(bool on);
void audio_pause_all(bool paused);
