// screens.c - see screens.h
#include "ui/screens.h"
#include "ui/ui2d.h"
#include "engine/input.h"
#include "engine/mathx.h"
#include "audio/audio.h"
#include <stdio.h>
#include <string.h>

// ------------------------------------------------------------------ loading screen
static const char* kTips[] = {
    "Tap B to jump. Hold B to sprint - watch the blue stamina bar.",
    "D-pad Left/Right turns the camera. Tap R to snap it behind you.",
    "Hold R on foot to aim over your shoulder. Gyro aim is in Options.",
    "Stop your car in the Spray Away marker to clear your heat.",
    "Hold L to lock on to the nearest troublemaker. Tap again to switch.",
    "Changing cars while nobody's watching knocks off a heat star.",
    "Hidden mixtapes are scattered around Port Vesper. Find all 20!",
    "Six orange ramps hide stunt jumps. Hit them at full speed.",
    "Tap PHONE on the bottom screen for the map, gigs and options.",
    "In a car, D-pad Up/Down changes the radio station.",
    "Y is a dodge roll on foot. Great against charging bosses.",
    "Push the 3D slider up for depth - the game lowers detail to keep up.",
};
#define NTIPS ((int)(sizeof kTips / sizeof kTips[0]))

#define SKY_TOP   0x2A1450
#define SKY_MID   0xC8508C
#define SKY_BOT   0xFF9A5A

static void sun(float cx, float cy, float r, float t)
{
    ui_circle(cx, cy, r + 6, UIC(0xFFB070, 60));
    ui_circle(cx, cy, r, UIC(0xFFD060, 255));
    ui_circle(cx, cy + r * 0.35f, r * 0.8f, UIC(0xFF8A50, 120));
    // retro stripes slide downward
    for (int i = 0; i < 6; i++) {
        float y = cy + 4 + i * (r * 0.17f) + fmodf(t * 6.0f, r * 0.17f);
        float th = 1.0f + i * 1.2f;
        if (y + th > cy + r) break;
        float dy = y - cy;
        float hw = sqrtf(maxf(0, r * r - dy * dy));
        ui_rect(cx - hw, y, hw * 2, th, UIC(SKY_BOT, 255));
    }
}

void loading_draw_top(int eye, float slider, float progress, float t)
{
    float es = eye ? 1.0f : -1.0f;
    float far = -es * slider * 5.0f, mid = -es * slider * 2.0f, near = es * slider * 3.0f;
    ui_grad(0, 0, 400, 130, UIC(SKY_TOP, 255), UIC(SKY_MID, 255));
    ui_grad(0, 130, 400, 70, UIC(SKY_MID, 255), UIC(SKY_BOT, 255));
    // twinkling stars
    for (int i = 0; i < 26; i++) {
        float x = (float)(hash3(i, 1, 2) % 400) + far, y = (float)(hash3(i, 3, 4) % 90);
        float tw = 0.5f + 0.5f * sinf(t * 3.0f + i);
        ui_rect(x, y, 2, 2, UIC(0xFFFFFF, (u8)(120 + 120 * tw)));
    }
    sun(200 + far, 150, 62, t);
    // skyline rises with progress
    for (int i = 0; i < 20; i++) {
        float bw = 14.0f + (float)(hash3(i, 7, 1) % 14);
        float x = i * 20.5f - 6 + mid;
        float hmax = 30.0f + (float)(hash3(i, 9, 2) % 80);
        float k = clampf(progress * 1.5f - (float)(hash3(i, 5, 5) % 100) / 200.0f, 0, 1);
        k = 1.0f - (1.0f - k) * (1.0f - k);
        float h = hmax * k;
        if (h < 1) continue;
        float y = 200 - h;
        ui_rect(x, y, bw, h, UIC(0x2A1A40, 255));
        // lit windows appear as the city "loads"
        for (int wy = 0; wy < (int)(h / 9); wy++) {
            for (int wx = 0; wx < (int)(bw / 6); wx++) {
                u32 hh = hash3(i * 31 + wx, wy, 3);
                if ((hh % 100) > (u32)(progress * 85)) continue;
                ui_rect(x + 2 + wx * 6, y + 4 + wy * 9, 3, 4, UIC(0xFFE08A, 230));
            }
        }
        if (hmax > 90 && k >= 1.0f) ui_rect(x + bw * 0.5f - 0.5f, y - 10, 1, 10, UIC(0x2A1A40, 255));
    }
    // road + car
    ui_rect(0, 200, 400, 40, UIC(0x1A1424, 255));
    for (int i = 0; i < 12; i++) {
        float x = fmodf(i * 40.0f - t * 120.0f, 480.0f) - 40.0f + near;
        ui_rect(x, 218, 20, 3, UIC(0xE6C83C, 255));
    }
    float cx = fmodf(t * 70.0f, 520.0f) - 60.0f + near;
    ui_rect(cx, 196, 52, 12, UIC(0xF0C020, 255));
    ui_rect(cx + 12, 188, 26, 9, UIC(0xF0C020, 255));
    ui_rect(cx + 15, 190, 9, 6, UIC(0x2E3A4E, 255));
    ui_rect(cx + 26, 190, 9, 6, UIC(0x2E3A4E, 255));
    ui_circle(cx + 12, 209, 5, UIC(0x101010, 255));
    ui_circle(cx + 40, 209, 5, UIC(0x101010, 255));
    ui_tri(cx + 52, 199, cx + 110, 192, cx + 110, 212, UIC(0xFFF4C0, 70));
    // title
    float wob = sinf(t * 2.0f) * 2.0f;
    ui_text_shadow(200 + near * 1.5f, 18 + wob, 1.35f, UIC(0xFFFFFF, 255), AL_CENTER, "OPEN CITY 3DS");
    ui_text_shadow(200 + near * 1.2f, 60 + wob * 0.5f, 0.6f, UIC(0xFFD060, 255), AL_CENTER, "P  O  R  T     V  E  S  P  E  R");
}

