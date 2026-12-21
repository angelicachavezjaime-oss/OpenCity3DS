// peds.c - see peds.h
#include "ai/peds.h"
#include "gameplay/combat.h"
#include "gameplay/player.h"
#include "gameplay/wanted.h"
#include "gameplay/vehicle.h"
#include "world/city.h"
#include "world/sky.h"
#include "render/models.h"
#include "render/particles.h"
#include "audio/audio.h"
#include <string.h>

static const u32 kJackets[] = { 0xD05050, 0x5070C0, 0x60A060, 0xE0B040, 0x9060B0, 0xE07030, 0x40A0A0, 0xC0C0C0, 0x505860, 0xF080A0 };
static const u32 kPants[]   = { 0x303848, 0x5A4A3A, 0x2A2A30, 0x6A7A90, 0x806048 };
static const u32 kSkins[]   = { 0xF0C8A0, 0xD8A880, 0xB07850, 0x80583A, 0x5A3E28 };
static const u32 kHair[]    = { 0x2A2018, 0x5A3A20, 0xD8B060, 0x8A2A20, 0x909090, 0x101010 };
#define PICKC(a) a[rng_int(&g.rng, (int)(sizeof(a) / sizeof(a[0])))]

static float s_spawnT;
static bool  s_spotted;

int ped_spawn(int kind, V3 pos, float yaw)
{
    for (int i = 0; i < MAX_PEDS; i++) {
        Ped* p = &g.ped[i];
        if (p->active) continue;
        u8 gen = p->gen;
        memset(p, 0, sizeof *p);
        p->gen = (u8)(gen + 1);
        p->active = true;
        p->kind = (u8)kind;
        p->pos = pos;
        p->yaw = yaw;
        p->aYaw = yaw;
        p->aIdle = rng_range(&g.rng, 0.0f, 6.0f);
        p->scale = 1.0f;
        p->speedMul = 1.0f;
        p->car = -1;
        p->bx = -1;
        p->jacket = PICKC(kJackets);
        p->pants = PICKC(kPants);
        p->skin = PICKC(kSkins);
        p->hair = PICKC(kHair);
        p->maxHp = 30;
        p->weapon = W_FISTS;
        p->dir = rng_f(&g.rng) < 0.5f ? 1 : -1;
        switch (kind) {
            case PK_COP:
                p->jacket = 0x2A3C78; p->pants = 0x1E2440; p->maxHp = 45; p->hostile = true;
                p->weapon = (wanted_stars() >= 3 && rng_f(&g.rng) < 0.5f) ? W_BLASTER : W_BATON;
                p->state = PS_CHASE;
                break;
            case PK_SWAT:
                p->jacket = 0x1A1E26; p->pants = 0x1A1E26; p->maxHp = 70; p->hostile = true;
                p->weapon = W_BLASTER; p->state = PS_CHASE;
                break;
            case PK_THUG:
                p->jacket = 0x9AA0A8; p->pants = 0x202024; p->maxHp = 40; p->hostile = true; p->state = PS_CHASE;
                break;
            case PK_BOSS:
                p->jacket = 0xB4542A; p->pants = 0x2A2A30; p->maxHp = 220; p->hostile = true; p->state = PS_CHASE;
                p->scale = 1.35f;
                break;
            case PK_GUARD:
                p->jacket = 0x2E5A64; p->pants = 0x1E2A30; p->maxHp = 40; p->state = PS_PATROL;
                p->patrolA = pos; p->patrolB = pos;
                break;
            case PK_RUNNER:
                p->jacket = 0xE0E040; p->pants = 0x40406A; p->maxHp = 25; p->state = PS_RUN_ROUTE;
                break;
            case PK_CONTACT:
                p->maxHp = 100; p->state = PS_IDLE;
                break;
            default:
                p->state = PS_WALK;
                p->speedMul = rng_range(&g.rng, 0.85f, 1.2f);
                break;
        }
        p->hp = p->maxHp;
        return i;
    }
    return -1;
}

