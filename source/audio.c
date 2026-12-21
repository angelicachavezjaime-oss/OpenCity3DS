// audio.c - see audio.h
#include "audio.h"
#include "log.h"
#include <3ds.h>
#include <math.h>
#include <string.h>

#define SR          22050
#define MUSIC_CH    0
#define SFX_CH0     1
#define SFX_VOICES  4

typedef struct { s16* data; u32 n; } Pcm;

static bool        s_ok;
static Pcm         s_sfx[SFX_COUNT];
static Pcm         s_music;
static ndspWaveBuf s_wbMusic;
static ndspWaveBuf s_wbSfx[SFX_VOICES];
static int         s_nextVoice;
static bool        s_musicOn;
static float       s_master = 0.8f;
static u32         s_lfsr = 0xACE1u;

// ---------------------------------------------------------------- synthesis
static float note_hz(int midi) { return 440.0f * powf(2.0f, (midi - 69) / 12.0f); }

static float pulse(float phase, float duty) { return fmodf(phase, 1.0f) < duty ? 1.0f : -1.0f; }

static float tri(float phase)
{
    float p = fmodf(phase, 1.0f);
    return p < 0.5f ? (4.0f * p - 1.0f) : (3.0f - 4.0f * p);
}

static float noise(void)
{
    // 16-bit Galois LFSR - deterministic, cheap
    s_lfsr = (s_lfsr >> 1) ^ (-(s_lfsr & 1u) & 0xB400u);
    return (s_lfsr & 1u) ? 1.0f : -1.0f;
}

static s16 clamp16(float v)
{
    if (v > 32767.0f) return 32767;
    if (v < -32768.0f) return -32768;
    return (s16)v;
}

static bool pcm_alloc(Pcm* p, u32 n)
{
    p->data = (s16*)linearAlloc(n * sizeof(s16));
    p->n = p->data ? n : 0;
    if (p->data) memset(p->data, 0, n * sizeof(s16));
    return p->data != NULL;
}

static void gen_sfx(void)
{
    // BLIP: short rising square chirp
    if (pcm_alloc(&s_sfx[SFX_BLIP], SR / 10)) {
        Pcm* p = &s_sfx[SFX_BLIP]; float ph = 0;
        for (u32 i = 0; i < p->n; i++) {
            float t = (float)i / p->n;
            ph += (600.0f + 900.0f * t) / SR;
            p->data[i] = clamp16(9000.0f * (1.0f - t) * pulse(ph, 0.5f));
        }
    }
    // COIN: two-note arpeggio B5 -> E6
    if (pcm_alloc(&s_sfx[SFX_COIN], SR / 4)) {
        Pcm* p = &s_sfx[SFX_COIN]; float ph = 0;
        for (u32 i = 0; i < p->n; i++) {
            float t = (float)i / p->n;
            ph += note_hz(t < 0.3f ? 83 : 88) / SR;
            p->data[i] = clamp16(8000.0f * (1.0f - t) * pulse(ph, 0.25f));
        }
    }
    // HORN: two detuned squares, cartoon car honk
    if (pcm_alloc(&s_sfx[SFX_HORN], SR / 2)) {
        Pcm* p = &s_sfx[SFX_HORN]; float a = 0, b = 0;
        for (u32 i = 0; i < p->n; i++) {
            float t = (float)i / p->n;
            a += 349.0f / SR; b += 415.0f / SR;
            float env = t < 0.9f ? 1.0f : (1.0f - t) * 10.0f;
            p->data[i] = clamp16(5000.0f * env * (pulse(a, 0.5f) + pulse(b, 0.4f)));
        }
    }
    // POOF: filtered noise burst (cartoon hit)
    if (pcm_alloc(&s_sfx[SFX_POOF], SR / 4)) {
        Pcm* p = &s_sfx[SFX_POOF]; float lp = 0;
        for (u32 i = 0; i < p->n; i++) {
            float t = (float)i / p->n;
            lp += (noise() - lp) * (0.6f - 0.5f * t);
            p->data[i] = clamp16(12000.0f * (1.0f - t) * (1.0f - t) * lp);
        }
    }
}

// Original 4-bar loop in A minor, 16th-note grid. 0 = rest.
static const u8 kLead[64] = {
    69,0,72,0, 76,0,74,72, 69,0,0,67, 69,0,0,0,
    72,0,76,0, 79,0,76,74, 72,0,74,0, 76,0,0,0,
    77,0,76,0, 74,0,72,0,  74,0,76,0, 79,0,0,0,
    81,0,79,76, 74,0,72,0, 71,0,72,0, 69,0,0,0,
};
static const u8 kBass[16] = { 45,45,45,45, 48,48,43,43, 41,41,43,43, 40,40,45,45 }; // per 8th-pair

