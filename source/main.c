// main.c - OpenCity3DS Milestone 1: hardware test app.
//
// Top screen (stereoscopic):   every button, Circle Pad (raw + deadzoned), C-Stick,
//                              gyro, accelerometer, 3D-slider depth test, FPS, model.
// Bottom screen (touch):       touch trail + coordinates, big sound-test buttons.
// Exit: START+SELECT (START alone is reserved for the future pause menu).
#include <3ds.h>
#include <citro2d.h>
#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

#include "audio.h"
#include "log.h"

#define TOP_W 400
#define BOT_W 320
#define SCR_H 240

// ---------------------------------------------------------------- colors
#define COL_BG      C2D_Color32(0x1B, 0x14, 0x2E, 0xFF)
#define COL_BG2     C2D_Color32(0x10, 0x22, 0x2A, 0xFF)
#define COL_PANEL   C2D_Color32(0x2E, 0x26, 0x4A, 0xFF)
#define COL_ON      C2D_Color32(0xFF, 0xC8, 0x3C, 0xFF)
#define COL_DOWN    C2D_Color32(0xFF, 0xFF, 0xFF, 0xFF)
#define COL_TEXT    C2D_Color32(0xF0, 0xEC, 0xFF, 0xFF)
#define COL_DIM     C2D_Color32(0x8A, 0x84, 0xA8, 0xFF)
#define COL_ACCENT  C2D_Color32(0x3C, 0xD2, 0xC8, 0xFF)
#define COL_WARN    C2D_Color32(0xFF, 0x6A, 0x5A, 0xFF)

// ---------------------------------------------------------------- input state
typedef struct {
    u32 down, held, up;
    circlePosition cpRaw, csRaw;
    float cpX, cpY, cpMag;   // deadzoned, radially normalized -1..1
    touchPosition touch;
    angularRate gyro;
    accelVector accel;
    u32 flash[32];           // frames remaining to flash a "just pressed" key
} Input;

#define CP_DEADZONE 15.0f
#define CP_MAX      156.0f

static void cp_normalize(const circlePosition* p, float* ox, float* oy, float* omag)
{
    float x = p->dx, y = p->dy;
    float m = sqrtf(x * x + y * y);
    if (m < CP_DEADZONE) { *ox = *oy = *omag = 0.0f; return; }
    float n = (m - CP_DEADZONE) / (CP_MAX - CP_DEADZONE);
    if (n > 1.0f) n = 1.0f;
    *ox = x / m * n;
    *oy = y / m * n;
    *omag = n;
}

static void input_poll(Input* in)
{
    hidScanInput();
    in->down = hidKeysDown();
    in->held = hidKeysHeld();
    in->up   = hidKeysUp();
    hidCircleRead(&in->cpRaw);
    hidCstickRead(&in->csRaw);
    hidTouchRead(&in->touch);
    hidGyroRead(&in->gyro);
    hidAccelRead(&in->accel);
    cp_normalize(&in->cpRaw, &in->cpX, &in->cpY, &in->cpMag);
    for (int b = 0; b < 32; b++) {
        if (in->down & BIT(b)) in->flash[b] = 8;
        else if (in->flash[b]) in->flash[b]--;
    }
}

// ---------------------------------------------------------------- text helper
static C2D_TextBuf s_tb;

static void textf(float x, float y, float scale, u32 col, const char* fmt, ...)
{
    char buf[160];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(buf, sizeof buf, fmt, ap);
    va_end(ap);
    C2D_Text t;
    if (!C2D_TextParse(&t, s_tb, buf)) return;   // buffer full: skip, never crash
    C2D_TextOptimize(&t);
    C2D_DrawText(&t, C2D_WithColor, x, y, 0.5f, scale, scale, col);
}

// ---------------------------------------------------------------- UI pieces
typedef struct { u32 key; const char* name; float x, y; } KeyBox;

