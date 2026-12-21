// hud.c - see hud.h. Every piece of HUD text animates in and out with eased
// motion (toasts slide, objectives type in, banners pop letter by letter,
// subtitles type and fade, cash rolls). Uses the text engine (ui/text.h).
#include "ui/hud.h"
#include "ui/ui2d.h"
#include "ui/text.h"
#include "ui/intro.h"
#include "ui/ease.h"
#include "ui/strings.h"
#include "ui/minimap.h"
#include "game.h"
#include "gameplay/mission.h"
#include "gameplay/side.h"
#include "gameplay/wanted.h"
#include "gameplay/vehicle.h"
#include "gameplay/gps.h"
#include "world/places.h"
#include "ui/mapview.h"
#include "ui/menus.h"
#include "world/city.h"
#include "world/sky.h"
#include "render/gfx3d.h"
#include "engine/config.h"
#include "audio/audio.h"
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

#define MAX_TOASTS 4
#define MAX_SUBS   6
#define TOAST_LIFE 3.4f

typedef struct { char text[96]; u32 color; float age; bool live; } Toast;
typedef struct { char who[40]; char text[180]; float t, dur; } Sub;

static Toast s_toast[MAX_TOASTS];
static Sub   s_sub[MAX_SUBS];
static int   s_subN;
static float s_subAge;
static char  s_bigTitle[40], s_bigSub[96];
static float s_bigT, s_bigDur;
static u32   s_bigColor;
static float s_radioT;
static int   s_lastDistrict = -1;
static float s_districtT;
static char  s_obj[112];
static float s_objAge;
static float s_cashShown;
static float s_cashFlash;
static int   s_cashDir;
static bool  s_cashInit;
// mission intro card
static char  s_cardNum[24], s_cardName[48], s_cardGiver[64];
static float s_cardT = -1;
// eased status displays
static float s_hpShown = -1, s_hpChip = -1, s_chipWait;
static float s_stamA = 1.0f;
static int   s_starsPrev, s_popStar = -1;
static float s_popT;
static int   s_weaponPrev = -1;
static float s_weaponT = 10.0f;

void hud_reset(void)
{
    memset(s_toast, 0, sizeof s_toast);
    s_subN = 0;
    s_bigT = 0;
    s_radioT = 0;
    s_lastDistrict = -1;
    s_obj[0] = 0;
    s_cardT = -1;
    s_cashInit = false;
    s_hpShown = s_hpChip = -1;
    s_stamA = 1.0f;
    s_starsPrev = wanted_stars();
    s_popStar = -1;
    s_weaponPrev = -1;
    s_weaponT = 10.0f;
}

void hud_msg(u32 rgb, const char* fmt, ...)
{
    for (int i = MAX_TOASTS - 1; i > 0; i--) s_toast[i] = s_toast[i - 1];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(s_toast[0].text, sizeof s_toast[0].text, fmt, ap);
    va_end(ap);
    s_toast[0].color = rgb;
    s_toast[0].age = 0;
    s_toast[0].live = true;
}

void hud_big(const char* title, const char* sub, float secs, u32 rgb)
{
    snprintf(s_bigTitle, sizeof s_bigTitle, "%s", title ? title : "");
    snprintf(s_bigSub, sizeof s_bigSub, "%s", sub ? sub : "");
    s_bigT = s_bigDur = secs;
    s_bigColor = rgb;
}

void hud_mission_card(int number, const char* name, const char* giver, bool final)
{
    if (final) snprintf(s_cardNum, sizeof s_cardNum, "%s", S(STR_MISSION_FINAL));
    else snprintf(s_cardNum, sizeof s_cardNum, S(STR_MISSION_FMT), number);
    snprintf(s_cardName, sizeof s_cardName, "%s", name ? name : "");
    snprintf(s_cardGiver, sizeof s_cardGiver, S(STR_GIVER_FMT), giver ? giver : "");
    s_cardT = 0;
    s_bigT = 0;
    audio_sfx(SFX_STINGER, 1.0f, 0);
}

void hud_subtitle(const char* who, const char* text, float secs)
{
    if (s_subN >= MAX_SUBS) return;
    Sub* s = &s_sub[s_subN++];
    snprintf(s->who, sizeof s->who, "%s", who ? who : "");
    snprintf(s->text, sizeof s->text, "%s", text ? text : "");
    float auto_t = 2.0f + 0.055f * (float)strlen(s->text);
    s->dur = s->t = secs > 0 ? secs : (auto_t > 7.0f ? 7.0f : auto_t);
    if (s_subN == 1) s_subAge = 0;
}