void loading_draw_bottom(float progress, const char* step, float t, bool done)
{
    ui_grad(0, 0, 320, 240, UIC(0x141830, 255), UIC(0x2A1450, 255));
    // spinning hubcap
    float cx = 160, cy = 64;
    ui_circle(cx, cy, 30, UIC(0x101010, 255));
    ui_circle(cx, cy, 20, UIC(0xB8BCC8, 255));
    for (int i = 0; i < 5; i++) {
        float a = t * (done ? 1.5f : 6.0f) + i * 1.2566f;
        ui_line(cx, cy, cx + cosf(a) * 18, cy + sinf(a) * 18, 3, UIC(0x6A6E7A, 255));
    }
    ui_circle(cx, cy, 5, UIC(0xFFD040, 255));
    // segmented progress bar
    int segs = 20;
    for (int i = 0; i < segs; i++) {
        bool on = (float)i / segs < progress;
        ui_rect(20 + i * 14.0f, 112, 12, 14, on ? UIC(i % 2 ? 0xFF70C0 : 0xFFD040, 255) : UIC(0x2C3354, 255));
    }
    ui_text(160, 132, 0.5f, UIC(0xFFFFFF, 255), AL_CENTER, "%d%%", (int)(progress * 100.0f + 0.5f));
    ui_text(160, 152, 0.45f, UIC(0x9AA0C8, 255), AL_CENTER, "%s", done ? "Port Vesper is ready." : step);
    int tip = ((int)(t / 4.5f)) % NTIPS;
    ui_panel(10, 178, 300, 40, UIC(0x101428, 200), UIC(0x404A78, 255));
    ui_text_wrap(18, 182, 284, 0.4f, UIC(0xD0D8FF, 255), kTips[tip]);
    if (done && fmodf(t, 1.0f) < 0.65f) ui_text(160, 222, 0.45f, UIC(0xFFD040, 255), AL_CENTER, "Press A or tap to continue");
}

// ------------------------------------------------------------------ title
static int s_titleSel;