static void gen_music(void)
{
    const float bpm = 132.0f;
    const u32 stepLen = (u32)(SR * 60.0f / bpm / 4.0f); // 16th note
    const u32 n = stepLen * 64;
    if (!pcm_alloc(&s_music, n)) return;
    float phL = 0, phB = 0;
    for (u32 i = 0; i < n; i++) {
        u32 step = i / stepLen, inStep = i % stepLen;
        float ts = (float)inStep / stepLen;
        float v = 0.0f;
        int lead = kLead[step];
        if (lead) {
            phL += note_hz(lead) / SR;
            v += 0.30f * pulse(phL, 0.25f) * (1.0f - 0.6f * ts);
        }
        phB += note_hz(kBass[step / 4]) / SR;
        v += 0.35f * tri(phB);
        if ((step & 1) == 0 && inStep < stepLen / 4)              // hi-hat on 8ths
            v += 0.12f * noise() * (1.0f - (float)inStep / (stepLen / 4));
        if ((step & 7) == 4 && inStep < stepLen)                   // snare on 2 & 4
            v += 0.20f * noise() * (1.0f - ts);
        s_music.data[i] = clamp16(v * 14000.0f);
    }
}

// ---------------------------------------------------------------- ndsp
static void chan_setup(int ch, float pan)
{
    float mix[12];
    memset(mix, 0, sizeof mix);
    mix[0] = pan <= 0 ? 1.0f : 1.0f - pan;  // left
    mix[1] = pan >= 0 ? 1.0f : 1.0f + pan;  // right
    ndspChnReset(ch);
    ndspChnSetInterp(ch, NDSP_INTERP_LINEAR);
    ndspChnSetRate(ch, SR);
    ndspChnSetFormat(ch, NDSP_FORMAT_MONO_PCM16);
    ndspChnSetMix(ch, mix);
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

    gen_sfx();
    gen_music();
    for (int i = 0; i < SFX_COUNT; i++)
        if (s_sfx[i].data) DSP_FlushDataCache(s_sfx[i].data, s_sfx[i].n * sizeof(s16));
    if (s_music.data) DSP_FlushDataCache(s_music.data, s_music.n * sizeof(s16));

    chan_setup(MUSIC_CH, 0.0f);
    for (int v = 0; v < SFX_VOICES; v++) chan_setup(SFX_CH0 + v, 0.0f);

    LOGI("audio ok: music %lu samples", (unsigned long)s_music.n);
    s_ok = true;
    return true;
}

bool audio_ok(void) { return s_ok; }

void audio_play_sfx(SfxId id, float pan)
{
    if (!s_ok || id >= SFX_COUNT || !s_sfx[id].data) return;
    int v = s_nextVoice;
    s_nextVoice = (s_nextVoice + 1) % SFX_VOICES;
    int ch = SFX_CH0 + v;
    ndspChnWaveBufClear(ch);
    chan_setup(ch, pan);
    ndspWaveBuf* wb = &s_wbSfx[v];
    memset(wb, 0, sizeof *wb);
    wb->data_vaddr = s_sfx[id].data;
    wb->nsamples   = s_sfx[id].n;
    wb->looping    = false;
    ndspChnWaveBufAdd(ch, wb);
}

void audio_music_toggle(void)
{
    if (!s_ok || !s_music.data) return;
    if (s_musicOn) {
        ndspChnWaveBufClear(MUSIC_CH);
        s_musicOn = false;
    } else {
        chan_setup(MUSIC_CH, 0.0f);
        memset(&s_wbMusic, 0, sizeof s_wbMusic);
        s_wbMusic.data_vaddr = s_music.data;
        s_wbMusic.nsamples   = s_music.n;
        s_wbMusic.looping    = true;
        ndspChnWaveBufAdd(MUSIC_CH, &s_wbMusic);
        s_musicOn = true;
    }
}

bool audio_music_playing(void) { return s_musicOn; }

void audio_set_master(float v)
{
    if (v < 0) v = 0;
    if (v > 1) v = 1;
    s_master = v;
    if (s_ok) ndspSetMasterVol(v);
}

float audio_get_master(void) { return s_master; }

void audio_shutdown(void)
{
    if (s_ok) {
        for (int ch = 0; ch < SFX_CH0 + SFX_VOICES; ch++) ndspChnWaveBufClear(ch);
        ndspExit();
    }
    for (int i = 0; i < SFX_COUNT; i++) if (s_sfx[i].data) linearFree(s_sfx[i].data);
    if (s_music.data) linearFree(s_music.data);
    memset(s_sfx, 0, sizeof s_sfx);
    memset(&s_music, 0, sizeof s_music);
    s_ok = false;
    s_musicOn = false;
}
