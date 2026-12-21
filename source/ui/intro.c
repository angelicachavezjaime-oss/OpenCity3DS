// intro.c - see intro.h
#include "ui/intro.h"
#include "ui/ui2d.h"
#include "ui/strings.h"
#include "ui/ease.h"
#include "engine/input.h"
#include "engine/mathx.h"
#include "render/models.h"
#include "audio/audio.h"
#include "game.h"
#include <stdio.h>
#include <string.h>

// ------------------------------------------------------------------ kinetic typography
float kinetic_width(const TextStyle* st, const char* s)
{
    float w = 0, h = 0;
    text_measure(st, s, &w, &h);
    return w;
}

void kinetic_text(float cx, float y, const TextStyle* st, const char* s, float age, float stagger, float dur, int mode, float streakX)
{
    if (!s || !s[0] || age <= 0) return;
    TextStyle ls = *st;
    ls.align = TA_LEFT;
    ls.flags &= ~(u32)(TX_VCENTER | TX_WRAP | TX_ELLIPSIS);
    float total = kinetic_width(&ls, s);
    float x0 = cx - total * 0.5f;
    int n = (int)strlen(s);
    char buf[96];
    int idx = 0;
    for (int i = 0; i < n && i < 90;) {
        int len = 1;
        while (i + len < n && ((u8)s[i + len] & 0xC0) == 0x80) len++;
        memcpy(buf, s, (size_t)i);
        buf[i] = 0;
        float off = i ? kinetic_width(&ls, buf) : 0;
        memcpy(buf, s + i, (size_t)len);
        buf[len] = 0;
        float p = (age - idx * stagger) / dur;
        if (p > 0 && buf[0] != ' ') {
            float dx = 0, dy = 0;
            TextStyle cs = ls;
            cs.alpha = st->alpha * ez_clamp(p * 2.2f);
            switch (mode) {
                case KT_SLIDE: dx = (1.0f - ease_out_back(p)) * 70.0f; break;
                case KT_DROP:  dy = -(1.0f - ease_out_bounce(p)) * 90.0f; break;
                case KT_POP: {
                    float e = ease_out_elastic(p);
                    float cw = kinetic_width(&ls, buf);
                    float k = 0.35f + 0.65f * e;
                    cs.px = st->px * k;
                    dx = cw * (1.0f - k) * 0.5f;
                    dy = st->px * (1.0f - k) * 0.5f;
                } break;
                default: dy = (1.0f - ease_out_back(p)) * st->px * 0.9f; break;
            }
            text_draw(x0 + off + dx, y + dy, &cs, buf);
            if (streakX > -1000.0f) {
                float cw = kinetic_width(&ls, buf);
                float d = fabsf(x0 + off + cw * 0.5f - streakX);
                float a = 1.0f - d / 30.0f;
                if (a > 0) {
                    TextStyle hs = cs;
                    hs.flags &= ~(u32)(TX_SHADOW | TX_OUTLINE | TX_GLOW | TX_GRADIENT);
                    hs.color = hs.color2 = UIC(0xFFFFFF, 255);
                    hs.alpha = cs.alpha * a * 0.9f;
                    text_draw(x0 + off + dx, y + dy, &hs, buf);
                }
            }
        }
        i += len;
        idx++;
    }
}

// ------------------------------------------------------------------ shared backdrop pieces
static void hgrad(float x, float y, float w, float h, u32 left, u32 right)
{
    C2D_DrawRectangle(x, y, 0.5f, w, h, left, right, left, right);
}

static void stars(float t, float dx)
{
    for (int i = 0; i < 34; i++) {
        float x = (float)(hash3(i, 1, 2) % 400) + dx, y = (float)(hash3(i, 3, 4) % 110);
        float tw = 0.5f + 0.5f * sinf(t * (1.5f + (i % 5) * 0.4f) + i);
        ui_rect(x, y, (i % 7) ? 1.5f : 2.5f, (i % 7) ? 1.5f : 2.5f, UIC(0xFFFFFF, (u8)(80 + 150 * tw)));
    }
}