bool hud_subtitle_busy(void) { return s_subN > 0; }
void hud_radio_popup(void) { s_radioT = 2.6f; }

void hud_update(float dt)
{
    for (int i = 0; i < MAX_TOASTS; i++) if (s_toast[i].live) { s_toast[i].age += dt; if (s_toast[i].age > TOAST_LIFE) s_toast[i].live = false; }
    if (s_subN > 0) {
        s_subAge += dt;
        s_sub[0].t -= dt;
        if (s_sub[0].t <= 0) {
            for (int i = 1; i < s_subN; i++) s_sub[i - 1] = s_sub[i];
            s_subN--;
            s_subAge = 0;
        }
    }
    if (s_bigT > 0) s_bigT -= dt;
    if (s_radioT > 0) s_radioT -= dt;
    if (s_cardT >= 0) { s_cardT += dt; if (s_cardT > 4.2f) s_cardT = -1; }
    int d = city_district_at(g.pl.pos.x, g.pl.pos.z);
    if (d != s_lastDistrict) { s_lastDistrict = d; s_districtT = 0; }
    s_districtT += dt;
    // objective text typing in when it changes
    const char* obj = mission_active() ? mission_objective() : side_objective();
    if (!obj) obj = "";
    if (strcmp(obj, s_obj) != 0) { snprintf(s_obj, sizeof s_obj, "%s", obj); s_objAge = 0; }
    s_objAge += dt;
    // rolling cash counter
    float cash = (float)g.pl.cash;
    if (!s_cashInit) { s_cashShown = cash; s_cashInit = true; }
    if (fabsf(cash - s_cashShown) >= 0.5f) {
        s_cashDir = cash > s_cashShown ? 1 : -1;
        if (s_cashFlash <= 0) s_cashFlash = 0.6f;
        float step = maxf(fabsf(cash - s_cashShown) * smooth_k(6.0f, dt), 30.0f * dt);
        s_cashShown = approachf(s_cashShown, cash, step);
    }
    if (s_cashFlash > 0) s_cashFlash -= dt;

    // health glides; a light "damage chip" shows what was just lost, then drains
    Player* p = &g.pl;
    if (s_hpShown < 0) s_hpShown = s_hpChip = p->hp;
    s_hpShown = lerpf(s_hpShown, p->hp, smooth_k(12.0f, dt));
    if (p->hp < s_hpChip - 0.05f) {
        if (s_chipWait <= 0 && p->hp < s_hpShown + 0.5f) s_chipWait = 0.45f;
        s_chipWait -= dt;
        if (s_chipWait <= 0) s_hpChip = approachf(s_hpChip, p->hp, maxf((s_hpChip - p->hp) * 2.5f, 12.0f) * dt);
    } else { s_hpChip = p->hp; s_chipWait = 0; }
    // stamina bar only shows while it is in use
    bool stamBusy = p->stamina < p->maxStamina - 0.5f || p->sprinting;
    s_stamA = lerpf(s_stamA, stamBusy ? 1.0f : 0.0f, smooth_k(stamBusy ? 10.0f : 2.0f, dt));
    // a new wanted star pops in
    int stars = wanted_stars();
    if (stars > s_starsPrev) { s_popStar = stars - 1; s_popT = 0; }
    s_starsPrev = stars;
    s_popT += dt;
    // weapon name slides in when it changes
    if (p->weapon != s_weaponPrev) { if (s_weaponPrev >= 0) s_weaponT = 0; s_weaponPrev = p->weapon; }
    s_weaponT += dt;
}