void ped_free(int i) { if (i >= 0 && i < MAX_PEDS) g.ped[i].active = false; }

void peds_clear(bool keepMission)
{
    for (int i = 0; i < MAX_PEDS; i++) {
        if (keepMission && g.ped[i].mission) continue;
        g.ped[i].active = false;
    }
}

int peds_count(int kind)
{
    int n = 0;
    for (int i = 0; i < MAX_PEDS; i++) if (g.ped[i].active && g.ped[i].kind == kind && g.ped[i].state != PS_KO) n++;
    return n;
}

bool ped_is_down(int i)
{
    if (i < 0 || i >= MAX_PEDS || !g.ped[i].active) return true;
    u8 s = g.ped[i].state;
    return s == PS_KNOCK || s == PS_DOWN || s == PS_KO || s == PS_GETUP;
}

bool ped_is_ko(int i)
{
    if (i < 0 || i >= MAX_PEDS || !g.ped[i].active) return true;
    return g.ped[i].state == PS_KO;
}

bool peds_guard_spotted(void) { bool s = s_spotted; s_spotted = false; return s; }

void ped_set_patrol(int i, V3 a, V3 b)
{
    if (i < 0) return;
    g.ped[i].patrolA = a;
    g.ped[i].patrolB = b;
    g.ped[i].leg = 1;
    g.ped[i].state = PS_PATROL;
}

void ped_set_route(int i, const float* xz, int n, float speedMul)
{
    if (i < 0) return;
    Ped* p = &g.ped[i];
    p->route = xz;
    p->routeLen = n;
    p->routeIdx = 0;
    p->speedMul = speedMul;
    p->state = PS_RUN_ROUTE;
}

void ped_hit(int i, float dmg, V3 from, int flags, V3 fly)
{
    if (i < 0 || i >= MAX_PEDS) return;
    Ped* p = &g.ped[i];
    if (!p->active || p->state == PS_KO) return;
    p->hp -= dmg;
    p->flash = 0.15f;
    p->hitT = g.time;
    V3 away = v3_norm(v3_sub(p->pos, from));
    if (flags & HIT_NET) { p->net = 4.0f; particles_spawn(P_NET, v3(p->pos.x, p->pos.y + 1.0f, p->pos.z), 6); }
    if (flags & HIT_STUN) p->stun = 2.0f;
    particles_spawn(P_STAR, v3(p->pos.x, p->pos.y + 1.6f * p->scale, p->pos.z), 4);
    if ((flags & HIT_KNOCK) || p->hp <= 0) {
        p->state = PS_KNOCK;
        p->t = 0;
        if (v3_len(fly) > 0.01f) p->vel = fly;
        else p->vel = v3(away.x * ((flags & HIT_BIG) ? 7.0f : 3.5f), (flags & HIT_BIG) ? 4.5f : 2.5f, away.z * ((flags & HIT_BIG) ? 7.0f : 3.5f));
        if (p->kind == PK_BOSS) p->vel = v3_scale(p->vel, 0.4f);
        p->pos.y += 0.05f;
    } else {
        p->pos.x += away.x * 0.35f;
        p->pos.z += away.z * 0.35f;
    }
    if (flags & HIT_BYPLAYER) {
        if (p->kind == PK_GUARD && !p->hostile) { p->alert = 1.0f; p->hostile = true; s_spotted = true; }
        if (p->kind == PK_CIV || p->kind == PK_CONTACT) game_chaos(p->pos, 16.0f);
        if (p->hp <= 0) g.stats[STAT_KOS]++;
    }
    if (p->hp <= 0) p->hp = 0;
}

int ped_find_target(V3 pos, float yaw, float range, float cone)
{
    int best = -1;
    float bestScore = 1e9f;
    for (int i = 0; i < MAX_PEDS; i++) {
        Ped* p = &g.ped[i];
        if (!p->active || p->state == PS_KO || p->kind == PK_CONTACT) continue;
        float d = dist2d(pos, p->pos);
        if (d > range) continue;
        float a = fabsf(wrap_pi(yaw_to(pos, p->pos) - yaw));
        if (a > cone) continue;
        float score = d + a * 6.0f - (p->hostile ? 6.0f : 0.0f) + (ped_is_down(i) ? 8.0f : 0.0f);
        if (score < bestScore) { bestScore = score; best = i; }
    }
    return best;
}