static void striped_sun(float cx, float cy, float r, float t, u32 skyBottom)
{
    for (int i = 4; i >= 1; i--) ui_circle(cx, cy, r + i * 6.0f, UIC(0xFFA060, (u8)(16 + 10 * (4 - i))));
    ui_circle(cx, cy, r, UIC(0xFFD060, 255));
    ui_circle(cx, cy + r * 0.3f, r * 0.85f, UIC(0xFF8A50, 110));
    for (int i = 0; i < 6; i++) {
        float y = cy + 4 + i * (r * 0.16f) + fmodf(t * 5.0f, r * 0.16f);
        float th = 1.0f + i * 1.1f;
        if (y + th > cy + r) break;
        float dy = y - cy;
        float hw = sqrtf(maxf(0, r * r - dy * dy));
        ui_rect(cx - hw, y, hw * 2, th, skyBottom);
    }
}

static void skyline_layer(float t, int layer, float baseY, float speed, u32 color, float hmin, float hmax, bool windows, float dx)
{
    float x = 0, widths[40];
    int n = 0;
    while (x < 640 && n < 40) { widths[n] = 16.0f + (float)(hash3(n, layer, 7) % 26); x += widths[n] + 2; n++; }
    float W = x;
    float off = fmodf(t * speed, W);
    for (int rep = 0; rep < 2; rep++) {
        float bx = -off + rep * W + dx;
        for (int i = 0; i < n; i++, bx += widths[i - 1] + 2) {
            if (bx > 410 || bx + widths[i] < -10) continue;
            float h = hmin + (float)(hash3(i, layer, 3) % 1000) / 1000.0f * (hmax - hmin);
            ui_rect(bx, baseY - h, widths[i], h, color);
            if (hash3(i, layer, 9) % 4 == 0) ui_rect(bx + widths[i] * 0.5f - 0.5f, baseY - h - 8, 1, 8, color);
            if (windows) {
                for (int wy = 0; wy < (int)(h / 9) - 1; wy++)
                    for (int wx = 0; wx < (int)(widths[i] / 6); wx++) {
                        u32 hh = hash3(i * 31 + wx, wy, layer);
                        if (hh % 100 > 38) continue;
                        float flick = (hh % 7 == 0) ? 0.6f + 0.4f * sinf(t * 3 + hh) : 1.0f;
                        ui_rect(bx + 2 + wx * 6, baseY - h + 5 + wy * 9, 3, 4, UIC(0xFFE08A, (u8)(200 * flick)));
                    }
            }
        }
    }
}

static void dusk_backdrop(float t, int eye, float slider, bool sun)
{
    float es = eye ? 1.0f : -1.0f;
    float far = -es * slider * 5.0f, mid = -es * slider * 2.5f;
    ui_grad(0, 0, 400, 120, UIC(0x140C34, 255), UIC(0x6A2A66, 255));
    ui_grad(0, 120, 400, 90, UIC(0x6A2A66, 255), UIC(0xFF8A50, 255));
    stars(t, far);
    if (sun) striped_sun(290 + far, 160, 48, t, UIC(0xFF8A50, 255));
    skyline_layer(t, 0, 212, 4.0f, UIC(0x40225A, 255), 40, 95, false, far * 0.6f);
    skyline_layer(t, 1, 216, 9.0f, UIC(0x2A1442, 255), 30, 80, false, mid);
    skyline_layer(t, 2, 222, 18.0f, UIC(0x170A24, 255), 22, 60, true, 0);
    ui_rect(0, 222, 400, 18, UIC(0x0E0618, 255));
}