static const KeyBox kKeys[] = {
    { KEY_L,      "L",   8,  26 }, { KEY_ZL, "ZL", 44, 26 },
    { KEY_ZR,     "ZR", 316, 26 }, { KEY_R,  "R", 352, 26 },
    { KEY_DUP,    "Up",  44, 52 }, { KEY_DLEFT, "Lt", 8, 72 },
    { KEY_DRIGHT, "Rt",  80, 72 }, { KEY_DDOWN, "Dn", 44, 92 },
    { KEY_X,      "X",  316, 52 }, { KEY_Y, "Y", 280, 72 },
    { KEY_A,      "A",  352, 72 }, { KEY_B, "B", 316, 92 },
    { KEY_SELECT, "SEL", 140, 92 }, { KEY_START, "START", 210, 92 },
};
#define NUM_KEYS (sizeof kKeys / sizeof kKeys[0])

static int key_bit(u32 key) { for (int b = 0; b < 32; b++) if (key == BIT(b)) return b; return 0; }

static void draw_keys(const Input* in, float dx)
{
    for (unsigned i = 0; i < NUM_KEYS; i++) {
        const KeyBox* k = &kKeys[i];
        float w = (k->key == KEY_START || k->key == KEY_SELECT) ? 52 : 34;
        u32 c = COL_PANEL;
        if (in->flash[key_bit(k->key)]) c = COL_DOWN;
        else if (in->held & k->key) c = COL_ON;
        C2D_DrawRectSolid(k->x + dx, k->y, 0.4f, w, 18, c);
        textf(k->x + dx + 4, k->y + 2, 0.45f, (c == COL_PANEL) ? COL_TEXT : COL_BG, "%s", k->name);
    }
}

static void draw_stick(float cx, float cy, float r, float nx, float ny, bool active, const char* label, float dx)
{
    C2D_DrawCircleSolid(cx + dx, cy, 0.3f, r, COL_PANEL);
    C2D_DrawCircleSolid(cx + dx, cy, 0.31f, r * (CP_DEADZONE / CP_MAX), COL_BG);   // deadzone
    C2D_DrawCircleSolid(cx + dx + nx * r, cy - ny * r, 0.35f, 6, active ? COL_ACCENT : COL_DIM);
    textf(cx + dx - r, cy + r + 2, 0.4f, COL_DIM, "%s", label);
}

// Stereo depth cards: depth > 0 = behind the screen, < 0 = pops out.
// Positive parallax: left eye shifted left, right eye shifted right.
static void draw_depth_test(float slider, int eye /* -1 left, +1 right */)
{
    // Not static: C2D_Color32 is an inline function, not a compile-time constant.
    const struct { float depth; u32 col; const char* label; } cards[] = {
        { 1.0f,  C2D_Color32(0x5A, 0x3C, 0xB4, 0xFF), "far"  },
        { 0.0f,  C2D_Color32(0x3C, 0xD2, 0xC8, 0xFF), "screen" },
        { -1.0f, C2D_Color32(0xFF, 0x6A, 0x5A, 0xFF), "near" },
    };
    const float maxShift = 6.0f;
    for (int i = 0; i < 3; i++) {
        float off = eye * cards[i].depth * slider * maxShift;
        // Empty band between the D-pad boxes and the face-button boxes.
        float x = 112 + i * 62 + off, y = 30;
        C2D_DrawRectSolid(x, y, 0.45f + i * 0.01f, 50, 40, cards[i].col);
        textf(x + 4, y + 24, 0.4f, COL_BG, "%s", cards[i].label);
    }
}

static const char* model_name(u8 m)
{
    switch (m) {
        case CFG_MODEL_3DS:    return "Old 3DS";
        case CFG_MODEL_3DSXL:  return "Old 3DS XL";
        case CFG_MODEL_N3DS:   return "New 3DS";
        case CFG_MODEL_2DS:    return "2DS";
        case CFG_MODEL_N3DSXL: return "New 3DS XL";
        case CFG_MODEL_N2DSXL: return "New 2DS XL";
        default:               return "Unknown";
    }
}

