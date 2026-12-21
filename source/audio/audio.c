// audio.c - see audio.h. Tiny tracker: 4 original songs (64-step A and B
// sections over a 4-chord loop) rendered incrementally into PCM16 at load time.
#include "audio/audio.h"
#include "engine/log.h"
#include "engine/mathx.h"
#include <3ds.h>
#include <math.h>
#include <string.h>

#define SR         22050
#define CH_MUSIC   0
#define CH_SFX0    1
#define SFX_VOICES 8
#define CH_ENGINE  9
#define CH_SIREN   10
#define CH_HELI    11

typedef struct { s16* data; u32 n; } Pcm;

static bool  s_ok;
static Pcm   s_sfx[SFX_COUNT];
static Pcm   s_song[SONG_COUNT];
static Pcm   s_engine, s_sirenPcm, s_heliPcm;
static ndspWaveBuf s_wbSfx[SFX_VOICES], s_wbMusic, s_wbEngine, s_wbSiren, s_wbHeli;
static int   s_nextVoice;
static int   s_curSong = -1;
static float s_master = 0.8f, s_musicVol = 0.7f, s_sfxVol = 0.9f, s_duck = 1.0f;
static bool  s_engineOn, s_sirenOn, s_heliOn;
static u32   s_lfsr = 0xACE1u;

// ------------------------------------------------------------------ song data
typedef struct {
    const char* title;
    const char* station;
    float bpm;
    u8 chords[4][3];
    u8 bass[4];
    u8 leadA[64], leadB[64];   // 0 = hold, 1 = off, >= 20 = MIDI note
    u8 wave;                   // 0 pulse 25%, 1 pulse 50%, 2 triangle, 3 saw
    u8 arp;                    // arpeggio on/off
    u8 bassStyle;              // 0 quarters, 1 eighths with octave bounce, 2 funk syncopation
    u16 kick, snare, hat;      // 16-step masks (bit i = step i)
    float leadVol;
} SongDef;

