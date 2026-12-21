// wanted.c - see wanted.h
#include "gameplay/wanted.h"
#include "gameplay/vehicle.h"
#include "gameplay/player.h"
#include "ai/peds.h"
#include "ai/traffic.h"
#include "world/city.h"
#include "render/gfx3d.h"
#include "audio/audio.h"
#include "ui/hud.h"
#include <stdlib.h>

static bool  s_seen;
static float s_seenCheck;
static float s_arrest;
static float s_spawnT;
static float s_blockT;

bool  wanted_seen(void) { return s_seen; }
float wanted_arrest_progress(void) { return clampf(s_arrest, 0, 1); }

void wanted_crime(float amount, V3 where)
{
    (void)where;
    if (g.noPolice || amount <= 0) return;
    int before = wanted_stars();
    g.heat = minf(5.0f, g.heat + amount * diff_heat_mul());
    g.unseen = 0;
    g.stats[STAT_CRIMES]++;
    int s = wanted_stars();
    if ((u32)s > g.stats[STAT_MAX_STARS]) g.stats[STAT_MAX_STARS] = (u32)s;
    if (s > before) hud_msg(0xFF6060, s == 1 ? "The cops noticed that!" : "Heat level %d!", s);
}

void wanted_set(int stars)
{
    g.heat = (float)clampi(stars, 0, 5);
    g.unseen = 0;
    if (stars == 0) wanted_clear();
}

void wanted_clear(void)
{
    g.heat = 0;
    g.unseen = 0;
    s_arrest = 0;
    for (int i = 0; i < MAX_VEH; i++) {
        Vehicle* v = &g.veh[i];
        if (!v->active || v->playerIn) continue;
        if (v->ai == AI_POLICE || v->ai == AI_BLOCK) { v->siren = false; traffic_attach(v); }
    }
    audio_siren(false);
}

void wanted_vehicle_swap(void)
{
    if (wanted_stars() > 0 && !s_seen) {
        g.heat = maxf(0.0f, g.heat - 1.0f);
        hud_msg(0x80E0FF, "New ride, new look - heat down a notch.");
        if (g.heat <= 0.05f) wanted_clear();
    }
}

static V3 target_pos(void)
{
    if (g.pl.state == PL_DRIVE && g.pl.veh >= 0) return g.veh[g.pl.veh].pos;
    return g.pl.pos;
}

static bool compute_seen(void)
{
    V3 tp = target_pos();
    V3 eye = v3(tp.x, tp.y + 1.3f, tp.z);
    for (int i = 0; i < MAX_PEDS; i++) {
        Ped* p = &g.ped[i];
        if (!p->active || (p->kind != PK_COP && p->kind != PK_SWAT) || ped_is_down(i)) continue;
        if (dist2d(p->pos, tp) > 32.0f) continue;
        if (city_ray_frac(v3(p->pos.x, p->pos.y + 1.5f, p->pos.z), eye) >= 1.0f) return true;
    }
    for (int i = 0; i < MAX_VEH; i++) {
        Vehicle* v = &g.veh[i];
        if (!v->active || v->wrecked) continue;
        if (v->ai == AI_HELI && dist2d(v->pos, tp) < 90.0f) return true;
        if ((v->ai == AI_POLICE || v->ai == AI_BLOCK) && dist2d(v->pos, tp) < 45.0f &&
            city_ray_frac(v3(v->pos.x, v->pos.y + 1.6f, v->pos.z), eye) >= 1.0f) return true;
    }
    return false;
}

static int count_cops_on_foot(void)
{
    int n = 0;
    for (int i = 0; i < MAX_PEDS; i++) {
        Ped* p = &g.ped[i];
        if (p->active && !p->mission && (p->kind == PK_COP || p->kind == PK_SWAT) && p->state != PS_KO) n++;
    }
    return n;
}

static int count_type_ai(int type, int ai)
{
    int n = 0;
    for (int i = 0; i < MAX_VEH; i++)
        if (g.veh[i].active && !g.veh[i].wrecked && g.veh[i].type == type && g.veh[i].ai == ai) n++;
    return n;
}