// turn-by-turn: arrow, distance to the next turn, time to the destination
static void draw_gps(void)
{
    if (!gps_active()) return;
    float dist = 0;
    int turn = gps_turn(&dist);
    u32 col = gps_color();
    float x = 300, y = 54;
    ui_panel(x, y, 96, 36, UIC(0x101428, 175), UIC(col, 220));
    float cx = x + 16, cy = y + 18;
    u32 w = UIC(0xFFFFFF, 255);
    switch (turn) {
        case TURN_LEFT:
        case TURN_RIGHT: {
            float sgn = turn == TURN_RIGHT ? 1.0f : -1.0f;
            ui_rect(cx - 2.0f - sgn * 3.0f, cy - 2, 4, 11, w);                         // shaft coming up
            ui_rect(sgn > 0 ? cx - 5.0f : cx - 3.0f, cy - 4, 8, 4, w);                // bend
            ui_tri(cx + sgn * 10.0f, cy - 2, cx + sgn * 4.0f, cy - 8, cx + sgn * 4.0f, cy + 4, w);   // head
        } break;
        case TURN_ARRIVE: mapview_icon(cx, cy, 6.0f, SH_FLAG, col, 0); break;
        default:
            ui_rect(cx - 2, cy - 3, 4, 12, w);
            ui_tri(cx, cy - 10, cx - 6, cy - 2, cx + 6, cy - 2, w);
            break;
    }
    TextStyle ds = text_style(FONT_HUD, 18, UIC(0xFFFFFF, 255));
    ds.flags = TX_SHADOW;
    if (dist < 1000.0f) text_drawf(x + 32, y + 1, &ds, "%d m", (int)(dist / 10.0f + 0.5f) * 10);
    else text_drawf(x + 32, y + 1, &ds, "%.1f km", dist / 1000.0f);
    int eta = (int)gps_eta();
    TextStyle es = text_style(FONT_SMALL, 11, UIC(0xC8D0F0, 255));
    text_drawf(x + 32, y + 21, &es, "ETA %d:%02d", eta / 60, eta % 60);
}

// "A: Threadline Outfitters" when standing at a place you can use
static void draw_place_prompt(void)
{
    int i = places_prompt();
    if (i < 0 || menus_current() != MENU_NONE) return;
    const Place* p = place_get(i);
    if (!p) return;
    char buf[64];
    snprintf(buf, sizeof buf, "[A] %s", p->name);
    TextStyle ps = text_style(FONT_UI, 15, UIC(0xFFFFFF, 255));
    ps.flags = TX_RICH | TX_SHADOW;
    ps.align = TA_CENTER;
    float tw, th;
    text_measure(&ps, buf, &tw, &th);
    ui_rect(200 - tw * 0.5f - 8, 150, tw + 16, th + 6, UIC(0x101428, 180));
    ui_rect(200 - tw * 0.5f - 8, 150, 3, th + 6, UIC(place_color(i), 255));
    text_draw(200, 153, &ps, buf);
}

// red glow at the screen edges that pulses faster as health runs out
static void draw_low_health(void)
{
    Player* p = &g.pl;
    if (p->state != PL_FOOT || p->maxHp <= 0) return;
    float f = p->hp / p->maxHp;
    if (f >= 0.3f) return;
    float k = (0.3f - f) / 0.3f;
    float beat = 0.55f + 0.45f * sinf(g.time * (4.0f + 5.0f * k));
    u8 a = (u8)(clampf(70.0f + 90.0f * k, 0, 200) * beat);
    u32 edge = UIC(0xC01020, a), clear = UIC(0xC01020, 0);
    C2D_DrawRectangle(0, 0, 0.5f, 400, 34, edge, edge, clear, clear);
    C2D_DrawRectangle(0, 206, 0.5f, 400, 34, clear, clear, edge, edge);
    C2D_DrawRectangle(0, 0, 0.5f, 44, 240, edge, clear, edge, clear);
    C2D_DrawRectangle(356, 0, 0.5f, 44, 240, clear, edge, clear, edge);
}

static u32 speaker_color(const char* who)
{
    if (!who) return UIC(0xFFFFFF, 255);
    if (strstr(who, "Pearl")) return UIC(0xFF8A8A, 255);
    if (strstr(who, "Lenny")) return UIC(0xC090FF, 255);
    if (strstr(who, "Corvina")) return UIC(0x50E0E0, 255);
    if (strstr(who, "Dot")) return UIC(0xFFB050, 255);
    if (strstr(who, "Rust")) return UIC(0xFF9050, 255);
    if (strcmp(who, "Sam") == 0) return UIC(0x80D0FF, 255);
    return UIC(0xF0E080, 255);
}