static const SongDef kSongs[SONG_COUNT] = {
    { "Port Vesper Sunset", "Title", 100.0f,
      { { 57, 60, 64 }, { 53, 57, 60 }, { 55, 60, 64 }, { 55, 59, 62 } }, { 45, 41, 48, 43 },
      { 69,0,0,0, 72,0,0,0, 76,0,0,0, 74,0,72,0,  69,0,0,0, 0,0,0,0, 65,0,0,0, 69,0,72,0,
        67,0,0,0, 64,0,0,0, 67,0,0,0, 72,0,0,0,  71,0,0,0, 74,0,0,0, 71,0,69,0, 67,0,1,0 },
      { 76,0,0,0, 0,0,74,0, 72,0,0,0, 69,0,0,0,  72,0,0,0, 69,0,65,0, 69,0,0,0, 72,0,0,0,
        76,0,0,0, 79,0,0,0, 76,0,74,0, 72,0,0,0,  74,0,0,0, 0,0,0,0, 71,0,0,0, 1,0,0,0 },
      0, 1, 0, 0x0101, 0x1010, 0x4444, 0.22f },
    { "Neon Drive", "VSPR 88.1 Neon Drive", 118.0f,
      { { 62, 65, 69 }, { 58, 62, 65 }, { 60, 65, 69 }, { 60, 64, 67 } }, { 38, 46, 41, 48 },
      { 74,0,0,1, 74,0,77,0, 76,0,74,0, 72,0,0,0,  70,0,0,1, 70,0,74,0, 72,0,70,0, 69,0,0,0,
        65,0,69,0, 72,0,0,0, 77,0,0,0, 76,0,74,0,  76,0,0,0, 72,0,0,0, 67,0,0,0, 1,0,0,0 },
      { 81,0,0,0, 79,0,77,0, 76,0,0,0, 74,0,0,0,  77,0,0,0, 74,0,70,0, 74,0,0,0, 77,0,0,0,
        81,0,0,0, 84,0,0,0, 81,0,79,0, 77,0,0,0,  79,0,0,0, 76,0,0,0, 72,0,74,0, 76,0,1,0 },
      3, 1, 1, 0x1111, 0x1010, 0x4444, 0.17f },
    { "Gull Strut", "Gull FM 97.3", 126.0f,
      { { 64, 67, 71 }, { 60, 64, 67 }, { 62, 66, 69 }, { 59, 62, 66 } }, { 40, 36, 38, 35 },
      { 76,1,76,0, 79,0,1,76, 0,74,0,71, 0,0,1,0,  72,1,72,0, 76,0,1,72, 0,71,0,67, 0,0,1,0,
        74,1,74,0, 78,0,1,74, 0,76,0,78, 0,0,79,0,  78,0,0,0, 74,0,71,0, 74,0,0,0, 1,0,0,0 },
      { 83,0,1,83, 0,81,0,79, 1,0,76,0, 79,0,1,0,  79,0,1,79, 0,76,0,72, 1,0,72,0, 76,0,1,0,
        81,0,1,81, 0,78,0,74, 1,0,78,0, 81,0,83,0,  79,0,0,0, 78,0,0,0, 76,0,0,0, 1,0,0,0 },
      0, 1, 2, 0x0901, 0x1010, 0x5555, 0.2f },
    { "Low Tide Lounge", "Lo-Tide Radio 104.5", 84.0f,
      { { 64, 67, 71 }, { 57, 60, 64 }, { 62, 65, 69 }, { 59, 62, 65 } }, { 36, 45, 38, 43 },
      { 76,0,0,0, 0,0,0,0, 79,0,0,0, 76,0,74,0,  72,0,0,0, 0,0,0,0, 69,0,0,0, 1,0,0,0,
        74,0,0,0, 77,0,0,0, 76,0,0,0, 74,0,72,0,  71,0,0,0, 0,0,0,0, 74,0,0,0, 1,0,0,0 },
      { 79,0,0,0, 83,0,0,0, 79,0,0,0, 76,0,0,0,  76,0,0,0, 72,0,0,0, 69,0,72,0, 76,0,0,0,
        77,0,0,0, 74,0,0,0, 81,0,0,0, 77,0,0,0,  79,0,0,0, 77,0,0,0, 74,0,0,0, 71,0,1,0 },
      2, 0, 0, 0x0401, 0x1010, 0x5555, 0.26f },
};

const char* audio_song_name(int s) { return (s >= 0 && s < SONG_COUNT) ? kSongs[s].title : "Off"; }
const char* audio_station_name(int s) { return (s >= 0 && s < SONG_COUNT) ? kSongs[s].station : "Radio off"; }

// ------------------------------------------------------------------ synthesis helpers
static float hz(int midi) { return 440.0f * powf(2.0f, (midi - 69) / 12.0f); }
static float pulse(float ph, float duty) { return (ph - floorf(ph)) < duty ? 1.0f : -1.0f; }
static float tri(float ph) { float p = ph - floorf(ph); return p < 0.5f ? 4.0f * p - 1.0f : 3.0f - 4.0f * p; }
static float saw(float ph) { return 2.0f * (ph - floorf(ph)) - 1.0f; }
static float noise(void)
{
    s_lfsr = (s_lfsr >> 1) ^ (-(s_lfsr & 1u) & 0xB400u);
    return (s_lfsr & 1u) ? 1.0f : -1.0f;
}
static s16 clamp16(float v) { return v > 32767.0f ? 32767 : (v < -32768.0f ? -32768 : (s16)v); }

static bool pcm_alloc(Pcm* p, u32 n)
{
    p->data = (s16*)linearAlloc(n * sizeof(s16));
    p->n = p->data ? n : 0;
    if (p->data) memset(p->data, 0, n * sizeof(s16));
    return p->data != NULL;
}

typedef float (*SfxFn)(float t, float u, float* st);   // t seconds, u = 0..1 progress

