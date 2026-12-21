// mission.c - see mission.h
#include "gameplay/mission.h"
#include "gameplay/player.h"
#include "gameplay/vehicle.h"
#include "gameplay/wanted.h"
#include "gameplay/side.h"
#include "ai/peds.h"
#include "world/city.h"
#include "world/sky.h"
#include "render/models.h"
#include "render/camera.h"
#include "audio/audio.h"
#include "ui/hud.h"
#include "engine/log.h"
#include <stdio.h>
#include <string.h>

#define VSLOTS 8
#define PSLOTS 16

static int   s_cur = -1, s_pc, s_state = MS_IDLE, s_cpStep;
static float s_timer = -1, s_stepT, s_badT, s_survive = -1;
static bool  s_entered, s_stealth;
static u32   s_veh[VSLOTS], s_ped[PSLOTS];
static char  s_obj[112];
static const char* s_fail = "";
static V3    s_marker;
static bool  s_hasMarker;
static u32   s_markerColor;
static int   s_markerShape;
static V3    s_cpPos;
static float s_cpYaw;
static int   s_cpVeh = -1;
static int   s_lastReward;

int   mission_state(void) { return s_state; }
bool  mission_active(void) { return s_state == MS_RUNNING; }
int   mission_current(void) { return s_cur; }
const char* mission_objective(void) { return s_state == MS_RUNNING ? s_obj : ""; }
const char* mission_fail_reason(void) { return s_fail; }
float mission_timer(void) { return s_state == MS_RUNNING ? s_timer : -1; }
float mission_progress_timer(void) { return s_state == MS_RUNNING ? s_survive : -1; }
int   mission_last_reward(void) { return s_lastReward; }
bool  mission_stealth(void) { return s_state == MS_RUNNING && s_stealth; }

V3 mission_start_pos(int idx)
{
    if (idx < 0 || idx >= g_missionCount) return v3(0, 0, 0);
    V3 d = city_poi_door(g_missions[idx].poi);
    return v3(d.x - 1.5f, 0, d.z + 3.0f);
}

int mission_next(void) { return g.storyDone < g_missionCount ? g.storyDone : -1; }

static int vslot(int s) { return (s >= 0 && s < VSLOTS) ? veh_from_handle(s_veh[s]) : -1; }
static int pslot(int s) { return (s >= 0 && s < PSLOTS) ? ped_from_handle(s_ped[s]) : -1; }

static void clear_entities(void)
{
    for (int i = 0; i < VSLOTS; i++) {
        int v = vslot(i);
        if (v >= 0 && !g.veh[v].playerIn) g.veh[v].active = false;
        else if (v >= 0) { g.veh[v].important = false; g.veh[v].mission = false; }
        s_veh[i] = 0xFFFFFFFFu;
    }
    for (int i = 0; i < PSLOTS; i++) {
        int p = pslot(i);
        if (p >= 0) g.ped[p].active = false;
        s_ped[i] = 0xFFFFFFFFu;
    }
}

void mission_reset(void)
{
    s_cur = -1;
    s_state = MS_IDLE;
    s_timer = -1;
    s_survive = -1;
    s_stealth = false;
    s_hasMarker = false;
    for (int i = 0; i < VSLOTS; i++) s_veh[i] = 0xFFFFFFFFu;
    for (int i = 0; i < PSLOTS; i++) s_ped[i] = 0xFFFFFFFFu;
}

void mission_start(int idx)
{
    if (idx < 0 || idx >= g_missionCount) return;
    clear_entities();
    s_cur = idx;
    s_pc = 0;
    s_cpStep = 0;
    s_state = MS_RUNNING;
    s_timer = -1;
    s_survive = -1;
    s_stepT = 0;
    s_badT = 0;
    s_entered = false;
    s_stealth = false;
    s_hasMarker = false;
    s_obj[0] = 0;
    s_cpPos = g.pl.pos;
    s_cpYaw = g.pl.yaw;
    s_cpVeh = -1;
    side_cancel();
    LOGI("mission %d start: %s", idx + 1, g_missions[idx].name);
}

void mission_fail(const char* reason)
{
    if (s_state != MS_RUNNING) return;
    s_state = MS_FAILED;
    s_fail = reason;
    s_timer = -1;
    s_survive = -1;
    s_stealth = false;
    audio_sfx(SFX_FAIL, 1.0f, 0);
    LOGI("mission failed: %s", reason);
}

void mission_quit(void)
{
    clear_entities();
    s_state = MS_IDLE;
    s_cur = -1;
    s_stealth = false;
    s_timer = -1;
    s_survive = -1;
}

void mission_ack(void)
{
    if (s_state == MS_PASSED) { clear_entities(); s_state = MS_IDLE; s_cur = -1; }
}