typedef struct {
    bool isNew3ds;
    u8 model, battery, charging;
    float fps, frameMs;
    int hookEvents;
    const char* lastHook;
} SysInfo;

static void draw_top(const Input* in, const SysInfo* si, float slider, int eye)
{
    // UI stays at screen depth (no shift) so it stays readable; only the depth cards move.
    const float dx = 0.0f;
    textf(8, 4, 0.5f, COL_ON, "OPEN CITY 3DS  -  M1 hardware test");
    textf(250, 4, 0.45f, COL_DIM, "%.0f fps %.1fms", si->fps, si->frameMs);

    draw_keys(in, dx);

    draw_stick(48, 150, 34, in->cpX, in->cpY, in->cpMag > 0, "Circle Pad", dx);
    textf(8, 200, 0.4f, COL_TEXT, "raw %4d,%4d  n %.2f,%.2f",
          in->cpRaw.dx, in->cpRaw.dy, in->cpX, in->cpY);
    textf(8, 214, 0.4f, COL_TEXT, "mag %.2f  %s", in->cpMag,
          in->cpMag > 0.75f ? "RUN" : in->cpMag > 0 ? "walk" : "idle");

    float cx = 0, cy = 0, cm = 0;
    cp_normalize(&in->csRaw, &cx, &cy, &cm);
    draw_stick(140, 150, 22, cx, cy, si->isNew3ds && cm > 0, si->isNew3ds ? "C-Stick" : "C-Stick (n/a)", dx);

    textf(176, 124, 0.4f, COL_TEXT, "Gyro  %6d %6d %6d", in->gyro.x, in->gyro.y, in->gyro.z);
    textf(176, 138, 0.4f, COL_TEXT, "Accel %6d %6d %6d", in->accel.x, in->accel.y, in->accel.z);

    textf(176, 186, 0.4f, COL_TEXT, "3D slider %.2f", slider);
    textf(176, 200, 0.4f, COL_DIM, "%s %s | batt %u/5%s",
          model_name(si->model), si->isNew3ds ? "(804MHz)" : "(268MHz)",
          si->battery, si->charging ? " chg" : "");
    textf(176, 214, 0.4f, COL_DIM, "APT events %d (%s)", si->hookEvents, si->lastHook);
    textf(8, 228, 0.38f, COL_DIM, "START+SELECT: exit");

    draw_depth_test(slider, eye);
}

// ---------------------------------------------------------------- bottom screen
typedef struct { float x, y, w, h; const char* label; } Button;

enum { BTN_BLIP, BTN_COIN, BTN_HORN, BTN_POOF, BTN_MUSIC, BTN_VOLDN, BTN_VOLUP, BTN_LOG, BTN_COUNT };
static const Button kBtns[BTN_COUNT] = {   // all >= 32x32 px for fingertips
    {   8, 150, 72, 40, "Blip" }, {  86, 150, 72, 40, "Coin" },
    { 164, 150, 72, 40, "Horn" }, { 242, 150, 70, 40, "Poof" },
    {   8, 196, 72, 40, "Music" }, { 86, 196, 72, 40, "Vol -" },
    { 164, 196, 72, 40, "Vol +" }, { 242, 196, 70, 40, "Log" },
};

#define TRAIL 48
static struct { s16 x[TRAIL], y[TRAIL]; int head, count; } s_trail;

static int button_hit(const touchPosition* t)
{
    for (int i = 0; i < BTN_COUNT; i++) {
        const Button* b = &kBtns[i];
        if (t->px >= b->x && t->px < b->x + b->w && t->py >= b->y && t->py < b->y + b->h) return i;
    }
    return -1;
}