void ped_eject_driver(const Vehicle* v)
{
    V3 door = vehicle_door(v);
    int k = (v->type == VT_POLICE || v->type == VT_SWAT) ? PK_COP : PK_CIV;
    int i = ped_spawn(k, door, v->yaw + PI_F * 0.5f);
    if (i < 0) return;
    Ped* p = &g.ped[i];
    if (k == PK_CIV) {
        p->state = PS_FLEE;
        p->t = 5.0f;
        p->goal = v3_madd(p->pos, v3_norm(v3_sub(p->pos, g.pl.pos)), 15.0f);
        p->vel = v3(0, 2.5f, 0);
    }
}

// ------------------------------------------------------------------ movement
static void steer_toward(Ped* p, V3 target, float speed, float dt)
{
    float d = dist2d(p->pos, target);
    if (d < 0.05f) { p->vel.x = p->vel.z = 0; return; }
    float want = yaw_to(p->pos, target);
    float dy = wrap_pi(want - p->yaw);
    p->yaw = wrap_pi(p->yaw + clampf(dy * smooth_k(10.0f, dt), -9.0f * dt, 9.0f * dt));
    V3 f = heading_fwd(p->yaw);
    float s = minf(speed, d / maxf(dt, 0.001f));
    // slow down while turning sharply; ease velocity instead of setting it
    s *= 1.0f - 0.5f * clampf(fabsf(dy) / 1.6f, 0, 1);
    float k = smooth_k(s > len2d(p->vel.x, p->vel.z) ? 7.0f : 10.0f, dt);
    p->vel.x = lerpf(p->vel.x, f.x * s, k);
    p->vel.z = lerpf(p->vel.z, f.z * s, k);
}

static void integrate(Ped* p, float dt, bool grounded)
{
    float ox = p->pos.x, oz = p->pos.z;
    p->pos.x += p->vel.x * dt;
    p->pos.z += p->vel.z * dt;
    float gy = city_ground_y(p->pos.x, p->pos.z);
    if (!grounded || p->pos.y > gy + 0.02f || p->vel.y > 0) {
        p->vel.y -= 16.0f * dt;
        p->pos.y += p->vel.y * dt;
        if (p->pos.y <= gy) { p->pos.y = gy; p->vel.y = 0; }
    } else p->pos.y = gy;
    city_collide(&p->pos.x, &p->pos.z, 0.33f * p->scale, p->pos.y, NULL);
    if (city_in_water(p->pos.x, p->pos.z)) { p->pos.x = ox; p->pos.z = oz; }
    float moved = len2d(p->pos.x - ox, p->pos.z - oz);
    p->anim += moved * 3.2f;
}

static void snap_to_sidewalk(Ped* p)
{
    int bx = (int)floorf(p->pos.x / CELL), bz = (int)floorf(p->pos.z / CELL);
    int d = city_district(bx, bz);
    if (d == D_SEA || d == D_CANAL) { p->bx = -1; return; }
    p->bx = (s16)bx; p->bz = (s16)bz;
    float best = 1e9f;
    for (int c = 0; c < 4; c++) {
        float dd = dist2d_sq(p->pos, city_sidewalk_corner(bx, bz, c));
        if (dd < best) { best = dd; p->corner = (u8)c; }
    }
}