static void spawn_roadblock(void)
{
    if (g.pl.state != PL_DRIVE || g.pl.veh < 0) return;
    Vehicle* pv = &g.veh[g.pl.veh];
    if (fabsf(pv->speed) < 8.0f) return;
    V3 f = heading_fwd(pv->yaw);
    int i, j;
    city_nearest_node(v3(pv->pos.x + f.x * 90.0f, 0, pv->pos.z + f.z * 90.0f), &i, &j);
    if (!city_node_ok(i, j)) return;
    V3 n = city_node(i, j);
    if (dist2d(n, pv->pos) < 45.0f) return;
    bool alongX = fabsf(f.x) > fabsf(f.z);
    float yaw = alongX ? 0.0f : PI_F * 0.5f;      // parked across the road
    for (int k = -1; k <= 1; k += 2) {
        V3 p = alongX ? v3(n.x, 0, n.z + k * 2.6f) : v3(n.x + k * 2.6f, 0, n.z);
        int vi = vehicle_spawn(VT_POLICE, p, yaw, AI_BLOCK);
        if (vi >= 0) { g.veh[vi].siren = true; g.veh[vi].hasDriver = false; }
    }
    V3 cp = alongX ? v3(n.x - f.x * 4.0f, 0, n.z + 5.0f) : v3(n.x + 5.0f, 0, n.z - f.z * 4.0f);
    ped_spawn(PK_COP, cp, 0);
    hud_msg(0xFF6060, "Roadblock ahead!");
}

void wanted_update(float dt)
{
    int stars = wanted_stars();
    s_seenCheck -= dt;
    if (s_seenCheck <= 0) { s_seenCheck = 0.25f; s_seen = stars > 0 && compute_seen(); }

    // sirens / rotor audio
    bool siren = false, heli = false;
    for (int i = 0; i < MAX_VEH; i++) {
        Vehicle* v = &g.veh[i];
        if (!v->active || v->wrecked) continue;
        float d = dist2d(v->pos, g.pl.pos);
        if (v->siren && d < 70.0f) siren = true;
        if (v->type == VT_HELI && d < 120.0f) heli = true;
    }
    audio_siren(siren);
    audio_heli(heli);

    if (stars == 0) { s_arrest = 0; return; }

    if (s_seen) g.unseen = 0;
    else g.unseen += dt;
    if (g.unseen > 6.0f) {
        g.heat -= dt * 0.33f;
        if (g.heat <= 0.05f) { wanted_clear(); hud_msg(0x80FF80, "You shook the heat. Phew!"); return; }
    }

    // escalation
    s_spawnT -= dt;
    if (s_spawnT <= 0 && !g.noPolice) {
        s_spawnT = 1.0f;
        static const int kFoot[6] = { 0, 2, 3, 3, 4, 4 };
        static const int kCars[6] = { 0, 0, 1, 2, 3, 3 };
        V3 tp = target_pos();
        if (count_cops_on_foot() < kFoot[stars] && g.pl.state == PL_FOOT) {
            int bx, bz, c;
            V3 p = city_random_sidewalk(&g.rng, tp, 22.0f, 45.0f, &bx, &bz, &c);
            if (bx >= 0) ped_spawn(stars >= 5 && rng_f(&g.rng) < 0.4f ? PK_SWAT : PK_COP, p, yaw_to(p, tp));
        }
        if (count_type_ai(VT_POLICE, AI_POLICE) < kCars[stars]) {
            V3 p; float yaw; int ni, nj, dx, dz;
            if (city_random_lane(&g.rng, tp, 60.0f, 130.0f, &p, &yaw, &ni, &nj, &dx, &dz)) {
                int vi = vehicle_spawn(VT_POLICE, p, yaw, AI_POLICE);
                if (vi >= 0) { g.veh[vi].ni = -1; g.veh[vi].speed = 10.0f; }
            }
        }
        if (stars >= 4 && count_type_ai(VT_HELI, AI_HELI) < 1) {
            float a = rng_f(&g.rng) * TAU_F;
            vehicle_spawn(VT_HELI, v3(tp.x + cosf(a) * 90.0f, 45.0f, tp.z + sinf(a) * 90.0f), 0, AI_HELI);
            hud_msg(0xFF6060, "A police helicopter joins the party!");
        }
        if (stars >= 5 && count_type_ai(VT_SWAT, AI_POLICE) < 1) {
            V3 p; float yaw; int ni, nj, dx, dz;
            if (city_random_lane(&g.rng, tp, 70.0f, 140.0f, &p, &yaw, &ni, &nj, &dx, &dz)) {
                int vi = vehicle_spawn(VT_SWAT, p, yaw, AI_POLICE);
                if (vi >= 0) g.veh[vi].ni = -1;
            }
        }
    }
    if (stars >= 3) {
        s_blockT -= dt;
        if (s_blockT <= 0) { s_blockT = 30.0f; spawn_roadblock(); }
    }

    // arrests
    bool closeCop = false;
    for (int i = 0; i < MAX_PEDS; i++) {
        Ped* p = &g.ped[i];
        if (!p->active || (p->kind != PK_COP && p->kind != PK_SWAT) || ped_is_down(i) || p->net > 0 || p->stun > 0) continue;
        if (g.pl.state == PL_FOOT) {
            if (dist2d(p->pos, g.pl.pos) < 1.6f) closeCop = true;
        } else if (g.pl.state == PL_DRIVE && g.pl.veh >= 0) {
            Vehicle* v = &g.veh[g.pl.veh];
            if (dist2d(p->pos, v->pos) < veh_def(v->type)->width * 0.5f + 1.8f && fabsf(v->speed) < 1.5f) closeCop = true;
        }
    }
    float mySpeed = g.pl.state == PL_FOOT ? len2d(g.pl.vel.x, g.pl.vel.z) : 0;
    if (closeCop && (g.pl.state == PL_DRIVE || g.pl.stun > 0 || g.pl.net > 0 || mySpeed < 1.6f)) s_arrest += dt * 0.55f;
    else s_arrest = maxf(0, s_arrest - dt * 0.4f);
    if (s_arrest >= 1.0f && !g.god) { s_arrest = 0; player_nabbed(); }
}