int title_update(bool hasSave)
{
    int n = hasSave ? 4 : 3;
    if (in.down & KEY_DUP) { s_titleSel = (s_titleSel + n - 1) % n; audio_sfx(SFX_SELECT, 0.6f, 0); }
    if (in.down & KEY_DDOWN) { s_titleSel = (s_titleSel + 1) % n; audio_sfx(SFX_SELECT, 0.6f, 0); }
    int pick = -1;
    if (in.down & (KEY_A | KEY_START)) pick = s_titleSel;
    for (int i = 0; i < n; i++) if (touch_hit(60, 40 + i * 46, 200, 40)) pick = i;
    if (pick < 0) return TITLE_NONE;
    audio_sfx(SFX_BLIP, 1.0f, 0);
    static const int withSave[4] = { TITLE_CONTINUE, TITLE_NEW, TITLE_OPTIONS, TITLE_CREDITS };
    static const int noSave[3] = { TITLE_NEW, TITLE_OPTIONS, TITLE_CREDITS };
    return hasSave ? withSave[pick] : noSave[pick];
}

void title_draw_top(float t)
{
    ui_grad(0, 0, 400, 70, UIC(0x000000, 150), UIC(0x000000, 0));
    float wob = sinf(t * 1.6f) * 2.0f;
    ui_text_shadow(200, 10 + wob, 1.4f, UIC(0xFFFFFF, 255), AL_CENTER, "OPEN CITY 3DS");
    ui_text_shadow(200, 52, 0.55f, UIC(0xFFD060, 255), AL_CENTER, "a Port Vesper crime comedy");
    if (fmodf(t, 1.2f) < 0.8f) ui_text_shadow(200, 214, 0.45f, UIC(0xFFFFFF, 230), AL_CENTER, "Choose an option on the touch screen");
}

void title_draw_bottom(bool hasSave, float t)
{
    (void)t;
    ui_grad(0, 0, 320, 240, UIC(0x141830, 255), UIC(0x2A1450, 255));
    static const char* withSave[4] = { "Continue", "New Game", "Options", "Credits" };
    static const char* noSave[3] = { "New Game", "Options", "Credits" };
    int n = hasSave ? 4 : 3;
    for (int i = 0; i < n; i++) ui_button(60, 40 + i * 46, 200, 40, hasSave ? withSave[i] : noSave[i], i == s_titleSel);
    ui_text(160, 6, 0.42f, UIC(0x9AA0C8, 255), AL_CENTER, "D-pad + A, or tap");
    ui_text(160, 224, 0.34f, UIC(0x6A70A0, 255), AL_CENTER, "Original game. All art and audio generated by code.");
}

// ------------------------------------------------------------------ character creator
static const u32 kJackets[8] = { 0xE05050, 0x3A6AD0, 0x40A060, 0xF0B030, 0x8A4AC0, 0x202428, 0xF07AB0, 0x40B8C8 };
static const u32 kPants[6]   = { 0x2A3048, 0x5A4A3A, 0x1E1E24, 0x6A7A90, 0x806048, 0xB8B0A0 };
static const u32 kSkins[5]   = { 0xF0C8A0, 0xD8A880, 0xB07850, 0x80583A, 0x5A3E28 };
static const u32 kHairs[6]   = { 0x2A2018, 0x5A3A20, 0xD8B060, 0x8A2A20, 0x909090, 0x40A0E0 };
static CreatorResult s_cr;
static int s_cj, s_cp, s_cs, s_ch, s_crow;

void creator_reset(void)
{
    memset(&s_cr, 0, sizeof s_cr);
    snprintf(s_cr.name, sizeof s_cr.name, "Sam Kestrel");
    s_cj = 0; s_cp = 0; s_cs = 1; s_ch = 0; s_crow = 0;
    s_cr.difficulty = 1;
}

const CreatorResult* creator_result(void)
{
    s_cr.jacket = kJackets[s_cj];
    s_cr.pants = kPants[s_cp];
    s_cr.skin = kSkins[s_cs];
    s_cr.hair = kHairs[s_ch];
    return &s_cr;
}