static void civ_walk(Ped* p, float dt)
{
    if (p->bx < 0) snap_to_sidewalk(p);
    if (p->bx < 0) { p->vel.x = p->vel.z = 0; return; }
    V3 target = city_sidewalk_corner(p->bx, p->bz, p->corner);
    steer_toward(p, target, 1.4f * p->speedMul, dt);
    if (dist2d(p->pos, target) < 0.7f) {
        // maybe cross the street at the crosswalk
        if (rng_f(&g.rng) < 0.18f) {
            static const int cross[4][2][3] = {
                { { -1, 0, 1 }, { 0, -1, 3 } }, { { 1, 0, 0 }, { 0, -1, 2 } },
                { { 1, 0, 3 }, { 0, 1, 1 } },   { { -1, 0, 2 }, { 0, 1, 0 } },
            };
            const int* c = cross[p->corner & 3][rng_int(&g.rng, 2)];
            int nbx = p->bx + c[0], nbz = p->bz + c[1];
            int d = city_district(nbx, nbz);
            if (d != D_SEA && d != D_CANAL) { p->bx = (s16)nbx; p->bz = (s16)nbz; p->corner = (u8)c[2]; return; }
        }
        p->corner = (u8)((p->corner + p->dir) & 3);
        if (rng_f(&g.rng) < 0.12f) { p->state = PS_IDLE; p->t = rng_range(&g.rng, 1.5f, 4.0f); }
    }
}

static bool react_to_threats(Ped* p)
{
    V3 where;
    if (game_chaos_near(p->pos, 1.5f, &where)) {
        if (rng_f(&g.rng) < 0.25f) { p->state = PS_COWER; p->t = rng_range(&g.rng, 2.0f, 4.0f); }
        else {
            p->state = PS_FLEE;
            p->t = rng_range(&g.rng, 4.0f, 7.0f);
            p->goal = v3_madd(p->pos, v3_norm(v3_sub(p->pos, where)), 25.0f);
        }
        return true;
    }
    // a speeding player car close by: jump away
    if (g.pl.state == PL_DRIVE && g.pl.veh >= 0) {
        const Vehicle* v = &g.veh[g.pl.veh];
        if (fabsf(v->speed) > 9.0f && dist2d_sq(p->pos, v->pos) < 7.0f * 7.0f) {
            p->state = PS_FLEE;
            p->t = 3.0f;
            V3 r = heading_right(v->yaw);
            float side = (p->pos.x - v->pos.x) * r.x + (p->pos.z - v->pos.z) * r.z;
            p->goal = v3_madd(p->pos, r, side >= 0 ? 8.0f : -8.0f);
            return true;
        }
    }
    return false;
}

static V3 player_target_pos(void)
{
    if (g.pl.state == PL_DRIVE && g.pl.veh >= 0) return g.veh[g.pl.veh].pos;
    return g.pl.pos;
}

