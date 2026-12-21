// hud.c - see hud.h
#include "ui/hud.h"
#include "ui/ui2d.h"
#include "ui/minimap.h"
#include "game.h"
#include "gameplay/mission.h"
#include "gameplay/side.h"
#include "gameplay/wanted.h"
#include "gameplay/vehicle.h"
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

typedef struct { char text[80]; u32 color; float t; } Toast;
typedef struct { char who[40]; char text[160]; float t; } Sub;

static Toast s_toast[MAX_TOASTS];
static Sub   s_sub[MAX_SUBS];
static int   s_subN;
static char  s_bigTitle[40], s_bigSub[80];
static float s_bigT, s_bigDur;
static u32   s_bigColor;
static float s_radioT;
static int   s_lastDistrict = -1;
static float s_districtT;

void hud_reset(void)
{
    memset(s_toast, 0, sizeof s_toast);
    s_subN = 0;
    s_bigT = 0;
    s_radioT = 0;
    s_lastDistrict = -1;
}

void hud_msg(u32 rgb, const char* fmt, ...)
{
    // shift older toasts down
    for (int i = MAX_TOASTS - 1; i > 0; i--) s_toast[i] = s_toast[i - 1];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(s_toast[0].text, sizeof s_toast[0].text, fmt, ap);
    va_end(ap);
    s_toast[0].color = rgb;
    s_toast[0].t = 3.2f;
}

void hud_big(const char* title, const char* sub, float secs, u32 rgb)
{
    snprintf(s_bigTitle, sizeof s_bigTitle, "%s", title ? title : "");
    snprintf(s_bigSub, sizeof s_bigSub, "%s", sub ? sub : "");
    s_bigT = s_bigDur = secs;
    s_bigColor = rgb;
}

void hud_subtitle(const char* who, const char* text, float secs)
{
    if (s_subN >= MAX_SUBS) return;
    Sub* s = &s_sub[s_subN++];
    snprintf(s->who, sizeof s->who, "%s", who ? who : "");
    snprintf(s->text, sizeof s->text, "%s", text ? text : "");
    float auto_t = 1.8f + 0.05f * (float)strlen(s->text);
    s->t = secs > 0 ? secs : (auto_t > 6.5f ? 6.5f : auto_t);
}

bool hud_subtitle_busy(void) { return s_subN > 0; }
void hud_radio_popup(void) { s_radioT = 2.5f; }

void hud_update(float dt)
{
    for (int i = 0; i < MAX_TOASTS; i++) if (s_toast[i].t > 0) s_toast[i].t -= dt;
    if (s_subN > 0) {
        s_sub[0].t -= dt;
        if (s_sub[0].t <= 0) {
            for (int i = 1; i < s_subN; i++) s_sub[i - 1] = s_sub[i];
            s_subN--;
        }
    }
    if (s_bigT > 0) s_bigT -= dt;
    if (s_radioT > 0) s_radioT -= dt;
    int d = city_district_at(g.pl.pos.x, g.pl.pos.z);
    if (d != s_lastDistrict) { s_lastDistrict = d; s_districtT = 3.0f; }
    if (s_districtT > 0) s_districtT -= dt;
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
            float r = clampf(260.0f / maxf(dep, 1.0f), 8, 26);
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
            u32 c = e->hostile ? UIC(0xFF3030, 255) : UIC(0xFFD040, 255);
            ui_text_shadow(sx, sy - 22, 0.9f, c, AL_CENTER, "%s", e->hostile ? "!" : "?");
            if (!e->hostile) ui_bar(sx - 12, sy - 2, 24, 3, e->alert, UIC(0xFF6030, 255), UIC(0x202020, 200));
        } else if (e->name) {
            ui_text_shadow(sx, sy - 10, 0.38f, UIC(0xFFE0A0, 255), AL_CENTER, "%s", e->name);
            if (e->maxHp > 100) ui_bar(sx - 20, sy + 4, 40, 3, e->hp / e->maxHp, UIC(0xFF5050, 255), UIC(0x202020, 200));
        }
    }
}

