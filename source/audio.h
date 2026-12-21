// audio.h - ndsp wrapper + procedural chiptune synth (M1 sound test).
// Channel 0 = looping music, channels 1..4 = round-robin SFX voices.
// All sounds are rendered from code at startup into linear-memory PCM16 (22050 Hz mono).
#pragma once
#include <stdbool.h>

typedef enum { SFX_BLIP = 0, SFX_COIN, SFX_HORN, SFX_POOF, SFX_COUNT } SfxId;

bool audio_init(void);          // false if DSP unavailable (e.g. no sdmc:/3ds/dspfirm.cdc)
void audio_shutdown(void);
bool audio_ok(void);
void audio_play_sfx(SfxId id, float pan /* -1..1 */);
void audio_music_toggle(void);
bool audio_music_playing(void);
void audio_set_master(float v); // 0..1
float audio_get_master(void);