static void hostile_ai(Ped* p, float dt)
{
    V3 tp = player_target_pos();
    float d = dist2d(p->pos, tp);
    float runSpeed = (p->kind == PK_BOSS ? 4.6f : 5.0f) * (0.92f + 0.06f * g.difficulty) * p->speedMul;
    bool ranged = (p->weapon == W_BLASTER);

    // boss charge attack
    if (p->kind == PK_BOSS) {
        if (p->dash > 0) {
            p->dash -= dt;
            V3 f = heading_fwd(p->yaw);
            p->vel.x = f.x * 11.0f; p->vel.z = f.z * 11.0f;
            if (g.pl.state == PL_FOOT && dist2d(p->pos, g.pl.pos) < 1.4f * p->scale) {
                player_hurt(18.0f * diff_enemy_damage(), p->pos, HIT_KNOCK | HIT_BIG);
                p->dash = 0;
            }
            return;
        }
        if (p->windup > 0) {
            p->windup -= dt;
            p->vel.x = p->vel.z = 0;
            p->yaw = approach_angle(p->yaw, yaw_to(p->pos, tp), 5.0f * dt);
            p->flash = fmodf(p->windup, 0.2f) < 0.1f ? 0.05f : 0;
            if (p->windup <= 0) { p->dash = 0.7f; audio_sfx(SFX_WHOOSH, 0.9f, 0); }
            return;
        }
        p->cd -= dt;
        if (p->charge <= 0 && d > 4.0f && d < 15.0f) { p->windup = 0.8f; p->charge = rng_range(&g.rng, 3.5f, 5.5f); return; }
        p->charge -= dt;
    }

    if (ranged && d < 14.0f && d > 4.0f && g.pl.state != PL_KO) {
        p->vel.x = p->vel.z = 0;
        p->yaw = approach_angle(p->yaw, yaw_to(p->pos, tp), 6.0f * dt);
        p->cd -= dt;
        if (p->cd <= 0) {
            p->cd = 1.5f - 0.2f * g.difficulty;
            V3 from = v3(p->pos.x, p->pos.y + 1.3f, p->pos.z);
            V3 dir = v3_norm(v3_sub(v3(tp.x, tp.y + 1.0f, tp.z), from));
            combat_fire(W_BLASTER, from, dir, 1);
        }
        p->state = PS_ATTACK;
        return;
    }
    if (d > 1.4f * p->scale) {
        p->state = PS_CHASE;
        steer_toward(p, tp, runSpeed, dt);
        return;
    }
    // melee range
    p->state = PS_ATTACK;
    p->vel.x = p->vel.z = 0;
    p->yaw = approach_angle(p->yaw, yaw_to(p->pos, tp), 8.0f * dt);
    p->cd -= dt;
    if (p->cd <= 0) {
        p->cd = (p->kind == PK_COP ? 1.3f : 1.1f) - 0.1f * g.difficulty;
        if (g.pl.state == PL_FOOT) {
            float dmg = (p->kind == PK_BOSS ? 12.0f : p->kind == PK_COP ? 5.0f : 7.0f) * diff_enemy_damage();
            int fl = p->kind == PK_COP ? HIT_STUN : (p->kind == PK_BOSS ? HIT_KNOCK : 0);
            player_hurt(dmg, p->pos, fl);
            audio_sfx(p->weapon == W_BATON ? SFX_ZAP : SFX_PUNCH, 0.8f, 0);
        }
    }
}

static void guard_vision(Ped* p, float dt)
{
    if (g.pl.state == PL_FOOT) {
        float range = sky_is_night() ? 9.0f : 13.0f;
        float d = dist2d(p->pos, g.pl.pos);
        float a = fabsf(wrap_pi(yaw_to(p->pos, g.pl.pos) - p->yaw));
        bool sees = d < range && a < 0.95f &&
                    city_ray_frac(v3(p->pos.x, 1.5f, p->pos.z), v3(g.pl.pos.x, g.pl.pos.y + 1.2f, g.pl.pos.z)) >= 1.0f;
        if (d < 2.0f) sees = true;   // bumped into them
        if (sees) p->alert += dt * (1.6f - d / range) * (0.8f + 0.2f * g.difficulty);
        else p->alert = maxf(0, p->alert - dt * 0.4f);
        if (p->alert >= 1.0f) { p->alert = 1.0f; p->hostile = true; s_spotted = true; audio_sfx(SFX_FAIL, 0.6f, 0); }
    }
}

static void guard_ai(Ped* p, float dt)
{
    if (p->hostile) { hostile_ai(p, dt); return; }
    V3 goal = p->leg ? p->patrolB : p->patrolA;
    steer_toward(p, goal, 1.5f, dt);
    if (dist2d(p->pos, goal) < 0.6f) { p->leg ^= 1; p->state = PS_IDLE; p->t = 1.5f; }
    guard_vision(p, dt);
}

static void runner_ai(Ped* p, float dt)
{
    if (!p->route || p->routeLen <= 0) { p->state = PS_COWER; return; }
    p->t -= dt;
    if (p->t < -7.0f) p->t = 1.1f;          // every ~7 s: stop to catch a breath
    if (p->t > 0) { p->vel.x = p->vel.z = 0; p->yaw = approach_angle(p->yaw, yaw_to(p->pos, g.pl.pos), 4 * dt); return; }
    V3 t = v3(p->route[p->routeIdx * 2], 0, p->route[p->routeIdx * 2 + 1]);
    steer_toward(p, t, 5.6f * p->speedMul, dt);
    if (dist2d(p->pos, t) < 1.2f) {
        p->routeIdx++;
        if (p->routeIdx >= p->routeLen) p->routeIdx = 0;
    }
}