// ------------------------------------------------------------------ police vehicles
void police_car_ai(Vehicle* v, float dt)
{
    int stars = wanted_stars();
    if (stars == 0 || v->wrecked) { if (!v->wrecked) { v->siren = false; traffic_attach(v); } else vehicle_drive(v, 0, 1, 0, true, dt); return; }
    v->siren = true;
    V3 tp = target_pos();
    float d = dist2d(v->pos, tp);
    int vi = (int)(v - g.veh);

    // officers bail out when the suspect is on foot nearby
    if (g.pl.state == PL_FOOT && d < 16.0f) {
        vehicle_drive(v, 0, 1.0f, 0, false, dt);
        if (!v->copsOut && fabsf(v->speed) < 2.0f) {
            v->copsOut = true;
            v->hasDriver = false;
            int n = v->type == VT_SWAT ? 3 : 2;
            for (int k = 0; k < n; k++) {
                V3 door = vehicle_door(v);
                int pi = ped_spawn(v->type == VT_SWAT ? PK_SWAT : PK_COP, v3(door.x + k * 0.8f, 0, door.z), v->yaw);
                if (pi >= 0) g.ped[pi].car = vi;
            }
        }
        return;
    }
    if (v->copsOut) {
        // the crew is out on foot: stay parked unless the suspect drives away
        if (g.pl.state == PL_DRIVE && d > 40.0f) { v->copsOut = false; v->hasDriver = true; }
        else { vehicle_drive(v, 0, 1.0f, 0, false, dt); return; }
    }

    V3 target;
    bool direct = d < 45.0f && city_ray_frac(v3(v->pos.x, 1.2f, v->pos.z), v3(tp.x, 1.2f, tp.z)) >= 1.0f;
    if (direct) {
        V3 lead = v3(0, 0, 0);
        if (g.pl.state == PL_DRIVE && g.pl.veh >= 0) lead = v3_scale(heading_fwd(g.veh[g.pl.veh].yaw), g.veh[g.pl.veh].speed * 0.4f);
        target = v3_add(tp, lead);
    } else {
        // Manhattan pursuit over the road grid
        int ci, cj;
        if (v->ni < 0 || dist2d(v->pos, city_node(v->ni, v->nj)) < 9.0f) {
            city_nearest_node(v->pos, &ci, &cj);
            int pi, pj;
            city_nearest_node(tp, &pi, &pj);
            int di = pi - ci, dj = pj - cj;
            if (di == 0 && dj == 0) { v->ni = (s16)pi; v->nj = (s16)pj; }
            else if (abs(di) >= abs(dj)) { v->ni = (s16)(ci + (di > 0 ? 1 : -1)); v->nj = (s16)cj; }
            else { v->ni = (s16)ci; v->nj = (s16)(cj + (dj > 0 ? 1 : -1)); }
            if (!city_node_ok(v->ni, v->nj)) { v->ni = (s16)ci; v->nj = (s16)cj; }
        }
        target = city_node(v->ni, v->nj);
    }
    float desired = (20.0f + stars * 2.5f) * (0.9f + 0.1f * g.difficulty);
    if (g.pl.state == PL_DRIVE && d < 30.0f) desired = vehicle_top_speed(v);
    vehicle_steer_to(v, target, desired, dt);
}

void heli_ai(Vehicle* v, float dt)
{
    V3 tp = target_pos();
    if (wanted_stars() < 4) {
        V3 away = v3_norm(v3_sub(v->pos, tp));
        v->pos = v3_madd(v->pos, away, 18.0f * dt);
        v->pos.y += 4.0f * dt;
        if (dist2d(v->pos, tp) > 170.0f) v->active = false;
        return;
    }
    float a = g.time * 0.35f + v->gen;
    V3 want = v3(tp.x + cosf(a) * 26.0f, 32.0f, tp.z + sinf(a) * 26.0f);
    v->pos = v3_lerp(v->pos, want, smooth_k(1.2f, dt));
    v->yaw = approach_angle(v->yaw, yaw_to(v->pos, tp), 1.5f * dt);
    v->roll = 0.1f * sinf(g.time * 0.7f);
}