static void draw_bottom(const Input* in, int pressedBtn)
{
    // touch pad area
    C2D_DrawRectSolid(4, 4, 0.2f, BOT_W - 8, 140, COL_PANEL);
    for (int i = 0; i < s_trail.count; i++) {
        int idx = (s_trail.head - 1 - i + TRAIL) % TRAIL;
        float r = 5.0f - 4.0f * i / TRAIL;
        C2D_DrawCircleSolid(s_trail.x[idx], s_trail.y[idx], 0.3f, r, COL_ACCENT);
    }
    if (in->held & KEY_TOUCH) {
        C2D_DrawRectSolid(in->touch.px - 10, in->touch.py, 0.4f, 21, 1, COL_ON);
        C2D_DrawRectSolid(in->touch.px, in->touch.py - 10, 0.4f, 1, 21, COL_ON);
        textf(10, 8, 0.45f, COL_TEXT, "touch %3u,%3u", in->touch.px, in->touch.py);
    } else {
        textf(10, 8, 0.45f, COL_DIM, "touch here (stylus or finger)");
    }
    textf(10, 124, 0.4f, COL_DIM, "Sound test  |  master %.0f%%  |  DSP %s",
          audio_get_master() * 100.0f, audio_ok() ? "ok" : "MISSING");

    for (int i = 0; i < BTN_COUNT; i++) {
        const Button* b = &kBtns[i];
        bool on = (i == pressedBtn) || (i == BTN_MUSIC && audio_music_playing());
        C2D_DrawRectSolid(b->x, b->y, 0.4f, b->w, b->h, on ? COL_ON : COL_PANEL);
        textf(b->x + 8, b->y + 12, 0.5f, on ? COL_BG : COL_TEXT, "%s", b->label);
    }
    if (!audio_ok())
        textf(10, 100, 0.4f, COL_WARN, "No audio: run DSP1 to dump sdmc:/3ds/dspfirm.cdc");
}

// ---------------------------------------------------------------- APT hook (sleep/HOME)
static SysInfo s_si;
static aptHookCookie s_hook;

static void apt_hook(APT_HookType t, void* param)
{
    (void)param;
    s_si.hookEvents++;
    switch (t) {
        case APTHOOK_ONSUSPEND: s_si.lastHook = "suspend"; log_flush(); break;
        case APTHOOK_ONSLEEP:   s_si.lastHook = "sleep";   log_flush(); break;
        case APTHOOK_ONRESTORE: s_si.lastHook = "restore"; break;
        case APTHOOK_ONWAKEUP:  s_si.lastHook = "wakeup";  break;
        case APTHOOK_ONEXIT:    s_si.lastHook = "exit";    log_flush(); break;
        default:                s_si.lastHook = "other";   break;
    }
}