static void update_ped(Ped* p, int i, float dt)
{
    if (p->flash > 0) p->flash -= dt;
    if (p->net > 0) p->net -= dt;
    if (p->stun > 0) {
        p->stun -= dt;
        if (fmodf(p->stun, 0.5f) < dt) particles_spawn(P_STAR, v3(p->pos.x, p->pos.y + 1.9f, p->pos.z), 1);
    }
    bool frozen = p->net > 0 || p->stun > 0;
    bool grounded = true;
    switch (p->state) {
        case PS_KNOCK:
            grounded = false;
            p->t += dt;
            if (p->pos.y <= city_ground_y(p->pos.x, p->pos.z) + 0.01f && p->t > 0.15f) {
                p->vel = v3(0, 0, 0);
                if (p->hp <= 0) { p->state = PS_KO; p->t = 0; particles_spawn(P_STAR, v3(p->pos.x, p->pos.y + 0.5f, p->pos.z), 6); }
                else { p->state = PS_DOWN; p->t = rng_range(&g.rng, 1.3f, 2.2f); }
            } else {
                p->vel.x *= 0.98f;
                p->vel.z *= 0.98f;
            }
            break;
        case PS_DOWN:
            p->vel = v3(0, 0, 0);
            p->t -= dt;
            if (fmodf(p->t, 0.6f) < dt) particles_spawn(P_STAR, v3(p->pos.x, p->pos.y + 0.6f, p->pos.z), 1);
            if (p->t <= 0) { p->state = PS_GETUP; p->t = 0.5f; }
            break;
        case PS_GETUP:
            p->t -= dt;
            if (p->t <= 0) {
                if (p->hostile || p->kind == PK_COP) p->state = PS_CHASE;
                else if (p->kind == PK_RUNNER) p->state = PS_COWER, p->t = 30.0f;
                else { p->state = PS_FLEE; p->t = 5.0f; p->goal = v3_madd(p->pos, v3_norm(v3_sub(p->pos, g.pl.pos)), 25.0f); }
            }
            break;
        case PS_KO:
            p->vel = v3(0, 0, 0);
            p->t += dt;
            if (p->t > 3.0f) p->fade += dt;
            if (p->fade > 1.5f && !p->mission) p->active = false;
            break;
        default:
            if (frozen) { p->vel.x = p->vel.z = 0; break; }
            switch (p->kind) {
                case PK_CIV:
                    if (p->state != PS_FLEE && p->state != PS_COWER && react_to_threats(p)) break;
                    if (p->state == PS_FLEE) {
                        steer_toward(p, p->goal, 4.6f * p->speedMul, dt);
                        p->t -= dt;
                        if (p->t <= 0 || dist2d(p->pos, p->goal) < 1.0f) { p->state = PS_WALK; snap_to_sidewalk(p); }
                    } else if (p->state == PS_COWER) {
                        p->vel.x = p->vel.z = 0;
                        p->t -= dt;
                        if (p->t <= 0) { p->state = PS_WALK; snap_to_sidewalk(p); }
                    } else if (p->state == PS_IDLE) {
                        p->vel.x = p->vel.z = 0;
                        p->t -= dt;
                        if (p->t <= 0) p->state = PS_WALK;
                    } else civ_walk(p, dt);
                    break;
                case PK_COP:
                case PK_SWAT:
                    if (wanted_stars() == 0 && !p->mission) {
                        if (p->state != PS_WALK) { p->state = PS_WALK; p->bx = -1; }
                        civ_walk(p, dt);
                    } else hostile_ai(p, dt);
                    break;
                case PK_THUG:
                case PK_BOSS:
                    if (p->hostile) hostile_ai(p, dt);
                    else { p->vel.x = p->vel.z = 0; p->yaw = approach_angle(p->yaw, yaw_to(p->pos, g.pl.pos), 3 * dt); }
                    break;
                case PK_GUARD:
                    if (p->state == PS_IDLE && !p->hostile) {
                        p->vel.x = p->vel.z = 0;
                        p->t -= dt;
                        // look around while idle
                        p->yaw += sinf(g.time * 1.3f + i) * dt * 0.8f;
                        if (p->t <= 0) p->state = PS_PATROL;
                        guard_vision(p, dt);   // still watching while standing
                    } else guard_ai(p, dt);
                    break;
                case PK_RUNNER:
                    if (p->state == PS_COWER) { p->vel.x = p->vel.z = 0; break; }
                    runner_ai(p, dt);
                    break;
                case PK_CONTACT:
                    p->vel.x = p->vel.z = 0;
                    p->yaw = approach_angle(p->yaw, yaw_to(p->pos, g.pl.pos), 3 * dt);
                    break;
            }
            break;
    }
    integrate(p, dt, grounded);
    // gentle separation from the player
    if (g.pl.state == PL_FOOT && p->state != PS_KO && p->state != PS_KNOCK) {
        float dx = p->pos.x - g.pl.pos.x, dz = p->pos.z - g.pl.pos.z;
        float d2 = dx * dx + dz * dz, rr = 0.7f * p->scale;
        if (d2 < rr * rr && d2 > 1e-5f) {
            float dd = sqrtf(d2);
            p->pos.x += dx / dd * (rr - dd) * 0.5f;
            p->pos.z += dz / dd * (rr - dd) * 0.5f;
        }
    }
}