static void draw_logo(float age, float t, float cx, float y, float near, bool streakAuto)
{
    TextStyle L = text_style(FONT_DISPLAY, 74, UIC(0xFFFFFF, 255));
    L.flags = TX_NOSCALE | TX_GRADIENT | TX_OUTLINE | TX_GLOW;
    L.color2 = UIC(0xFFC040, 255);
    L.outline = UIC(0x2A0E3A, 255);
    L.glow = UIC(0xFF50A0, (u8)(120 + 60 * sinf(t * 2.0f)));
    float w = kinetic_width(&L, S(STR_GAME_TITLE));
    float sx = -10000.0f;
    if (age > 1.6f) {
        float st = fmodf(age - 1.6f, streakAuto ? 6.0f : 1000.0f);
        if (st < 0.7f) sx = cx - w * 0.5f - 30 + (st / 0.7f) * (w + 60);
    }
    kinetic_text(cx + near, y, &L, S(STR_GAME_TITLE), age - 0.15f, 0.075f, 0.5f, KT_RISE, sx);
    // 3DS badge drops in with a bounce
    float e = ease_out_bounce((age - 1.0f) / 0.75f);
    if (age > 1.0f) {
        float by = y + 74 - (1.0f - e) * 130.0f;
        float bx = cx + w * 0.5f - 64 + near * 1.3f;
        ui_panel(bx, by, 64, 30, UIC(0xFFC040, 255), UIC(0x2A0E3A, 255));
        TextStyle B = text_style(FONT_DISPLAY, 34, UIC(0x2A0E3A, 255));
        B.flags = TX_NOSCALE;
        B.align = TA_CENTER;
        text_draw(bx + 32, by + 1, &B, S(STR_GAME_BADGE));
    }
    // subtitle tracks in
    float sa = smooth_step(1.4f, 2.1f, age);
    if (sa > 0) {
        TextStyle P = text_style(FONT_DISPLAY, 30, UIC(0xFFE8F0, 255));
        P.flags = TX_NOSCALE | TX_SHADOW;
        P.align = TA_CENTER;
        P.alpha = sa;
        P.spacing = 4.0f + 12.0f * (1.0f - ease_out_cubic((age - 1.4f) / 1.0f));
        text_draw(cx + near * 0.8f - 60, y + 78, &P, S(STR_GAME_SUB));
    }
}

// ------------------------------------------------------------------ boot sequence
#define B_LOGO_IN   0.3f
#define B_LOGO_OUT  2.9f
#define B_LEGAL_IN  3.15f
#define B_LEGAL_OUT 6.0f
#define B_TITLE     6.25f

static float s_bt;
static bool  s_snd[5];

void boot_reset(bool skipIntro)
{
    s_bt = skipIntro ? B_TITLE : 0.0f;
    memset(s_snd, 0, sizeof s_snd);
    if (skipIntro) s_snd[0] = s_snd[1] = true;
}

static void cue(int i, float at, int sfx, float vol)
{
    if (!s_snd[i] && s_bt >= at) { s_snd[i] = true; audio_sfx(sfx, vol, 0); }
}

int boot_update(float dt)
{
    s_bt += dt;
    cue(0, B_LOGO_IN, SFX_SWELL, 1.0f);
    cue(1, B_LOGO_IN + 1.25f, SFX_CLICK, 0.9f);
    cue(2, B_TITLE + 0.15f, SFX_WHOOSH, 0.7f);
    cue(3, B_TITLE + 1.05f, SFX_STINGER, 0.9f);
    bool any = (in.down & (KEY_A | KEY_B | KEY_X | KEY_Y | KEY_L | KEY_R | KEY_START | KEY_SELECT |
                           KEY_DUP | KEY_DDOWN | KEY_DLEFT | KEY_DRIGHT)) || in.touchDown;
    if (any && s_bt > 1.5f && s_bt < B_TITLE + 1.9f) {
        s_bt = B_TITLE + 2.5f;
        for (int i = 0; i < 5; i++) s_snd[i] = true;
        return 0;
    }
    if (any && s_bt >= B_TITLE + 1.9f) { audio_sfx(SFX_BLIP, 1.0f, 0); return 1; }
    return 0;
}