static void gen_sfx(int id, float seconds, SfxFn fn, float gain)
{
    Pcm* p = &s_sfx[id];
    if (!pcm_alloc(p, (u32)(seconds * SR))) return;
    float st[4] = { 0, 0, 0, 0 };
    for (u32 i = 0; i < p->n; i++) {
        float t = (float)i / SR, u = (float)i / p->n;
        p->data[i] = clamp16(fn(t, u, st) * gain);
    }
}

static float f_blip(float t, float u, float* s) { s[0] += (600 + 900 * u) / SR; return (1 - u) * pulse(s[0], 0.5f); (void)t; }
static float f_coin(float t, float u, float* s) { s[0] += hz(u < 0.3f ? 83 : 88) / SR; return (1 - u) * pulse(s[0], 0.25f); (void)t; }
static float f_horn(float t, float u, float* s)
{
    s[0] += 349.0f / SR; s[1] += 415.0f / SR;
    float env = u < 0.9f ? 1.0f : (1 - u) * 10;
    return env * 0.5f * (pulse(s[0], 0.5f) + pulse(s[1], 0.4f)); (void)t;
}
static float f_poof(float t, float u, float* s) { s[0] += (noise() - s[0]) * (0.6f - 0.5f * u); return (1 - u) * (1 - u) * s[0] * 1.4f; (void)t; }
static float f_punch(float t, float u, float* s)
{
    s[0] += (110.0f - 70.0f * u) / SR;
    s[1] += (noise() - s[1]) * 0.35f;
    return (1 - u) * (1 - u) * (0.8f * sinf(TAU_F * s[0]) + 0.6f * s[1]); (void)t;
}
static float f_zap(float t, float u, float* s) { s[0] += (1800 - 1500 * u) / SR; return (1 - u) * (0.6f * saw(s[0]) + 0.3f * noise()); (void)t; }
static float f_splash(float t, float u, float* s)
{
    s[0] += (noise() - s[0]) * 0.25f;
    s[1] += (900 + 600 * sinf(t * 60)) / SR;
    return (1 - u) * (0.9f * s[0] + 0.25f * pulse(s[1], 0.5f) * (u < 0.3f));
}
static float f_confetti(float t, float u, float* s)
{
    float v = u < 0.12f ? noise() * (1 - u * 8) : 0;
    s[0] += hz(84 + ((int)(t * 24) % 4) * 3) / SR;
    return v + (u > 0.1f ? (1 - u) * 0.4f * pulse(s[0], 0.25f) : 0);
}
static float f_net(float t, float u, float* s) { s[0] += (noise() - s[0]) * (0.05f + 0.5f * u); return sinf(u * PI_F) * s[0] * 1.6f; (void)t; }
static float f_crash(float t, float u, float* s)
{
    s[0] += (noise() - s[0]) * (0.5f - 0.4f * u);
    s[1] += 70.0f / SR;
    return powf(1 - u, 1.6f) * (s[0] * 1.3f + 0.4f * tri(s[1])); (void)t;
}
static float f_check(float t, float u, float* s) { s[0] += hz(u < 0.5f ? 79 : 86) / SR; return (1 - u) * pulse(s[0], 0.5f); (void)t; }
static float f_fail(float t, float u, float* s)
{
    int k = (int)(u * 3); static const int n[3] = { 67, 63, 58 };
    s[0] += hz(n[k > 2 ? 2 : k]) / SR;
    return (1 - u * 0.7f) * pulse(s[0], 0.5f); (void)t;
}
static float f_pass(float t, float u, float* s)
{
    int k = (int)(u * 5); static const int n[5] = { 72, 76, 79, 84, 84 };
    s[0] += hz(n[k > 4 ? 4 : k]) / SR;
    s[1] += hz(n[k > 4 ? 4 : k] - 12) / SR;
    return (u > 0.8f ? (1 - u) * 5 : 1.0f) * (0.6f * pulse(s[0], 0.25f) + 0.4f * tri(s[1])); (void)t;
}
static float f_door(float t, float u, float* s) { s[0] += (noise() - s[0]) * 0.2f; return (u < 0.15f ? 1.0f : (1 - u) * 0.3f) * s[0] * 1.5f; (void)t; }
static float f_pickup(float t, float u, float* s) { s[0] += hz(84 + (int)(u * 4) * 4) / SR; return (1 - u) * pulse(s[0], 0.25f); (void)t; }
static float f_jump(float t, float u, float* s) { s[0] += (300 + 500 * u) / SR; return (1 - u) * pulse(s[0], 0.5f) * 0.7f; (void)t; }
static float f_whoosh(float t, float u, float* s) { s[0] += (noise() - s[0]) * (0.1f + 0.3f * sinf(u * PI_F)); return sinf(u * PI_F) * s[0]; (void)t; }
static float f_select(float t, float u, float* s) { s[0] += 1200.0f / SR; return (1 - u) * pulse(s[0], 0.5f) * 0.6f; (void)t; }
// low cinematic swell: two detuned low sines + soft noise, slow rise and fall
static float f_swell(float t, float u, float* s)
{
    s[0] += (55.0f + 25.0f * u) / SR;
    s[1] += (82.5f + 30.0f * u) / SR;
    s[2] += (noise() - s[2]) * 0.02f;
    float env = sinf(u * PI_F) * sinf(u * PI_F);
    return env * (0.55f * sinf(TAU_F * s[0]) + 0.35f * sinf(TAU_F * s[1]) + 0.6f * s[2]);
    (void)t;
}
// soft UI click
static float f_click(float t, float u, float* s)
{
    s[0] += 2400.0f / SR;
    s[1] += (noise() - s[1]) * 0.5f;
    float env = (1 - u) * (1 - u) * (1 - u);
    return env * (0.5f * sinf(TAU_F * s[0]) + 0.5f * s[1]);
    (void)t;
}
// title / mission stinger: punchy chord with a quick arpeggio and a tail
static float f_stinger(float t, float u, float* s)
{
    static const int notes[3] = { 64, 67, 71 };
    int k = t < 0.06f ? 0 : (t < 0.12f ? 1 : 2);
    s[0] += hz(notes[k] + 12) / SR;
    s[1] += hz(52) / SR;
    s[2] += hz(59) / SR;
    float hit = t < 0.08f ? noise() * (1 - t / 0.08f) * 0.6f : 0;
    float env = powf(1 - u, 1.4f);
    return env * (0.35f * pulse(s[0], 0.25f) + 0.35f * tri(s[1]) + 0.25f * tri(s[2])) + hit;
}