static void draw_rain(void)
{
    if (g.rain < 0.05f) return;
    int n = (int)(46 * g.rain);
    float t = g.time;
    for (int i = 0; i < n; i++) {
        float x = fmodf((float)(hash3(i, 3, 7) % 4000) * 0.1f + t * 40.0f, 420.0f) - 10.0f;
        float y = fmodf((float)(hash3(i, 5, 11) % 2600) * 0.1f + t * 520.0f, 280.0f) - 20.0f;
        ui_line(x, y, x - 4.0f, y + 15.0f, 1.0f, UIC(0xB8C8E8, 110));
    }
}

static void draw_reticles(void)
{
    Player* p = &g.pl;
    float sx, sy, dep;
    if (p->lock >= 0 && g.ped[p->lock].active) {
        Ped* e = &g.ped[p->lock];
        if (gfx3d_project(v3(e->pos.x, e->pos.y + 1.1f * e->scale, e->pos.z), &sx, &sy, &dep)) {
            float r = clampf(260.0f / maxf(dep, 1.0f), 8, 26) * (1.0f + 0.08f * sinf(g.time * 8));
            u32 c = UIC(0xFF4040, 255);
            ui_rect(sx - r, sy - r, 6, 2, c); ui_rect(sx - r, sy - r, 2, 6, c);
            ui_rect(sx + r - 6, sy - r, 6, 2, c); ui_rect(sx + r - 2, sy - r, 2, 6, c);
            ui_rect(sx - r, sy + r - 2, 6, 2, c); ui_rect(sx - r, sy + r - 6, 2, 6, c);
            ui_rect(sx + r - 6, sy + r - 2, 6, 2, c); ui_rect(sx + r - 2, sy + r - 6, 2, 6, c);
        }
    }
    if (p->aiming) {
        ui_rect(198, 112, 4, 16, UIC(0xFFFFFF, 220));
        ui_rect(192, 118, 16, 4, UIC(0xFFFFFF, 220));
    }
    for (int i = 0; i < MAX_PEDS; i++) {
        Ped* e = &g.ped[i];
        if (!e->active || e->state == PS_KO) continue;
        if (dist2d(e->pos, g.pl.pos) > 32.0f) continue;
        bool guard = e->kind == PK_GUARD && (e->alert > 0.05f || e->hostile);
        if (!guard && !(e->mission && e->name)) continue;
        if (!gfx3d_project(v3(e->pos.x, e->pos.y + 2.25f * e->scale, e->pos.z), &sx, &sy, &dep)) continue;
        if (guard) {
            TextStyle st = text_style(FONT_DISPLAY, 30, e->hostile ? UIC(0xFF3030, 255) : UIC(0xFFD040, 255));
            st.flags = TX_NOSCALE | TX_OUTLINE | (e->hostile ? TX_SHAKE : TX_WAVE);
            st.align = TA_CENTER;
            st.t = g.time;
            text_draw(sx, sy - 30, &st, e->hostile ? "!" : "?");
            if (!e->hostile) ui_bar(sx - 12, sy - 2, 24, 3, e->alert, UIC(0xFF6030, 255), UIC(0x202020, 200));
        } else {
            TextStyle st = text_style(FONT_SMALL, 13, UIC(0xFFE0A0, 255));
            st.flags = TX_SHADOW;
            st.align = TA_CENTER;
            text_draw(sx, sy - 12, &st, e->name);
            if (e->maxHp > 100) ui_bar(sx - 20, sy + 4, 40, 3, e->hp / e->maxHp, UIC(0xFF5050, 255), UIC(0x202020, 200));
        }
    }
}