static void lantern(float cx, float cy, float a, float pulse)
{
    for (int i = 7; i >= 1; i--) ui_circle(cx, cy, 14 + i * 7 + pulse * 3, UIC(0xFF8A2A, (u8)(a * (10 + 4 * (7 - i)))));
    ui_line(cx, cy - 46, cx, cy - 30, 1.5f, UIC(0x6A4A30, (u8)(255 * a)));
    C2D_DrawEllipseSolid(cx - 22, cy - 28, 0.5f, 44, 56, UIC(0xF08A30, (u8)(255 * a)));
    C2D_DrawEllipseSolid(cx - 14, cy - 28, 0.5f, 28, 56, UIC(0xFFA848, (u8)(255 * a)));
    C2D_DrawEllipseSolid(cx - 6, cy - 28, 0.5f, 12, 56, UIC(0xFFC870, (u8)(255 * a)));
    C2D_DrawEllipseSolid(cx - 12, cy - 16, 0.5f, 24, 30, UIC(0xFFF0B0, (u8)(a * (90 + 90 * pulse))));
    ui_rect(cx - 10, cy - 32, 20, 6, UIC(0x3A2418, (u8)(255 * a)));
    ui_rect(cx - 10, cy + 26, 20, 6, UIC(0x3A2418, (u8)(255 * a)));
    ui_rect(cx - 2, cy + 32, 4, 8, UIC(0xE04040, (u8)(255 * a)));
}

void boot_draw_top(int eye, float slider)
{
    float t = s_bt;
    float es = eye ? 1.0f : -1.0f;
    if (t < B_LEGAL_IN) {
        ui_rect(0, 0, 400, 240, UIC(0x000000, 255));
        float a = fade_window(t, B_LOGO_IN, 0.45f, B_LOGO_OUT, 0.45f);
        if (a <= 0) return;
        float pulse = 0.5f + 0.5f * sinf(t * 3.2f);
        lantern(200 - es * slider * 2.0f, 70, a, pulse);
        TextStyle st = text_style(FONT_DISPLAY, 50, UIC(0xFFF0C8, 255));
        st.flags = TX_NOSCALE | TX_GLOW | TX_GRADIENT;
        st.color2 = UIC(0xFF9A3A, 255);
        st.glow = UIC(0xFF7A2A, (u8)(70 + 90 * pulse));
        st.alpha = a;
        st.spacing = 2;
        kinetic_text(200 + es * slider * 2.0f, 120, &st, S(STR_STUDIO_NAME), t - (B_LOGO_IN + 0.25f), 0.06f, 0.4f, KT_RISE, -10000);
        TextStyle g = text_style(FONT_UI, 16, UIC(0xD8C0A0, 255));
        g.flags = TX_NOSCALE;
        g.align = TA_CENTER;
        float ga = smooth_step(B_LOGO_IN + 1.3f, B_LOGO_IN + 1.9f, t);
        g.alpha = a * ga;
        g.spacing = 2.0f + 8.0f * (1.0f - ease_out_cubic((t - (B_LOGO_IN + 1.3f)) / 0.9f));
        text_draw(200, 178, &g, S(STR_STUDIO_SUB));
        return;
    }
    if (t < B_TITLE) {
        ui_grad(0, 0, 400, 240, UIC(0x05060C, 255), UIC(0x141830, 255));
        float a = fade_window(t, B_LEGAL_IN, 0.4f, B_LEGAL_OUT, 0.45f);
        static const StrId lines[4] = { STR_LEGAL_1, STR_LEGAL_2, STR_LEGAL_3, STR_LEGAL_4 };
        static const float ys[4] = { 66, 92, 140, 160 };
        for (int i = 0; i < 4; i++) {
            float li = smooth_step(B_LEGAL_IN + 0.18f * i, B_LEGAL_IN + 0.18f * i + 0.55f, t);
            TextStyle st = text_style(i < 2 ? FONT_UI : FONT_SMALL, i < 2 ? 17 : 13, UIC(i == 0 ? 0xFFFFFF : 0xB8BCD8, 255));
            st.flags = TX_NOSCALE | TX_WRAP;
            st.maxW = 370;
            st.align = TA_CENTER;
            st.alpha = a * li;
            text_draw(200, ys[i] + (1.0f - ease_out_cubic(li)) * 8.0f, &st, S(lines[i]));
        }
        ui_rect(130, 124, 140 * ease_out_cubic((t - B_LEGAL_IN - 0.3f) / 0.8f), 1, UIC(0xFFD060, (u8)(200 * a)));
        return;
    }
    float age = t - B_TITLE;
    dusk_backdrop(age, eye, slider, true);
    ui_grad(0, 0, 400, 60, UIC(0x000000, 90), UIC(0x000000, 0));
    draw_logo(age, age, 200, 26, es * slider * 3.0f, true);
    TextStyle tg = text_style(FONT_UI, 15, UIC(0xFFE0F0, 255));
    tg.flags = TX_NOSCALE | TX_SHADOW;
    tg.align = TA_CENTER;
    tg.alpha = smooth_step(2.0f, 2.6f, age);
    text_draw(200, 150, &tg, S(STR_GAME_TAGLINE));
}