// ------------------------------------------------------------------ song renderer (resumable)
typedef struct {
    int song;
    u32 pos, total, stepLen;
    float lPh, lEnv, lFreq; bool lOn;
    float aPh, aEnv, aFreq;
    float bPh, bEnv, bFreq;
    float kPh, kT; bool kOn;
    float sT; bool sOn;
    float hT; bool hOn; float hPrev;
    float out;
} Ren;

static Ren s_ren;
static int s_buildStage;   // 0 sfx, 1..SONG_COUNT songs, then done
static const int kChunk = 24000;

static void ren_start(int song)
{
    memset(&s_ren, 0, sizeof s_ren);
    s_ren.song = song;
    const SongDef* sd = &kSongs[song];
    s_ren.stepLen = (u32)(SR * 60.0f / sd->bpm / 4.0f);
    s_ren.total = s_ren.stepLen * 128;
    pcm_alloc(&s_song[song], s_ren.total);
}

static void ren_step_events(const SongDef* sd, int st)
{
    int bar = (st / 16) % 4, inBar = st % 16;
    u8 v = (st < 64 ? sd->leadA : sd->leadB)[st % 64];
    if (v == 1) s_ren.lOn = false;
    else if (v >= 20) { s_ren.lFreq = hz(v); s_ren.lOn = true; s_ren.lEnv = 1.0f; }
    if (sd->arp) {
        static const int pat[4] = { 0, 1, 2, 1 };
        s_ren.aFreq = hz(sd->chords[bar][pat[st & 3]] + 12);
        s_ren.aEnv = 1.0f;
    }
    int root = sd->bass[bar];
    switch (sd->bassStyle) {
        case 0: if ((inBar & 3) == 0) { s_ren.bFreq = hz(root); s_ren.bEnv = 1.0f; } break;
        case 1: if ((inBar & 1) == 0) { s_ren.bFreq = hz(root + (((inBar >> 1) & 1) ? 12 : 0)); s_ren.bEnv = 1.0f; } break;
        default:
            if (0x6549 & (1 << inBar)) {
                static const int iv[7] = { 0, 12, 7, 0, 10, 12, 7 };
                s_ren.bFreq = hz(root + iv[(inBar * 3) % 7]);
                s_ren.bEnv = 1.0f;
            }
            break;
    }
    if (sd->kick & (1 << inBar)) { s_ren.kOn = true; s_ren.kT = 0; s_ren.kPh = 0; }
    if (sd->snare & (1 << inBar)) { s_ren.sOn = true; s_ren.sT = 0; }
    if (sd->hat & (1 << inBar)) { s_ren.hOn = true; s_ren.hT = 0; }
}