static void draw_card(void)
{
    if (s_cardT < 0) return;
    float t = s_cardT;
    float out = 1.0f - smooth_step(3.6f, 4.2f, t);
    float band = ease_out_cubic(t / 0.35f) * out;
    ui_rect(0, 70, 400, 92 * band, UIC(0x000000, (u8)(150 * out)));
    ui_rect(0, 70, 400 * ease_out_cubic(t / 0.5f), 2, UIC(0xFFD060, (u8)(255 * out)));
    ui_rect(400 - 400 * ease_out_cubic((t - 0.1f) / 0.5f), 160, 400, 2, UIC(0xFFD060, (u8)(255 * out)));
    TextStyle n = text_style(FONT_HUD, 22, UIC(0xFFD060, 255));
    n.flags = TX_NOSCALE | TX_SHADOW;
    n.align = TA_CENTER;
    n.alpha = smooth_step(0.1f, 0.4f, t) * out;
    n.spacing = 3.0f + 6.0f * (1.0f - ease_out_cubic((t - 0.1f) / 0.6f));
    text_draw(200, 76, &n, s_cardNum);
    TextStyle m = text_style(FONT_DISPLAY, 52, UIC(0xFFFFFF, 255));
    m.flags = TX_NOSCALE | TX_GRADIENT | TX_GLOW | TX_OUTLINE;
    m.color2 = UIC(0xFFC860, 255);
    m.glow = UIC(0xFF6A40, 140);
    m.outline = UIC(0x201028, 230);
    m.alpha = out;
    float sx = -10000.0f;
    if (t > 1.2f && t < 1.9f) sx = 40.0f + (t - 1.2f) / 0.7f * 320.0f;
    kinetic_text(200, 98, &m, s_cardName, t - 0.25f, 0.045f, 0.4f, KT_SLIDE, sx);
    TextStyle gv = text_style(FONT_UI, 15, UIC(0xD8DCF8, 255));
    gv.flags = TX_NOSCALE | TX_SHADOW;
    gv.align = TA_CENTER;
    gv.alpha = smooth_step(0.9f, 1.3f, t) * out;
    text_draw(200, 140, &gv, s_cardGiver);
}