void boot_draw_bottom(void)
{
    float t = s_bt;
    if (t < B_LEGAL_IN) { ui_rect(0, 0, 320, 240, UIC(0x000000, 255)); return; }
    if (t < B_TITLE) {
        ui_grad(0, 0, 320, 240, UIC(0x05060C, 255), UIC(0x141830, 255));
        float a = fade_window(t, B_LEGAL_IN + 0.5f, 0.5f, B_LEGAL_OUT, 0.45f);
        TextStyle h = text_style(FONT_DISPLAY, 28, UIC(0xFFD060, 255));
        h.flags = TX_NOSCALE;
        h.align = TA_CENTER;
        h.alpha = a;
        text_draw(160, 60, &h, S(STR_HEALTH_1));
        TextStyle b = text_style(FONT_UI, 16, UIC(0xD0D4F0, 255));
        b.flags = TX_NOSCALE | TX_WRAP;
        b.maxW = 280;
        b.align = TA_CENTER;
        b.alpha = a;
        text_draw(160, 104, &b, S(STR_HEALTH_2));
        TextStyle k = text_style(FONT_SMALL, 13, UIC(0x8088B0, 255));
        k.flags = TX_NOSCALE;
        k.align = TA_CENTER;
        k.alpha = a * smooth_step(1.5f, 2.0f, t);
        text_draw(160, 214, &k, S(STR_SKIP_HINT));
        return;
    }
    float age = t - B_TITLE;
    ui_grad(0, 0, 320, 240, UIC(0x0E0A1E, 255), UIC(0x2A1450, 255));
    float a = smooth_step(1.8f, 2.4f, age);
    float breathe = 0.5f + 0.5f * sinf(age * 2.6f);
    TextStyle P = text_style(FONT_DISPLAY, 50, UIC(0xFFFFFF, 255));
    P.flags = TX_NOSCALE | TX_GLOW | TX_SHADOW;
    P.glow = UIC(0xFFD060, (u8)(60 + 160 * breathe));
    P.align = TA_CENTER;
    P.alpha = a * (0.72f + 0.28f * breathe);
    text_draw(160, 80 + (1.0f - ease_out_back((age - 1.8f) / 0.6f)) * 20.0f, &P, S(STR_PRESS_START));
    TextStyle h = text_style(FONT_UI, 15, UIC(0xC8CCE8, 255));
    h.flags = TX_NOSCALE | TX_RICH;
    h.align = TA_CENTER;
    h.alpha = a * 0.85f;
    char hint[96];
    snprintf(hint, sizeof hint, "[TOUCH] %s", S(STR_TOUCH_BEGIN));
    text_draw(160, 144, &h, hint);
    TextStyle v = text_style(FONT_SMALL, 12, UIC(0x7078A0, 255));
    v.flags = TX_NOSCALE;
    v.alpha = a;
    text_draw(8, 222, &v, S(STR_VERSION));
    v.align = TA_RIGHT;
    text_draw(312, 222, &v, S(STR_STUDIO_NAME));
}