// returns true when the song is complete
static bool ren_run(u32 samples)
{
    const SongDef* sd = &kSongs[s_ren.song];
    Pcm* p = &s_song[s_ren.song];
    if (!p->data) return true;
    const float dt = 1.0f / SR;
    while (samples-- && s_ren.pos < s_ren.total) {
        if (s_ren.pos % s_ren.stepLen == 0) ren_step_events(sd, (int)(s_ren.pos / s_ren.stepLen));
        float v = 0;
        // lead
        s_ren.lPh += s_ren.lFreq * dt;
        if (s_ren.lOn) s_ren.lEnv -= (s_ren.lEnv - 0.6f) * 0.0004f; else s_ren.lEnv *= 0.9986f;
        float lw;
        switch (sd->wave) {
            case 0: lw = pulse(s_ren.lPh, 0.25f); break;
            case 1: lw = pulse(s_ren.lPh, 0.5f); break;
            case 2: lw = tri(s_ren.lPh); break;
            default: lw = 0.6f * saw(s_ren.lPh) + 0.4f * saw(s_ren.lPh * 1.005f); break;
        }
        v += lw * s_ren.lEnv * sd->leadVol;
        // arp
        if (sd->arp) {
            s_ren.aPh += s_ren.aFreq * dt;
            s_ren.aEnv *= 0.99925f;
            v += pulse(s_ren.aPh, 0.125f) * s_ren.aEnv * 0.09f;
        }
        // bass
        s_ren.bPh += s_ren.bFreq * dt;
        s_ren.bEnv *= 0.99982f;
        v += (sd->bassStyle == 2 ? pulse(s_ren.bPh, 0.5f) * 0.6f : tri(s_ren.bPh)) * s_ren.bEnv * 0.30f;
        // drums
        if (s_ren.kOn) {
            float f = 48.0f + 95.0f * expf(-s_ren.kT * 28.0f);
            s_ren.kPh += f * dt;
            v += sinf(TAU_F * s_ren.kPh) * expf(-s_ren.kT * 9.0f) * 0.5f;
            s_ren.kT += dt;
            if (s_ren.kT > 0.35f) s_ren.kOn = false;
        }
        if (s_ren.sOn) {
            v += (noise() * 0.7f + 0.3f * tri(s_ren.sT * 185.0f)) * expf(-s_ren.sT * 20.0f) * 0.22f;
            s_ren.sT += dt;
            if (s_ren.sT > 0.3f) s_ren.sOn = false;
        }
        if (s_ren.hOn) {
            float n = noise();
            v += (n - s_ren.hPrev) * 0.5f * expf(-s_ren.hT * 80.0f) * 0.09f;
            s_ren.hPrev = n;
            s_ren.hT += dt;
            if (s_ren.hT > 0.08f) s_ren.hOn = false;
        }
        // gentle low-pass to soften the square waves
        s_ren.out += (v - s_ren.out) * 0.55f;
        p->data[s_ren.pos++] = clamp16(s_ren.out * 24000.0f);
    }
    return s_ren.pos >= s_ren.total;
}