void mission_retry(void)
{
    if (s_cur < 0) return;
    clear_entities();
    wanted_clear();
    player_reset(s_cpPos, s_cpYaw);
    if (s_cpVeh >= 0) {
        int vi = vehicle_spawn(s_cpVeh, s_cpPos, s_cpYaw, AI_NONE);
        if (vi >= 0) {
            g.veh[vi].mission = true;
            g.veh[vi].important = true;
            s_veh[0] = veh_handle(vi);
            player_enter_vehicle(vi);
        }
    }
    s_pc = s_cpStep;
    s_state = MS_RUNNING;
    s_timer = -1;
    s_survive = -1;
    s_stepT = 0;
    s_badT = 0;
    s_entered = false;
    s_stealth = false;
}

int mission_targets(int* out, int max)
{
    int n = 0;
    if (s_state != MS_RUNNING || s_cur < 0) return 0;
    const MStep* st = &g_missions[s_cur].steps[s_pc];
    if (st->op == M_DEFEAT) {
        for (int k = 0; k < st->b && n < max; k++) {
            int p = pslot(st->a + k);
            if (p >= 0 && !ped_is_ko(p)) out[n++] = p;
        }
    } else if (st->op == M_CATCH) {
        int p = pslot(st->a);
        if (p >= 0 && n < max) out[n++] = p;
    }
    return n;
}

bool mission_marker(V3* pos, u32* color)
{
    if (s_state == MS_RUNNING) {
        if (!s_hasMarker) return false;
        *pos = s_marker;
        *color = s_markerColor;
        return true;
    }
    int n = mission_next();
    if (n < 0) return false;
    *pos = mission_start_pos(n);
    *color = 0xFFD040;
    return true;
}

static void set_marker(V3 p, u32 c, int shape) { s_marker = p; s_markerColor = c; s_markerShape = shape; s_hasMarker = true; }

static float scaled_timer(float t)
{
    static const float k[3] = { 1.3f, 1.0f, 0.85f };
    return t * k[clampi(g.difficulty, 0, 2)];
}