// ------------------------------------------------------------------ loading screen
static const struct { u8 first, count; } kStageLines[6] = { { 0, 5 }, { 5, 6 }, { 11, 7 }, { 18, 5 }, { 23, 3 }, { 26, 18 } };
static const int kShowcase[5] = { VT_SPORTS, VT_TAXI, VT_POLICE, VT_VAN, VT_MOTO };

static float s_lt, s_target, s_disp, s_lineT, s_tipT, s_stageT, s_modelT;
static int   s_stage = -1, s_stageCount = 6, s_line, s_prevLine = -1, s_tip, s_prevTip, s_model;
static bool  s_done, s_3d;

void loading_reset(void)
{
    s_lt = s_target = s_disp = s_lineT = s_tipT = s_stageT = s_modelT = 0;
    s_stage = -1; s_line = 0; s_prevLine = -1; s_tip = 0; s_prevTip = -1; s_model = 0;
    s_done = false; s_3d = false;
}

void loading_set_3d_ready(bool r) { s_3d = r; }
bool loading_3d_ready(void) { return s_3d; }

void loading_set(float progress, int stage, int stageCount, bool done)
{
    s_target = progress;
    s_done = done;
    s_stageCount = stageCount;
    if (stage != s_stage) {
        s_stage = stage;
        s_stageT = 0;
        int si = clampi(stage, 0, 5);
        s_prevLine = s_line;
        s_line = STR_LINE_00 + kStageLines[si].first;
        s_lineT = 0;
    }
}

void loading_update(float dt)
{
    s_lt += dt;
    s_stageT += dt;
    s_lineT += dt;
    s_tipT += dt;
    s_modelT += dt;
    s_disp += (s_target - s_disp) * smooth_k(5.0f, dt);
    if (s_target - s_disp < 0.002f) s_disp = s_target;
    if (s_lineT > 1.9f && !s_done) {
        int si = clampi(s_stage, 0, 5);
        int first = STR_LINE_00 + kStageLines[si].first, cnt = kStageLines[si].count;
        s_prevLine = s_line;
        s_line = first + ((s_line - first + 1) % cnt);
        s_lineT = 0;
    }
    if (s_tipT > 4.5f) { s_prevTip = s_tip; s_tip = (s_tip + 1) % STR_TIP_COUNT; s_tipT = 0; }
    if (s_modelT > 5.0f) { s_model = (s_model + 1) % 5; s_modelT = 0; }
}

bool loading_showcase_camera(Cam* cam, Env* env)
{
    if (!s_3d) return false;
    float sway = sinf(s_lt * 0.25f) * 1.2f;
    V3 pos = v3(sway, 1.9f, -7.2f);
    V3 look = v3(0, 0.75f, 0);
    cam->pos = pos;
    cam->fwd = v3_norm(v3_sub(look, pos));
    cam->right = v3_norm(v3_cross(cam->fwd, v3(0, 1, 0)));
    cam->up = v3_cross(cam->right, cam->fwd);
    cam->fovY = DEG2RAD(38.0f);
    cam->nearZ = 0.3f;
    cam->farZ = 100.0f;
    env->sky = 0x2A1A3A;
    env->tint[0] = 1.0f; env->tint[1] = 0.96f; env->tint[2] = 0.92f;
    env->fogStart = 60.0f;
    env->fogEnd = 95.0f;
    return true;
}

void loading_draw_showcase(void)
{
    Vehicle v;
    memset(&v, 0, sizeof v);
    v.active = true;
    v.type = (u8)kShowcase[s_model];
    const VehDef* d = veh_def(v.type);
    v.paint = s_model == 0 ? 0xF0C020 : d->paint;
    v.health = d->health;
    v.siren = v.type == VT_POLICE;
    v.sirenT = s_lt;
    v.t = s_lt;
    float drop = 1.0f - ease_out_bounce(s_modelT / 0.7f);
    v.pos = v3(0, drop * 2.0f, 0);
    v.yaw = s_lt * 0.55f + 2.4f;
    v.groundY = 0;
    dyn_flat_disc(v3(0, -0.02f, 0), 4.1f, 0xFFC040, A_GLOW);
    dyn_flat_disc(v3(0, 0.0f, 0), 3.8f, 0x241C30, A_SOLID);
    dyn_flat_disc(v3(0, 0.01f, 0), 2.6f, 0x302640, A_SOLID);
    draw_vehicle(&v, false);
}