// smooth every pose input so people ease between poses instead of snapping
static void ped_anim(Ped* p, float dt)
{
    float spd = len2d(p->vel.x, p->vel.z);
    bool down = p->state == PS_KNOCK || p->state == PS_DOWN || p->state == PS_KO;
    p->aIdle += dt;
    p->aWalk = lerpf(p->aWalk, down ? 0.0f : clampf(spd / 2.3f, 0, 1.5f), smooth_k(8.0f, dt));
    p->aRun = lerpf(p->aRun, spd > 3.6f ? 1.0f : 0.0f, smooth_k(5.0f, dt));
    float yr = wrap_pi(p->yaw - p->aYaw) / maxf(dt, 0.001f);
    p->aYaw = p->yaw;
    p->aRoll = lerpf(p->aRoll, down ? 0.0f : clampf(-yr * spd * 0.02f, -0.25f, 0.25f), smooth_k(6.0f, dt));
    float lean = spd > 3.6f ? 0.15f : spd * 0.02f;
    if (p->kind == PK_BOSS && p->windup > 0) lean = -0.25f;
    if (p->kind == PK_BOSS && p->dash > 0) lean = 0.45f;
    p->aLean = lerpf(p->aLean, lean, smooth_k(7.0f, dt));
    float lie = down ? 1.0f : (p->state == PS_GETUP ? clampf(p->t / 0.5f, 0, 1) : 0.0f);
    p->aLie = lerpf(p->aLie, lie, smooth_k(lie > p->aLie ? 9.0f : 7.0f, dt));
    float punch = 0;
    if (p->state == PS_ATTACK && (p->cd > 0.7f || p->weapon == W_BLASTER)) punch = 1.0f;
    if (p->kind == PK_BOSS && p->dash > 0) punch = 1.0f;
    p->aPunch = lerpf(p->aPunch, punch, smooth_k(punch > p->aPunch ? 22.0f : 8.0f, dt));
    p->aArms = lerpf(p->aArms, p->state == PS_COWER ? 1.0f : 0.0f, smooth_k(8.0f, dt));
}