static void edit_name(void)
{
    SwkbdState kb;
    char buf[20];
    swkbdInit(&kb, SWKBD_TYPE_WESTERN, 2, 16);
    swkbdSetHintText(&kb, "Your name");
    swkbdSetInitialText(&kb, s_cr.name);
    swkbdSetValidation(&kb, SWKBD_NOTEMPTY_NOTBLANK, 0, 0);
    SwkbdButton b = swkbdInputText(&kb, buf, sizeof buf);
    if (b == SWKBD_BUTTON_CONFIRM && buf[0]) snprintf(s_cr.name, sizeof s_cr.name, "%s", buf);
}

int creator_update(void)
{
    if (touch_hit(10, 6, 300, 30)) { edit_name(); return 0; }
    for (int i = 0; i < 8; i++) if (touch_hit(70 + i * 30, 46, 26, 26)) s_cj = i;
    for (int i = 0; i < 6; i++) if (touch_hit(70 + i * 30, 80, 26, 26)) s_cp = i;
    for (int i = 0; i < 5; i++) if (touch_hit(70 + i * 30, 114, 26, 26)) s_cs = i;
    for (int i = 0; i < 6; i++) if (touch_hit(70 + i * 30, 148, 26, 26)) s_ch = i;
    for (int i = 0; i < 3; i++) if (touch_hit(70 + i * 62, 182, 58, 24)) s_cr.difficulty = i;
    // D-pad: rows / values
    if (in.down & KEY_DUP) s_crow = (s_crow + 6) % 7;
    if (in.down & KEY_DDOWN) s_crow = (s_crow + 1) % 7;
    int d = (in.down & KEY_DRIGHT) ? 1 : (in.down & KEY_DLEFT) ? -1 : 0;
    if (d) {
        switch (s_crow) {
            case 1: s_cj = (s_cj + 8 + d) % 8; break;
            case 2: s_cp = (s_cp + 6 + d) % 6; break;
            case 3: s_cs = (s_cs + 5 + d) % 5; break;
            case 4: s_ch = (s_ch + 6 + d) % 6; break;
            case 5: s_cr.difficulty = (s_cr.difficulty + 3 + d) % 3; break;
        }
        audio_sfx(SFX_SELECT, 0.5f, 0);
    }
    if ((in.down & KEY_A) && s_crow == 0) edit_name();
    if (touch_hit(200, 210, 112, 28) || ((in.down & KEY_A) && s_crow == 6) || (in.down & KEY_START)) { audio_sfx(SFX_PASS, 0.6f, 0); return 1; }
    if (touch_hit(8, 210, 80, 28) || (in.down & KEY_B)) return -1;
    return 0;
}

static void swatches(float y, const u32* c, int n, int sel, const char* label, bool rowHot)
{
    ui_text(8, y + 4, 0.42f, rowHot ? UIC(0xFFD040, 255) : UIC(0xC8CCE8, 255), AL_LEFT, "%s", label);
    for (int i = 0; i < n; i++) {
        float x = 70 + i * 30.0f;
        if (i == sel) ui_rect(x - 2, y - 2, 30, 30, UIC(0xFFD040, 255));
        ui_rect(x, y, 26, 26, UIC(c[i], 255));
    }
}

void creator_draw_bottom(void)
{
    static const char* diff[3] = { "Easy", "Normal", "Hard" };
    ui_rect(0, 0, 320, 240, UIC(0x141830, 255));
    ui_panel(10, 6, 300, 30, s_crow == 0 ? UIC(0x4A5C9A, 255) : UIC(0x232A44, 255), UIC(0xFFD040, 255));
    ui_text(18, 12, 0.5f, UIC(0xFFFFFF, 255), AL_LEFT, "Name: %s", s_cr.name);
    ui_text(302, 14, 0.36f, UIC(0x9AA0C8, 255), AL_RIGHT, "tap to edit");
    swatches(46, kJackets, 8, s_cj, "Jacket", s_crow == 1);
    swatches(80, kPants, 6, s_cp, "Pants", s_crow == 2);
    swatches(114, kSkins, 5, s_cs, "Skin", s_crow == 3);
    swatches(148, kHairs, 6, s_ch, "Hair", s_crow == 4);
    ui_text(8, 186, 0.42f, s_crow == 5 ? UIC(0xFFD040, 255) : UIC(0xC8CCE8, 255), AL_LEFT, "Difficulty");
    for (int i = 0; i < 3; i++) ui_button(70 + i * 62, 182, 58, 24, diff[i], s_cr.difficulty == i);
    ui_button(8, 210, 80, 28, "Back", false);
    ui_button(200, 210, 112, 28, "START!", s_crow == 6);
}