void hud_draw_top(void)
{
    Player* p = &g.pl;
    draw_rain();
    draw_reticles();

    // ---- health / stamina / weapon (top-left)
    ui_panel(4, 4, 132, 42, UIC(0x101428, 150), UIC(0x404A78, 200));
    ui_bar(10, 10, 120, 8, p->hp / p->maxHp, p->hp < 30 ? UIC(0xFF4040, 255) : UIC(0x50E070, 255), UIC(0x402020, 220));
    ui_bar(10, 22, 120, 4, p->stamina / p->maxStamina, UIC(0x50C8FF, 255), UIC(0x203040, 220));
    const WeaponDef* w = weapon_def(p->weapon);
    ui_rect(10, 31, 10, 10, UIC(w->color, 255));
    if (w->ranged) ui_text(24, 29, 0.42f, UIC(0xF0F0FF, 255), AL_LEFT, "%s  %d", w->name, p->ammo[p->weapon]);
    else ui_text(24, 29, 0.42f, UIC(0xF0F0FF, 255), AL_LEFT, "%s", w->name);

    // ---- cash / stars / clock (top-right)
    ui_text_shadow(394, 2, 0.62f, UIC(0x70FF90, 255), AL_RIGHT, "$%ld", (long)p->cash);
    int stars = wanted_stars();
    bool blink = stars > 0 && wanted_seen() && fmodf(g.time, 0.5f) < 0.25f;
    for (int i = 0; i < 5; i++) {
        float cx = 388 - (4 - i) * 15.0f;
        bool on = i < stars;
        ui_star(cx, 30, 7.0f, UIC(0x000000, 160));
        ui_star(cx, 29, 6.5f, on ? (blink ? UIC(0xFFFFFF, 255) : UIC(0xFFD030, 255)) : UIC(0x505060, 160));
    }
    ui_text_shadow(394, 38, 0.4f, UIC(0xD0D8FF, 255), AL_RIGHT, "%s  %s", game_time_string(), sky_weather_name(g.weather));

    // ---- objective / timers (top-center)
    const char* obj = mission_active() ? mission_objective() : side_objective();
    if (obj && obj[0]) {
        float tw = ui_text_width(0.45f, obj);
        if (tw > 240) tw = 240;
        ui_rect(200 - tw * 0.5f - 6, 52, tw + 12, 18, UIC(0x101428, 170));
        ui_text_shadow(200, 53, 0.45f, UIC(0xFFE070, 255), AL_CENTER, "%s", obj);
    }
    float timer = mission_active() ? mission_timer() : side_timer();
    if (timer >= 0) {
        int s = (int)ceilf(timer);
        ui_text_shadow(200, 70, 0.8f, s <= 10 ? UIC(0xFF5050, 255) : UIC(0xFFFFFF, 255), AL_CENTER, "%d:%02d", s / 60, s % 60);
    }
    float surv = mission_progress_timer();
    if (surv >= 0) {
        ui_text_shadow(200, 72, 0.5f, UIC(0xFFFFFF, 255), AL_CENTER, "Drilling... %d", (int)ceilf(surv));
        ui_bar(140, 92, 120, 6, 1.0f - surv / 30.0f, UIC(0xFFD040, 255), UIC(0x303030, 200));
    }

    // ---- district name when entering a new one
    if (s_districtT > 0 && s_lastDistrict > 0)
        ui_text_shadow(200, 30, 0.55f, UIC(0xFFFFFF, (int)(255 * clampf(s_districtT, 0, 1))), AL_CENTER, "%s", city_district_name(s_lastDistrict));

    // ---- vehicle info (bottom-left)
    if (p->state == PL_DRIVE && p->veh >= 0) {
        Vehicle* v = &g.veh[p->veh];
        const VehDef* d = veh_def(v->type);
        ui_panel(4, 176, 116, 44, UIC(0x101428, 150), UIC(0x404A78, 200));
        ui_text_shadow(10, 178, 0.75f, UIC(0xFFFFFF, 255), AL_LEFT, "%d", (int)(fabsf(v->speed) * 3.6f));
        ui_text(72, 186, 0.4f, UIC(0xA0A8D0, 255), AL_LEFT, "km/h");
        ui_text(10, 204, 0.36f, UIC(0xC8CCE8, 255), AL_LEFT, "%s %s", d->brand, d->model);
        ui_bar(84, 210, 30, 4, v->health / d->health, UIC(0x50E070, 255), UIC(0x402020, 220));
    }

    // ---- arrest progress
    float ar = wanted_arrest_progress();
    if (ar > 0.02f) {
        ui_text_shadow(200, 96, 0.55f, UIC(0xFF6060, 255), AL_CENTER, "GETTING NABBED! Move!");
        ui_bar(150, 116, 100, 6, ar, UIC(0xFF4040, 255), UIC(0x202020, 200));
    }

    // ---- toasts (left)
    for (int i = 0; i < MAX_TOASTS; i++) {
        Toast* t = &s_toast[i];
        if (t->t <= 0) continue;
        u8 a = (u8)(255 * clampf(t->t, 0, 1));
        ui_text_shadow(8, 54 + i * 15.0f, 0.43f, UIC(t->color, a), AL_LEFT, "%s", t->text);
    }

    // ---- radio popup
    if (s_radioT > 0) {
        const char* name = g.radio < 0 ? "Radio off" : audio_station_name(g.radio);
        ui_panel(120, 128, 160, 22, UIC(0x101428, 200), UIC(0xFF70C0, 220));
        ui_text(200, 131, 0.45f, UIC(0xFFFFFF, 255), AL_CENTER, "%s", name);
    }

    // ---- subtitles (bottom)
    if (s_subN > 0) {
        float scale = cfg.subtitleSize ? 0.55f : 0.46f;
        float h = cfg.subtitleSize ? 52 : 44;
        ui_rect(20, 236 - h, 360, h, UIC(0x080A18, 200));
        ui_text(28, 238 - h, 0.42f, speaker_color(s_sub[0].who), AL_LEFT, "%s", s_sub[0].who);
        ui_text_wrap(28, 252 - h, 344, scale, UIC(0xFFFFFF, 255), s_sub[0].text);
    }

    // ---- banner
    if (s_bigT > 0) {
        float age = s_bigDur - s_bigT;
        float sc = age < 0.2f ? 0.6f + age * 2.0f : 1.0f;
        u8 a = (u8)(255 * clampf(s_bigT * 2.0f, 0, 1));
        ui_rect(0, 132, 400, 46, UIC(0x000000, (u8)(a * 0.55f)));
        ui_text_shadow(200, 132, 1.05f * sc, UIC(s_bigColor, a), AL_CENTER, "%s", s_bigTitle);
        if (s_bigSub[0]) ui_text_shadow(200, 162, 0.5f, UIC(0xFFFFFF, a), AL_CENTER, "%s", s_bigSub);
    }

    if (cfg.minimapTop) hud_draw_minimap_top();
}

void hud_draw_minimap_top(void)
{
    minimap_draw_radar(350, 190, 42, 2.4f, true);
    ui_panel(306, 146, 88, 88, UIC(0x000000, 0), UIC(0xFFFFFF, 160));
}