void peds_update(float dt, float densityMul)
{
    for (int i = 0; i < MAX_PEDS; i++) {
        Ped* p = &g.ped[i];
        if (!p->active) continue;
        update_ped(p, i, dt);
        if (!p->active) continue;
        ped_anim(p, dt);
        float d = dist2d(p->pos, g.pl.pos);
        if (!p->mission && d > 110.0f) p->active = false;
        else if ((p->kind == PK_COP || p->kind == PK_SWAT) && !p->mission && wanted_stars() == 0 && d > 60.0f) p->active = false;
    }
    s_spawnT -= dt;
    if (s_spawnT > 0) return;
    s_spawnT = 0.5f;
    static const float kDensity[D_COUNT] = { 0, 4, 10, 4, 12, 10, 6, 6, 3 };
    int want = (int)(kDensity[clampi(city_district_at(g.pl.pos.x, g.pl.pos.z), 0, D_COUNT - 1)] * densityMul + 0.5f);
    int have = peds_count(PK_CIV);
    int free = 0;
    for (int i = 0; i < MAX_PEDS; i++) if (!g.ped[i].active) free++;
    if (have >= want || free <= 10) return;
    int bx, bz, corner;
    V3 pos = city_random_sidewalk(&g.rng, g.pl.pos, 25.0f, 80.0f, &bx, &bz, &corner);
    if (bx < 0) return;
    if (dist2d(pos, g.pl.pos) < 45.0f && gfx3d_sphere_visible(v3(pos.x, 1, pos.z), 1.0f)) return;
    int i = ped_spawn(PK_CIV, pos, 0);
    if (i < 0) return;
    g.ped[i].bx = (s16)bx;
    g.ped[i].bz = (s16)bz;
    g.ped[i].corner = (u8)((corner + 1) & 3);
    g.ped[i].dir = 1;
}

void peds_draw(void)
{
    const Cam* c = gfx3d_cam();
    for (int i = 0; i < MAX_PEDS; i++) {
        Ped* p = &g.ped[i];
        if (!p->active) continue;
        float d = dist2d(p->pos, c->pos);
        if (d > 85.0f) continue;
        if (!gfx3d_sphere_visible(v3(p->pos.x, p->pos.y + 0.9f, p->pos.z), 1.2f * p->scale)) continue;
        if (p->fade > 0 && fmodf(p->fade, 0.2f) < 0.1f) continue;   // blink out
        PersonPose pose;
        memset(&pose, 0, sizeof pose);
        pose.pos = p->pos;
        pose.yaw = p->yaw;
        pose.scale = p->scale;
        pose.jacket = p->jacket; pose.pants = p->pants; pose.skin = p->skin; pose.hair = p->hair;
        pose.walk = p->anim;
        pose.walkAmt = p->aWalk;
        pose.run = p->aRun;
        pose.lean = p->aLean;
        pose.roll = p->aRoll;
        pose.lie = p->aLie;
        pose.punch = p->aPunch;
        pose.armsUp = p->aArms;
        pose.idle = p->aIdle;
        pose.flash = p->flash > 0;
        pose.lod = d > 28.0f;
        pose.hi = d < 13.0f && dyn_used() < dyn_capacity() * 6 / 10;
        pose.shadow = d < 40.0f;
        pose.held = p->weapon;
        switch (p->kind) {
            case PK_COP:   pose.hat = 1; pose.hatColor = 0x1E2A5A; break;
            case PK_SWAT:  pose.hat = 4; pose.hatColor = 0x202428; break;
            case PK_THUG:  pose.hat = 2; pose.hatColor = 0xC03030; break;
            case PK_GUARD: pose.hat = 2; pose.hatColor = 0x204048; break;
            case PK_BOSS:  pose.hat = p->hatColorTag ? 3 : 2; pose.hatColor = p->hatColorTag ? p->hatColorTag : 0x3A2A20; break;
            default: break;
        }
        draw_person(&pose);
        // net wrap
        if (p->net > 0 && !pose.lod) {
            Mat34 m;
            for (int k = 0; k < 3; k++) {
                mat34_trs(&m, v3(p->pos.x, p->pos.y + 0.3f + k * 0.55f, p->pos.z), g.time + k, 0, 0, v3(0.8f, 0.06f, 0.8f));
                dyn_box(&m, 0xF0F0F0, A_SOLID);
            }
        }
    }
}