void creator_draw_top(void)
{
    ui_text_shadow(200, 8, 0.7f, UIC(0xFFFFFF, 255), AL_CENTER, "Who's the courier?");
    ui_text_shadow(200, 214, 0.42f, UIC(0xFFD060, 255), AL_CENTER, "Sam Kestrel - Zippy Parcel's fastest (and clumsiest) driver");
}

// ------------------------------------------------------------------ credits
static const char* kCredits[] = {
    "OPEN CITY 3DS",
    "a Port Vesper crime comedy",
    "",
    "Game design, code, city, models,",
    "music and sound: generated from code",
    "for this project",
    "",
    "STARRING",
    "Sam Kestrel - courier, accidental legend",
    "Auntie Pearl - noodle queen of the boardwalk",
    "Lenny Two-Tone - fixer, liar, sharp dresser",
    "Madame Corvina - collector of snow globes",
    "Big Rust - Chrome Gulls boss, good sport",
    "Pip Sparrow - gossip, fast runner",
    "Dot - Zippy Parcel dispatch",
    "",
    "RADIO",
    "VSPR 88.1 Neon Drive",
    "Gull FM 97.3",
    "Lo-Tide Radio 104.5",
    "(all songs procedurally synthesized)",
    "",
    "BUILT WITH",
    "devkitPro / devkitARM toolchain",
    "libctru - zlib license",
    "citro3d - zlib license",
    "citro2d - zlib license",
    "picasso shader assembler",
    "makerom (Project_CTR) & bannertool",
    "",
    "No copyrighted assets were used.",
    "All names, places and brands are fictional.",
    "",
    "Thanks for playing!",
};
#define NCRED ((int)(sizeof kCredits / sizeof kCredits[0]))
static float s_credT;
static bool  s_ending;

void credits_reset(bool ending) { s_credT = 0; s_ending = ending; }

bool credits_update(float dt)
{
    s_credT += dt;
    if (in.down & (KEY_B | KEY_START)) return true;
    if (s_credT > (s_ending ? 8.0f : 0.0f) + NCRED * 1.1f + 8.0f) return true;
    return false;
}

void credits_draw_top(float t)
{
    (void)t;
    ui_grad(0, 0, 400, 240, UIC(SKY_TOP, 255), UIC(0x0A0818, 255));
    if (s_ending && s_credT < 8.0f) {
        ui_text_shadow(200, 70, 1.1f, UIC(0xFFD060, 255), AL_CENTER, "THE END");
        ui_text_shadow(200, 116, 0.5f, UIC(0xFFFFFF, 255), AL_CENTER, "Pearl & Kestrel Shipping is open for business.");
        ui_text_shadow(200, 136, 0.45f, UIC(0xC8CCE8, 255), AL_CENTER, "Port Vesper is yours to explore. Keep playing!");
        return;
    }
    float base = s_credT - (s_ending ? 8.0f : 0.0f);
    for (int i = 0; i < NCRED; i++) {
        float y = 250 + i * 22.0f - base * 22.0f;
        if (y < -20 || y > 250) continue;
        bool head = kCredits[i][0] && (i == 0 || kCredits[i - 1][0] == 0);
        ui_text_shadow(200, y, head ? 0.6f : 0.45f, head ? UIC(0xFFD060, 255) : UIC(0xFFFFFF, 255), AL_CENTER, "%s", kCredits[i]);
    }
}

void credits_draw_bottom(float t)
{
    ui_grad(0, 0, 320, 240, UIC(0x0A0818, 255), UIC(0x141830, 255));
    ui_star(160, 90, 30 + 4 * sinf(t * 2.0f), UIC(0xFFD060, 255));
    ui_text(160, 150, 0.45f, UIC(0xC8CCE8, 255), AL_CENTER, "B / START to skip");
}