// returns true when the step is complete
static bool exec(const MStep* st, float dt)
{
    (void)dt;
    bool first = !s_entered;
    s_entered = true;
    switch (st->op) {
        case M_END: {
            const MissionDef* m = &g_missions[s_cur];
            s_state = MS_PASSED;
            s_lastReward = m->reward;
            game_add_cash(m->reward, false);
            if (g.storyDone < s_cur + 1) g.storyDone = (u8)(s_cur + 1);
            s_timer = -1;
            s_survive = -1;
            s_stealth = false;
            s_hasMarker = false;
            audio_sfx(SFX_PASS, 1.0f, 0);
            game_save();
            LOGI("mission passed: %s", m->name);
            return false;
        }
        case M_TITLE:
            hud_mission_card(s_cur + 1, st->s1, g_missions[s_cur].giver, s_cur == g_missionCount - 1);
            return true;
        case M_SAY:
            if (first) hud_subtitle(st->s1, st->s2, st->v);
            return !hud_subtitle_busy();
        case M_SAYNB:
            hud_subtitle(st->s1, st->s2, st->v);
            return true;
        case M_OBJ:
            snprintf(s_obj, sizeof s_obj, "%s", st->s1);
            hud_msg(0xFFE070, "%s", st->s1);
            return true;
        case M_GOTO: {
            V3 t = v3(st->x, 0, st->z);
            set_marker(t, 0xFFD040, 0);
            float d = dist2d(g.pl.pos, t);
            if (d > st->r) return false;
            switch (st->a) {
                case GO_FOOT:
                    if (g.pl.state != PL_FOOT) { snprintf(s_obj, sizeof s_obj, "Get out of the vehicle."); return false; }
                    break;
                case GO_VEHICLE: if (g.pl.state != PL_DRIVE) return false; break;
                case GO_SLOTVEH: {
                    int v = vslot(st->b);
                    if (v < 0 || player_vehicle() != v) { snprintf(s_obj, sizeof s_obj, "You need the mission vehicle!"); return false; }
                } break;
                default: break;
            }
            s_hasMarker = false;
            audio_sfx(SFX_CHECK, 0.8f, 0);
            return true;
        }
        case M_SPAWN_VEH: {
            int vi = vehicle_spawn(st->b, v3(st->x, 0, st->z), st->v, AI_PARKED);
            if (vi >= 0) {
                g.veh[vi].mission = true;
                g.veh[vi].locked = (st->flags & MF_LOCKED) != 0;
                g.veh[vi].important = (st->flags & MF_IMPORTANT) != 0;
                g.veh[vi].hasDriver = false;
                if (st->a >= 0 && st->a < VSLOTS) s_veh[(int)st->a] = veh_handle(vi);
            }
            return true;
        }
        case M_ENTER: {
            int v = vslot(st->a);
            if (v < 0) { mission_fail("The vehicle is gone."); return false; }
            set_marker(g.veh[v].pos, 0x60C0FF, 1);
            if (player_vehicle() == v) { s_hasMarker = false; return true; }
            return false;
        }
        case M_SPAWN_PED: {
            int pi = ped_spawn(st->b, v3(st->x, 0, st->z), st->v);
            if (pi >= 0) {
                Ped* p = &g.ped[pi];
                p->mission = true;
                p->name = st->s1;
                if (st->r > 0) { p->maxHp = st->r; p->hp = st->r; }
                if (st->flags & MF_CAPTAIN) { p->hatColorTag = 0xF0F0F0; p->jacket = 0x2A7A8A; p->scale = 1.15f; }
                if (st->b == PK_CONTACT && st->s1 && strstr(st->s1, "Lenny")) { p->jacket = 0x7A3AA0; p->pants = 0xE0C040; }
                if (st->a >= 0 && st->a < PSLOTS) s_ped[(int)st->a] = ped_handle(pi);
            }
            return true;
        }
        case M_PATROL: {
            int p = pslot(st->a);
            if (p >= 0) ped_set_patrol(p, g.ped[p].pos, v3(st->x, 0, st->z));
            return true;
        }
        case M_HOSTILE: {
            int p = pslot(st->a);
            if (p >= 0) { g.ped[p].hostile = true; g.ped[p].state = PS_CHASE; }
            return true;
        }
        case M_DESPAWN: {
            int p = pslot(st->a);
            if (p >= 0) g.ped[p].active = false;
            s_ped[(int)st->a] = 0xFFFFFFFFu;
            return true;
        }
        case M_DEFEAT: {
            s_hasMarker = false;
            for (int k = 0; k < st->b; k++) {
                int p = pslot(st->a + k);
                if (p >= 0 && !ped_is_ko(p)) return false;
            }
            return true;
        }
        case M_ROUTE: {
            int v = vslot(st->a);
            if (v >= 0) {
                int ai = st->b == RT_FLEE ? AI_FLEE : st->b == RT_RACER ? AI_RACER : AI_ROUTE;
                vehicle_set_route(v, st->path, st->pathLen, st->v, ai, (st->flags & MF_LOOP) != 0);
            }
            return true;
        }
        case M_PED_ROUTE: {
            int p = pslot(st->a);
            static const float k[3] = { 0.9f, 1.0f, 1.12f };
            if (p >= 0) ped_set_route(p, st->path, st->pathLen, st->v * k[clampi(g.difficulty, 0, 2)]);
            return true;
        }
        case M_FOLLOW: {
            int v = vslot(st->a);
            if (v < 0 || g.veh[v].wrecked) { mission_fail("The target is gone."); return false; }
            Vehicle* t = &g.veh[v];
            set_marker(t->pos, 0xFF6060, 1);
            float d = dist2d(g.pl.pos, t->pos);
            if (d > st->r) { s_badT += dt; if (s_badT > 6.0f) mission_fail("You lost them."); }
            else if (st->v > 0 && d < st->v) { s_badT += dt; if (s_badT > 3.0f) mission_fail("Too close - they spotted you!"); }
            else s_badT = maxf(0, s_badT - dt);
            if (t->routeSpeed <= 0 && fabsf(t->speed) < 1.0f) { s_hasMarker = false; s_badT = 0; return true; }
            return false;
        }
        case M_CATCH: {
            int p = pslot(st->a);
            if (p < 0) { mission_fail("They got away."); return false; }
            set_marker(g.ped[p].pos, 0xFF6060, 1);
            if (ped_is_down(p)) { s_hasMarker = false; return true; }
            if (dist2d(g.pl.pos, g.ped[p].pos) > st->r) { s_badT += dt; if (s_badT > 5.0f) mission_fail("They got away."); }
            else s_badT = 0;
            return false;
        }
        case M_TIMER:     s_timer = scaled_timer(st->v); return true;
        case M_TIMER_OFF: s_timer = -1; return true;
        case M_HEAT:      wanted_set(st->a); return true;
        case M_LOSE_HEAT:
            s_hasMarker = false;
            if (first) snprintf(s_obj, sizeof s_obj, "Lose the heat.");
            return wanted_stars() == 0;
        case M_WAIT:      return s_stepT >= st->v;
        case M_SURVIVE:
            s_survive = st->v - s_stepT;
            if (s_stepT >= st->v) { s_survive = -1; return true; }
            return false;
        case M_STEALTH:
            s_stealth = st->a != 0;
            if (s_stealth) peds_guard_spotted();   // reset the flag
            return true;
        case M_CHECKPOINT:
            s_cpPos = v3(st->x, 0, st->z);
            s_cpYaw = st->v;
            s_cpVeh = st->b;
            s_cpStep = s_pc + 1;
            return true;
        case M_WEAPON:
            player_give_weapon(st->a, st->b);
            hud_msg(0x80E0FF, "Got: %s", weapon_def(st->a)->name);
            return true;
        case M_TIME:      g.timeOfDay = st->v; return true;
        case M_DESTROY: {
            int v = vslot(st->a);
            if (v < 0) return true;
            Vehicle* t = &g.veh[v];
            if (t->wrecked) { s_hasMarker = false; return true; }
            set_marker(t->pos, 0xFF4040, 1);
            if (dist2d(g.pl.pos, t->pos) > st->r) { s_badT += dt; if (s_badT > 8.0f) mission_fail("He got away."); }
            else s_badT = 0;
            return false;
        }
        case M_PICKUP: {
            V3 t = v3(st->x, 0, st->z);
            set_marker(t, 0x80FF80, 2);
            float r = g.pl.state == PL_DRIVE ? 5.0f : 1.8f;
            if (dist2d(g.pl.pos, t) < r) { audio_sfx(SFX_PICKUP, 1.0f, 0); s_hasMarker = false; return true; }
            return false;
        }
        case M_CAMERA:
            camera_cinematic(v3(st->x, st->r, st->z), v3(g.pl.pos.x, g.pl.pos.y + 1.5f, g.pl.pos.z), st->v);
            return true;
        case M_CLEAR:
            clear_entities();
            return true;
        case M_CASH:
            game_add_cash((int)st->v, true);
            return true;
    }
    return true;
}