void loading_draw_background(int eye, float slider)
{
    (void)eye; (void)slider;
    ui_grad(0, 0, 400, 150, UIC(0x140C34, 255), UIC(0x5A2860, 255));
    ui_grad(0, 150, 400, 90, UIC(0x5A2860, 255), UIC(0x2A1A3A, 255));
    stars(s_lt, 0);
    // soft spotlight cone from above
    ui_tri(200, -10, 110, 200, 290, 200, UIC(0xFFE8C0, 26));
    ui_tri(200, -10, 140, 200, 260, 200, UIC(0xFFE8C0, 22));
}

void loading_draw_top(int eye, float slider)
{
    float es = eye ? 1.0f : -1.0f;
    if (!s_3d) {
        dusk_backdrop(s_lt, eye, slider, true);
    }
    TextStyle T = text_style(FONT_DISPLAY, 36, UIC(0xFFFFFF, 255));
    T.flags = TX_NOSCALE | TX_GLOW | TX_GRADIENT | TX_SHADOW;
    T.color2 = UIC(0xFFC040, 255);
    T.glow = UIC(0xFF50A0, 140);
    T.align = TA_CENTER;
    text_draw(200 + es * slider * 3.0f, 6, &T, "OPEN CITY 3DS");
    if (s_3d) {
        const VehDef* d = veh_def(kShowcase[s_model]);
        float a = smooth_step(0.2f, 0.7f, s_modelT) * (1.0f - smooth_step(4.5f, 5.0f, s_modelT));
        TextStyle b = text_style(FONT_SMALL, 13, UIC(0xC8B8E0, 255));
        b.flags = TX_NOSCALE;
        b.alpha = a;
        text_draw(14 + (1.0f - ease_out_cubic(s_modelT / 0.6f)) * -30.0f, 186, &b, d->brand);
        TextStyle m = text_style(FONT_DISPLAY, 34, UIC(0xFFFFFF, 255));
        m.flags = TX_NOSCALE | TX_SHADOW;
        m.alpha = a;
        text_draw(12 + (1.0f - ease_out_cubic((s_modelT - 0.1f) / 0.6f)) * -40.0f + es * slider * 2.0f, 198, &m, d->model);
    }
}