// ------------------------------------------------------------------ loops
static void gen_loops(void)
{
    // engine: 0.2 s at exactly 55 Hz (11 cycles) so it loops seamlessly
    if (pcm_alloc(&s_engine, 4410)) {
        float ph = 0;
        for (u32 i = 0; i < s_engine.n; i++) {
            ph += 55.0f / SR;
            float v = 0.6f * pulse(ph, 0.3f) + 0.3f * pulse(ph * 2.0f, 0.5f) + 0.1f * noise();
            s_engine.data[i] = clamp16(v * 7000.0f);
        }
    }
    // siren: 650 Hz / 850 Hz, 0.3 s each (whole cycles), 1.2 s loop
    if (pcm_alloc(&s_sirenPcm, (u32)(SR * 1.2f))) {
        float ph = 0;
        for (u32 i = 0; i < s_sirenPcm.n; i++) {
            int seg = (int)(i / (SR * 0.3f));
            ph += ((seg & 1) ? 850.0f : 650.0f) / SR;
            s_sirenPcm.data[i] = clamp16(pulse(ph, 0.5f) * 0.5f * 9000.0f);
        }
    }
    // helicopter: noise chopped at 12 Hz, 0.5 s loop
    if (pcm_alloc(&s_heliPcm, SR / 2)) {
        float lp = 0;
        for (u32 i = 0; i < s_heliPcm.n; i++) {
            float t = (float)i / SR;
            lp += (noise() - lp) * 0.08f;
            float chop = 0.25f + 0.75f * powf(0.5f + 0.5f * sinf(TAU_F * 12.0f * t), 4.0f);
            s_heliPcm.data[i] = clamp16(lp * chop * 26000.0f);
        }
    }
}

// ------------------------------------------------------------------ channels
static void chan_setup(int ch, float vol, float pan)
{
    float mix[12];
    memset(mix, 0, sizeof mix);
    mix[0] = vol * (pan <= 0 ? 1.0f : 1.0f - pan);
    mix[1] = vol * (pan >= 0 ? 1.0f : 1.0f + pan);
    ndspChnReset(ch);
    ndspChnSetInterp(ch, NDSP_INTERP_LINEAR);
    ndspChnSetRate(ch, SR);
    ndspChnSetFormat(ch, NDSP_FORMAT_MONO_PCM16);
    ndspChnSetMix(ch, mix);
}

static void set_vol(int ch, float vol)
{
    float mix[12];
    memset(mix, 0, sizeof mix);
    mix[0] = mix[1] = vol;
    ndspChnSetMix(ch, mix);
}

static void start_loop(int ch, ndspWaveBuf* wb, const Pcm* p, float vol)
{
    if (!p->data) return;
    chan_setup(ch, vol, 0);
    memset(wb, 0, sizeof *wb);
    wb->data_vaddr = p->data;
    wb->nsamples = p->n;
    wb->looping = true;
    ndspChnWaveBufAdd(ch, wb);
}

bool audio_init(void)
{
    Result r = ndspInit();
    if (R_FAILED(r)) {
        LOGW("ndspInit failed 0x%08lX (missing sdmc:/3ds/dspfirm.cdc?)", (unsigned long)r);
        s_ok = false;
        return false;
    }
    ndspSetOutputMode(NDSP_OUTPUT_STEREO);
    ndspSetMasterVol(s_master);
    s_ok = true;
    s_buildStage = 0;
    return true;
}

int audio_build_total(void) { return 2 + SONG_COUNT * 16; }