void hud_draw_top(void)
{
    Player* p = &g.pl;
    draw_rain();
    draw_low_health();
    draw_reticles();

    // ---- health / stamina / weapon (top-left)
    ui_panel(4, 4, 132, 42, UIC(0x101428, 150), UIC(0x404A78, 200));
    float hpF = clampf((s_hpShown < 0 ? p->hp : s_hpShown) / p->maxHp, 0, 1);
    float chipF = clampf((s_hpChip < 0 ? p->hp : s_hpChip) / p->maxHp, 0, 1);
    ui_bar(10, 10, 120, 8, hpF, p->hp < 30 ? UIC(0xFF4040, 255) : UIC(0x50E070, 255), UIC(0x402020, 220));
    if (chipF > hpF + 0.002f) ui_rect(10 + 120 * hpF, 10, 120 * (chipF - hpF), 8, UIC(0xFFE0C0, 230));
    if (s_stamA > 0.02f)
        ui_bar(10, 22, 120, 4, p->stamina / p->maxStamina, UIC(0x50C8FF, (u8)(255 * s_stamA)), UIC(0x203040, (u8)(220 * s_stamA)));
    const WeaponDef* w = weapon_def(p->weapon);
    float wk = ease_out_back(s_weaponT / 0.35f);
    ui_rect(10, 31, 10, 10, UIC(w->color, 255));
    TextStyle ws = text_style(FONT_SMALL, 13, UIC(0xF0F0FF, 255));
    ws.flags = TX_SHADOW;
    ws.alpha = clampf(s_weaponT / 0.15f, 0, 1);
    float wx = 24 - (1.0f - wk) * 10.0f;
    if (w->ranged) text_drawf(wx, 29, &ws, "%s  %d", w->name, p->ammo[p->weapon]);
    else text_draw(wx, 29, &ws, w->name);

    // ---- cash (rolling counter with a pop), stars, clock (top-right)
    float pop = s_cashFlash > 0 ? ease_out_back(1.0f - s_cashFlash / 0.6f) : 1.0f;
    TextStyle cs = text_style(FONT_HUD, 26 * (s_cashFlash > 0 ? (1.0f + 0.25f * (1.0f - pop)) : 1.0f),
                              s_cashFlash > 0 ? (s_cashDir > 0 ? UIC(0x80FF90, 255) : UIC(0xFF8080, 255)) : UIC(0x70FF90, 255));
    cs.flags = TX_SHADOW;
    cs.align = TA_RIGHT;
    text_number(394, 0, &cs, "$", (long)(s_cashShown + 0.5f), true);
    int stars = wanted_stars();
    bool blink = stars > 0 && wanted_seen() && fmodf(g.time, 0.5f) < 0.25f;
    for (int i = 0; i < 5; i++) {
        float cx = 388 - (4 - i) * 15.0f;
        bool on = i < stars;
        float sc = 1.0f;
        if (i == s_popStar && s_popT < 0.6f) sc = 1.0f + 0.9f * (1.0f - ease_out_back(s_popT / 0.6f));
        ui_star(cx, 31, 7.0f * sc, UIC(0x000000, 160));
        ui_star(cx, 30, 6.5f * sc, on ? (blink ? UIC(0xFFFFFF, 255) : UIC(0xFFD030, 255)) : UIC(0x505060, 160));
    }
    TextStyle clock = text_style(FONT_SMALL, 13, UIC(0xD0D8FF, 255));
    clock.flags = TX_SHADOW;
    clock.align = TA_RIGHT;
    text_drawf(394, 38, &clock, "%s  %s", game_time_string(), sky_weather_name(g.weather));

    // ---- objective (types in), timers (top-center)
    if (s_obj[0]) {
        TextStyle os = text_style(FONT_UI, 15, UIC(0xFFE070, 255));
        os.flags = TX_SHADOW | TX_ELLIPSIS;
        os.maxW = 250;
        os.align = TA_CENTER;
        os.reveal = s_objAge * 50.0f;
        float tw, th;
        text_measure(&os, s_obj, &tw, &th);
        float a = ease_out_cubic(s_objAge / 0.3f);
        ui_rect(200 - tw * 0.5f * a - 8, 52, (tw + 16) * a, th + 4, UIC(0x101428, 170));
        text_draw(200, 53, &os, s_obj);
    }
    float timer = mission_active() ? mission_timer() : side_timer();
    if (timer >= 0) {
        int s = (int)ceilf(timer);
        TextStyle ts = text_style(FONT_HUD, 30, s <= 10 ? UIC(0xFF5050, 255) : UIC(0xFFFFFF, 255));
        ts.flags = TX_SHADOW | (s <= 5 ? TX_SHAKE : 0);
        ts.t = g.time;
        ts.align = TA_CENTER;
        text_drawf(200, 72, &ts, "%d:%02d", s / 60, s % 60);
    }
    float surv = mission_progress_timer();
    if (surv >= 0) {
        ui_text_shadow(200, 74, 0.5f, UIC(0xFFFFFF, 255), AL_CENTER, "Drilling... %d", (int)ceilf(surv));
        ui_bar(140, 94, 120, 6, 1.0f - surv / 30.0f, UIC(0xFFD040, 255), UIC(0x303030, 200));
    }

    // ---- district name: tracks in, then fades
    if (s_lastDistrict > 0 && s_districtT < 3.2f) {
        TextStyle ds = text_style(FONT_DISPLAY, 30, UIC(0xFFFFFF, 255));
        ds.flags = TX_NOSCALE | TX_SHADOW;
        ds.align = TA_CENTER;
        ds.alpha = fade_window(s_districtT, 0.0f, 0.4f, 3.2f, 0.6f);
        ds.spacing = 1.0f + 8.0f * (1.0f - ease_out_cubic(s_districtT / 1.2f));
        text_draw(200, 22, &ds, city_district_name(s_lastDistrict));
    }

    // ---- vehicle info (bottom-left)
    if (p->state == PL_DRIVE && p->veh >= 0) {
        Vehicle* v = &g.veh[p->veh];
        const VehDef* d = veh_def(v->type);
        ui_panel(4, 176, 116, 44, UIC(0x101428, 150), UIC(0x404A78, 200));
        TextStyle sp = text_style(FONT_HUD, 32, UIC(0xFFFFFF, 255));
        sp.flags = TX_SHADOW;
        text_number(10, 176, &sp, NULL, (long)(fabsf(v->speed) * 3.6f), false);
        TextStyle un = text_style(FONT_SMALL, 12, UIC(0xA0A8D0, 255));
        text_draw(70, 190, &un, "km/h");
        TextStyle vn = text_style(FONT_SMALL, 12, UIC(0xC8CCE8, 255));
        vn.flags = TX_ELLIPSIS;
        vn.maxW = 72;
        text_drawf(10, 205, &vn, "%s %s", d->brand, d->model);
        ui_bar(84, 210, 30, 4, v->health / d->health, UIC(0x50E070, 255), UIC(0x402020, 220));
    }

    // ---- arrest progress
    float ar = wanted_arrest_progress();
    if (ar > 0.02f) {
        TextStyle as = text_style(FONT_DISPLAY, 26, UIC(0xFF6060, 255));
        as.flags = TX_NOSCALE | TX_SHADOW | TX_SHAKE;
        as.t = g.time;
        as.align = TA_CENTER;
        text_draw(200, 96, &as, "GETTING NABBED!  MOVE!");
        ui_bar(150, 124, 100, 6, ar, UIC(0xFF4040, 255), UIC(0x202020, 200));
    }

    // ---- toasts: slide in from the left, slide out
    for (int i = 0; i < MAX_TOASTS; i++) {
        Toast* t = &s_toast[i];
        if (!t->live) continue;
        float in_ = ease_out_back(t->age / 0.35f);
        float out = smooth_step(TOAST_LIFE - 0.4f, TOAST_LIFE, t->age);
        TextStyle ts = text_style(FONT_UI, 14, UIC(t->color, 255));
        ts.flags = TX_SHADOW | TX_RICH;
        ts.alpha = clampf(t->age / 0.15f, 0, 1) * (1.0f - out);
        text_draw(8 - (1.0f - in_) * 120.0f - out * 40.0f, 54 + i * 15.0f, &ts, t->text);
    }

    // ---- radio popup slides down
    if (s_radioT > 0) {
        const char* name = g.radio < 0 ? "Radio off" : audio_station_name(g.radio);
        float a = fade_window(2.6f - s_radioT, 0, 0.25f, 2.6f, 0.4f);
        float y = 128 - (1.0f - ease_out_back((2.6f - s_radioT) / 0.35f)) * 20.0f;
        ui_panel(110, y, 180, 24, UIC(0x101428, (u8)(210 * a)), UIC(0xFF70C0, (u8)(220 * a)));
        TextStyle rs = text_style(FONT_UI, 15, UIC(0xFFFFFF, 255));
        rs.align = TA_CENTER;
        rs.alpha = a;
        text_draw(200, y + 3, &rs, name);
    }

    // ---- subtitles: fade in, type in, fade out
    if (s_subN > 0) {
        Sub* s = &s_sub[0];
        float a = fade_window(s->dur - s->t, 0.0f, 0.2f, s->dur, 0.25f);
        TextStyle body = text_style(FONT_UI, cfg.subtitleSize ? 17 : 15, UIC(0xFFFFFF, 255));
        body.flags = TX_WRAP | TX_SHADOW;
        body.maxW = 344;
        body.reveal = s_subAge * 60.0f;
        body.alpha = a;
        float bw, bh;
        text_measure(&body, s->text, &bw, &bh);
        float h = bh + 22;
        ui_rect(20, 236 - h, 360, h, UIC(0x080A18, (u8)(200 * a)));
        TextStyle who = text_style(FONT_SMALL, 13, speaker_color(s->who));
        who.alpha = a;
        text_draw(28, 238 - h, &who, s->who);
        text_draw(28, 252 - h, &body, s->text);
    }

    // ---- banner: letters pop in, subtitle fades
    if (s_bigT > 0) {
        float age = s_bigDur - s_bigT;
        float a = clampf(s_bigT * 2.0f, 0, 1);
        ui_rect(0, 132, 400, 50, UIC(0x000000, (u8)(a * 140)));
        TextStyle bt = text_style(FONT_DISPLAY, 42, UIC(s_bigColor, 255));
        bt.flags = TX_NOSCALE | TX_SHADOW | TX_GLOW;
        bt.glow = UIC(s_bigColor, 120);
        bt.alpha = a;
        kinetic_text(200, 132, &bt, s_bigTitle, age, 0.03f, 0.35f, KT_POP, -10000);
        if (s_bigSub[0]) {
            TextStyle bs = text_style(FONT_UI, 15, UIC(0xFFFFFF, 255));
            bs.flags = TX_SHADOW;
            bs.align = TA_CENTER;
            bs.alpha = a * smooth_step(0.2f, 0.5f, age);
            text_draw(200, 166, &bs, s_bigSub);
        }
    }

    draw_gps();
    draw_place_prompt();
    draw_card();
    if (cfg.minimapTop) hud_draw_minimap_top();
}

void hud_draw_minimap_top(void)
{
    minimap_draw_radar(350, 190, 42, 2.4f, true);
    ui_panel(306, 146, 88, 88, UIC(0x000000, 0), UIC(0xFFFFFF, 160));
}