void loading_draw_bottom(void)
{
    ui_grad(0, 0, 320, 240, UIC(0x101428, 255), UIC(0x241240, 255));
    TextStyle T = text_style(FONT_DISPLAY, 30, UIC(0xFFD060, 255));
    T.flags = TX_NOSCALE | TX_GLOW;
    T.glow = UIC(0xFF9A3A, 110);
    T.align = TA_CENTER;
    T.spacing = 1.5f;
    text_draw(160, 10, &T, S(STR_LOAD_TITLE));

    // progress bar with an animated shine
    float bx = 20, by = 64, bw = 280, bh = 14;
    ui_panel(bx - 3, by - 3, bw + 6, bh + 6, UIC(0x0A0C18, 255), UIC(0x404A78, 255));
    float fw = bw * clampf(s_disp, 0, 1);
    hgrad(bx, by, fw, bh, UIC(0xFF60A0, 255), UIC(0xFFD060, 255));
    ui_rect(bx, by, fw, 3, UIC(0xFFFFFF, 70));
    if (fw > 8) {
        float sx = bx + fmodf(s_lt * 160.0f, fw + 60.0f) - 30.0f;
        for (int k = 0; k < 3; k++) {
            float w = 10.0f - k * 3.0f;
            float x0 = clampf(sx - w, bx, bx + fw), x1 = clampf(sx + w, bx, bx + fw);
            if (x1 > x0) ui_rect(x0, by, x1 - x0, bh, UIC(0xFFFFFF, (u8)(35 + k * 25)));
        }
    }
    // little car bouncing along the bar
    float cx = bx + fw - 10, cy = by - 9 - fabsf(sinf(s_lt * 9.0f)) * 4.0f;
    ui_rect(cx - 9, cy, 20, 6, UIC(0xF0C020, 255));
    ui_rect(cx - 4, cy - 4, 10, 5, UIC(0xF0C020, 255));
    ui_rect(cx - 2, cy - 3, 3, 3, UIC(0x2E3A4E, 255));
    ui_rect(cx + 2, cy - 3, 3, 3, UIC(0x2E3A4E, 255));
    ui_circle(cx - 5, cy + 6, 2.5f, UIC(0x101010, 255));
    ui_circle(cx + 7, cy + 6, 2.5f, UIC(0x101010, 255));

    int pct = (int)(clampf(s_disp, 0, 1) * 100.0f + 0.5f);
    TextStyle P = text_style(FONT_HUD, 34, UIC(0xFFFFFF, 255));
    P.flags = TX_NOSCALE | TX_SHADOW;
    P.align = TA_CENTER;
    text_drawf(160, 84, &P, "%d%%", pct);
    TextStyle sl = text_style(FONT_SMALL, 13, UIC(0x9AA0C8, 255));
    sl.flags = TX_NOSCALE;
    sl.align = TA_CENTER;
    int si = clampi(s_stage, 0, 5);
    text_drawf(160, 120, &sl, "Stage %d/%d  \xC2\xB7  %s", si + 1, s_stageCount, S((StrId)(STR_STAGE_0 + si)));

    // funny status line: previous fades out, new one types in
    TextStyle L = text_style(FONT_UI, 17, UIC(0xFFFFFF, 255));
    L.flags = TX_NOSCALE | TX_SHADOW;
    L.align = TA_CENTER;
    if (s_done) text_draw(160, 140, &L, S(STR_LOAD_DONE));
    else {
        if (s_prevLine >= 0 && s_lineT < 0.3f) {
            TextStyle o = L;
            o.alpha = 1.0f - s_lineT / 0.3f;
            text_draw(160, 140 - s_lineT * 20.0f, &o, S((StrId)s_prevLine));
        }
        L.reveal = s_lineT * 45.0f;
        text_draw(160, 140, &L, S((StrId)s_line));
    }
    if (s_stageT > 12.0f && !s_done) {
        TextStyle w = text_style(FONT_SMALL, 13, UIC(0xFF8080, 255));
        w.flags = TX_NOSCALE;
        w.align = TA_CENTER;
        text_draw(160, 162, &w, S(STR_LOAD_SLOW));
    }
    // tips crossfade every 4.5 s
    ui_panel(8, 178, 304, 54, UIC(0x101428, 210), UIC(0x404A78, 255));
    TextStyle tip = text_style(FONT_UI, 15, UIC(0xD0D8FF, 255));
    tip.flags = TX_NOSCALE | TX_WRAP | TX_RICH | TX_VCENTER;
    tip.maxW = 288;
    tip.align = TA_CENTER;
    float k = smooth_step(0.0f, 0.5f, s_tipT);
    if (s_prevTip >= 0 && k < 1.0f) {
        TextStyle o = tip;
        o.alpha = 1.0f - k;
        text_draw(160, 205, &o, S((StrId)(STR_TIP_00 + s_prevTip)));
    }
    tip.alpha = k;
    text_draw(160, 205, &tip, S((StrId)(STR_TIP_00 + s_tip)));
}

// ------------------------------------------------------------------ title logo over the flyover
void title_logo_draw(float age, float t, int eye, float slider)
{
    float es = eye ? 1.0f : -1.0f;
    ui_grad(0, 0, 400, 130, UIC(0x000000, 150), UIC(0x000000, 0));
    draw_logo(age, t, 200, 14, es * slider * 3.0f, true);
}