int audio_build_step(void)
{
    if (!s_ok) return 0;
    if (s_buildStage == 0) {
        gen_sfx(SFX_BLIP, 0.1f, f_blip, 9000);
        gen_sfx(SFX_COIN, 0.25f, f_coin, 8000);
        gen_sfx(SFX_HORN, 0.45f, f_horn, 9000);
        gen_sfx(SFX_POOF, 0.25f, f_poof, 12000);
        gen_sfx(SFX_PUNCH, 0.18f, f_punch, 14000);
        gen_sfx(SFX_ZAP, 0.22f, f_zap, 9000);
        gen_sfx(SFX_SPLASH, 0.35f, f_splash, 11000);
        gen_sfx(SFX_CONFETTI, 0.6f, f_confetti, 11000);
        gen_sfx(SFX_NET, 0.3f, f_net, 14000);
        gen_sfx(SFX_CRASH, 0.5f, f_crash, 15000);
        gen_sfx(SFX_CHECK, 0.2f, f_check, 8000);
        gen_sfx(SFX_FAIL, 0.9f, f_fail, 8000);
        gen_sfx(SFX_PASS, 1.4f, f_pass, 8000);
        gen_sfx(SFX_DOOR, 0.2f, f_door, 12000);
        gen_sfx(SFX_PICKUP, 0.3f, f_pickup, 8000);
        gen_sfx(SFX_JUMP, 0.15f, f_jump, 8000);
        gen_sfx(SFX_WHOOSH, 0.25f, f_whoosh, 15000);
        gen_sfx(SFX_SELECT, 0.05f, f_select, 7000);
        gen_sfx(SFX_SWELL, 2.2f, f_swell, 15000);
        gen_sfx(SFX_CLICK, 0.06f, f_click, 9000);
        gen_sfx(SFX_STINGER, 1.1f, f_stinger, 11000);
        gen_loops();
        for (int i = 0; i < SFX_COUNT; i++)
            if (s_sfx[i].data) DSP_FlushDataCache(s_sfx[i].data, s_sfx[i].n * sizeof(s16));
        if (s_engine.data) DSP_FlushDataCache(s_engine.data, s_engine.n * sizeof(s16));
        if (s_sirenPcm.data) DSP_FlushDataCache(s_sirenPcm.data, s_sirenPcm.n * sizeof(s16));
        if (s_heliPcm.data) DSP_FlushDataCache(s_heliPcm.data, s_heliPcm.n * sizeof(s16));
        s_buildStage = 1;
        ren_start(0);
        return SONG_COUNT * 16;
    }
    if (s_buildStage <= SONG_COUNT) {
        if (ren_run(kChunk)) {
            Pcm* p = &s_song[s_ren.song];
            if (p->data) DSP_FlushDataCache(p->data, p->n * sizeof(s16));
            s_buildStage++;
            if (s_buildStage <= SONG_COUNT) ren_start(s_buildStage - 1);
        }
        if (s_buildStage > SONG_COUNT) { LOGI("audio: synthesis done"); return 0; }
        int songsLeft = SONG_COUNT - (s_buildStage - 1);
        int frac = (int)(16.0f * (1.0f - (float)s_ren.pos / (float)(s_ren.total ? s_ren.total : 1)));
        return (songsLeft - 1) * 16 + frac + 1;
    }
    return 0;
}

bool audio_ok(void) { return s_ok; }
bool audio_song_ready(int s) { return s_ok && s >= 0 && s < SONG_COUNT && s_song[s].data && s_buildStage > s + 1; }

void audio_sfx(int id, float vol, float pan)
{
    if (!s_ok || id < 0 || id >= SFX_COUNT || !s_sfx[id].data) return;
    int v = s_nextVoice;
    s_nextVoice = (s_nextVoice + 1) % SFX_VOICES;
    int ch = CH_SFX0 + v;
    ndspChnWaveBufClear(ch);
    chan_setup(ch, clampf(vol * s_sfxVol, 0.0f, 1.5f), clampf(pan, -1.0f, 1.0f));
    ndspWaveBuf* wb = &s_wbSfx[v];
    memset(wb, 0, sizeof *wb);
    wb->data_vaddr = s_sfx[id].data;
    wb->nsamples = s_sfx[id].n;
    wb->looping = false;
    ndspChnWaveBufAdd(ch, wb);
}