void mission_update(float dt)
{
    if (s_state != MS_RUNNING) {
        // start the next story mission by walking/driving into its marker
        int n = mission_next();
        if (s_state == MS_IDLE && n >= 0 && !side_active() && g.pl.state != PL_KO && g.pl.state != PL_NABBED &&
            wanted_stars() == 0 && dist2d(g.pl.pos, mission_start_pos(n)) < 2.5f) {
            if (g.pl.state == PL_DRIVE) player_exit_vehicle(false);
            mission_start(n);
        }
        return;
    }
    // global fail conditions
    if (g.pl.state == PL_KO) { mission_fail("You got knocked out."); return; }
    if (g.pl.state == PL_NABBED) { mission_fail("You got nabbed."); return; }
    for (int i = 0; i < VSLOTS; i++) {
        int v = vslot(i);
        if (v >= 0 && g.veh[v].important && g.veh[v].wrecked) { mission_fail("The mission vehicle got wrecked."); return; }
    }
    if (s_stealth && peds_guard_spotted()) { mission_fail("You were spotted!"); return; }
    if (s_timer >= 0) {
        s_timer -= dt;
        if (s_timer <= 0) { s_timer = -1; mission_fail("Out of time!"); return; }
    }

    s_stepT += dt;
    const MissionDef* m = &g_missions[s_cur];
    for (int guard = 0; guard < 40 && s_state == MS_RUNNING && s_pc < m->nSteps; guard++) {
        if (!exec(&m->steps[s_pc], dt)) break;
        s_pc++;
        s_stepT = 0;
        s_badT = 0;
        s_entered = false;
    }
}

void mission_draw(void)
{
    float t = g.time;
    if (s_state == MS_RUNNING) {
        if (s_hasMarker) {
            if (s_markerShape == 2) draw_crate(v3(s_marker.x, 0, s_marker.z), t, 0.7f, 0xC89650);
            if (s_markerShape == 1) {
                // floating arrow over a target
                draw_marker(v3(s_marker.x, s_marker.y + 1.5f, s_marker.z), s_markerColor, t, 0);
            } else draw_marker(s_marker, s_markerColor, t, s_markerShape == 2 ? 1 : 0);
        }
        int ids[8];
        int n = mission_targets(ids, 8);
        for (int i = 0; i < n; i++) {
            Ped* p = &g.ped[ids[i]];
            Mat34 mm;
            mat34_trs(&mm, v3(p->pos.x, p->pos.y + 2.3f * p->scale + 0.15f * sinf(t * 5), p->pos.z), t * 3, 0, 0.785f, v3(0.3f, 0.3f, 0.3f));
            dyn_box(&mm, 0xFF4040, A_GLOW);
        }
        return;
    }
    int n = mission_next();
    if (n >= 0 && !side_active()) draw_marker(mission_start_pos(n), 0xFFD040, t, 0);
}