// ---------------------------------------------------------------- main
int main(int argc, char** argv)
{
    (void)argc; (void)argv;

    gfxInitDefault();
    gfxSet3D(true);                               // stereo allowed; slider decides
    C3D_Init(C3D_DEFAULT_CMDBUF_SIZE);
    C2D_Init(C2D_DEFAULT_MAX_OBJECTS);
    C2D_Prepare();

    C3D_RenderTarget* topL = C2D_CreateScreenTarget(GFX_TOP, GFX_LEFT);
    C3D_RenderTarget* topR = C2D_CreateScreenTarget(GFX_TOP, GFX_RIGHT);
    C3D_RenderTarget* bot  = C2D_CreateScreenTarget(GFX_BOTTOM, GFX_LEFT);
    s_tb = C2D_TextBufNew(4096);

    log_init();
    cfguInit();
    ptmuInit();

    s_si.lastHook = "-";
    APT_CheckNew3DS(&s_si.isNew3ds);
    if (s_si.isNew3ds) osSetSpeedupEnable(true);  // 804 MHz + L2 only on New 3DS
    CFGU_GetSystemModel(&s_si.model);
    LOGI("model=%s new3ds=%d sd_log=%d", model_name(s_si.model), s_si.isNew3ds, log_sd_ok());

    HIDUSER_EnableGyroscope();
    HIDUSER_EnableAccelerometer();
    aptHook(&s_hook, apt_hook, NULL);

    audio_init();

    Input in;
    memset(&in, 0, sizeof in);
    u64 lastMs = osGetTime();
    float fpsAcc = 0; int fpsFrames = 0;
    int pressedBtn = -1, pressedTimer = 0, batteryTimer = 0;

    while (aptMainLoop()) {
        input_poll(&in);
        if ((in.held & KEY_START) && (in.held & KEY_SELECT)) break;

        // ---- timing
        u64 now = osGetTime();
        float dt = (now - lastMs) / 1000.0f;
        lastMs = now;
        s_si.frameMs = dt * 1000.0f;
        fpsAcc += dt; fpsFrames++;
        if (fpsAcc >= 0.5f) { s_si.fps = fpsFrames / fpsAcc; fpsAcc = 0; fpsFrames = 0; }
        if (--batteryTimer <= 0) {
            PTMU_GetBatteryLevel(&s_si.battery);
            PTMU_GetBatteryChargeState(&s_si.charging);
            batteryTimer = 120;
        }

        // ---- face buttons double as sound triggers
        if (in.down & KEY_A) audio_play_sfx(SFX_BLIP, 0.5f);
        if (in.down & KEY_B) audio_play_sfx(SFX_COIN, -0.5f);
        if (in.down & KEY_X) audio_play_sfx(SFX_POOF, 0.0f);
        if (in.down & KEY_Y) audio_play_sfx(SFX_HORN, 0.0f);

        // ---- touch
        if (in.held & KEY_TOUCH) {
            if (in.touch.py < 144) {
                s_trail.x[s_trail.head] = in.touch.px;
                s_trail.y[s_trail.head] = in.touch.py;
                s_trail.head = (s_trail.head + 1) % TRAIL;
                if (s_trail.count < TRAIL) s_trail.count++;
            }
        } else if (s_trail.count > 0 && (fpsFrames & 1)) {
            s_trail.count--;   // fade the trail out
        }
        if (in.down & KEY_TOUCH) {
            int b = button_hit(&in.touch);
            if (b >= 0) {
                pressedBtn = b; pressedTimer = 8;
                float pan = (in.touch.px / (float)BOT_W) * 2.0f - 1.0f;
                switch (b) {
                    case BTN_BLIP:  audio_play_sfx(SFX_BLIP, pan); break;
                    case BTN_COIN:  audio_play_sfx(SFX_COIN, pan); break;
                    case BTN_HORN:  audio_play_sfx(SFX_HORN, pan); break;
                    case BTN_POOF:  audio_play_sfx(SFX_POOF, pan); break;
                    case BTN_MUSIC: audio_music_toggle(); break;
                    case BTN_VOLDN: audio_set_master(audio_get_master() - 0.1f); break;
                    case BTN_VOLUP: audio_set_master(audio_get_master() + 0.1f); break;
                    case BTN_LOG:   LOGI("log test button, fps=%.1f", s_si.fps); log_flush(); break;
                }
            }
        }
        if (pressedTimer > 0 && --pressedTimer == 0) pressedBtn = -1;

        // ---- render
        float slider = osGet3DSliderState();
        C2D_TextBufClear(s_tb);
        C3D_FrameBegin(C3D_FRAME_SYNCDRAW);

        C2D_TargetClear(topL, COL_BG);
        C2D_SceneBegin(topL);
        draw_top(&in, &s_si, slider, -1);

        if (slider > 0.0f) {
            C2D_TargetClear(topR, COL_BG);
            C2D_SceneBegin(topR);
            draw_top(&in, &s_si, slider, +1);
        }

        C2D_TargetClear(bot, COL_BG2);
        C2D_SceneBegin(bot);
        draw_bottom(&in, pressedBtn);

        C3D_FrameEnd(0);
    }

    aptUnhook(&s_hook);
    audio_shutdown();
    HIDUSER_DisableAccelerometer();
    HIDUSER_DisableGyroscope();
    ptmuExit();
    cfguExit();
    log_shutdown();
    C2D_TextBufDelete(s_tb);
    C2D_Fini();
    C3D_Fini();
    gfxExit();
    return 0;
}