static float music_level(void) { return s_musicVol * s_duck * 0.8f; }

void audio_play_song(int song)
{
    if (!s_ok) return;
    if (song == s_curSong) return;
    ndspChnWaveBufClear(CH_MUSIC);
    s_curSong = song;
    if (song < 0 || song >= SONG_COUNT || !s_song[song].data) { s_curSong = -1; return; }
    start_loop(CH_MUSIC, &s_wbMusic, &s_song[song], music_level());
}

int audio_current_song(void) { return s_curSong; }

void audio_set_volumes(float master, float music, float sfx)
{
    s_master = master; s_musicVol = music; s_sfxVol = sfx;
    if (!s_ok) return;
    ndspSetMasterVol(s_master);
    if (s_curSong >= 0) set_vol(CH_MUSIC, music_level());
}

void audio_music_duck(float mul)
{
    if (fabsf(mul - s_duck) < 0.01f) return;
    s_duck = mul;
    if (s_ok && s_curSong >= 0) set_vol(CH_MUSIC, music_level());
}

static float s_engRev = 0.12f;

// rpm = speed / top speed. The note climbs through five gears and drops on each shift;
// the pitch glides (fast down, slower up) instead of jumping with every speed change.
void audio_engine(bool on, float rpm)
{
    if (!s_ok) return;
    if (on && !s_engineOn) { start_loop(CH_ENGINE, &s_wbEngine, &s_engine, 0.35f * s_sfxVol); s_engRev = 0.12f; }
    if (!on && s_engineOn) ndspChnWaveBufClear(CH_ENGINE);
    s_engineOn = on;
    if (!on) return;
    float f = rpm < 0 ? 0 : (rpm > 1 ? 1 : rpm);
    float target;
    if (f < 0.02f) target = 0.12f;                       // idle
    else {
        int gear = (int)(f * 4.999f);
        float inGear = f * 5.0f - (float)gear;
        target = 0.2f + 0.04f * gear + inGear * (0.68f - 0.05f * gear);
    }
    s_engRev += (target - s_engRev) * (target < s_engRev ? 0.35f : 0.2f);
    ndspChnSetRate(CH_ENGINE, SR * (0.7f + 1.8f * s_engRev));
}

void audio_siren(bool on)
{
    if (!s_ok || on == s_sirenOn) return;
    if (on) start_loop(CH_SIREN, &s_wbSiren, &s_sirenPcm, 0.22f * s_sfxVol);
    else ndspChnWaveBufClear(CH_SIREN);
    s_sirenOn = on;
}

void audio_heli(bool on)
{
    if (!s_ok || on == s_heliOn) return;
    if (on) start_loop(CH_HELI, &s_wbHeli, &s_heliPcm, 0.3f * s_sfxVol);
    else ndspChnWaveBufClear(CH_HELI);
    s_heliOn = on;
}

void audio_pause_all(bool paused)
{
    if (!s_ok) return;
    for (int ch = 0; ch <= CH_HELI; ch++) ndspChnSetPaused(ch, paused);
}

void audio_exit(void)
{
    if (s_ok) {
        for (int ch = 0; ch <= CH_HELI; ch++) ndspChnWaveBufClear(ch);
        ndspExit();
    }
    for (int i = 0; i < SFX_COUNT; i++) if (s_sfx[i].data) linearFree(s_sfx[i].data);
    for (int i = 0; i < SONG_COUNT; i++) if (s_song[i].data) linearFree(s_song[i].data);
    if (s_engine.data) linearFree(s_engine.data);
    if (s_sirenPcm.data) linearFree(s_sirenPcm.data);
    if (s_heliPcm.data) linearFree(s_heliPcm.data);
    memset(s_sfx, 0, sizeof s_sfx);
    memset(s_song, 0, sizeof s_song);
    s_ok = false;
}
