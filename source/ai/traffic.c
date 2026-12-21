// traffic.c - see traffic.h
#include "ai/traffic.h"
#include "gameplay/vehicle.h"
#include "world/city.h"
#include "render/gfx3d.h"
#include "audio/audio.h"

static float s_spawnT;

int traffic_count(void) { return vehicle_count_ai(AI_TRAFFIC); }

static float gap_ahead(const Vehicle* v, bool* playerBlocking)
{
    V3 f = heading_fwd(v->yaw);
    float gap = 99.0f;
    for (int i = 0; i < MAX_VEH; i++) {
        const Vehicle* o = &g.veh[i];
        if (!o->active || o == v || veh_def(o->type)->air) continue;
        V3 rel = v3_sub(o->pos, v->pos);
        float along = rel.x * f.x + rel.z * f.z;
        if (along <= 0 || along > 22.0f) continue;
        float side = fabsf(rel.x * -f.z + rel.z * f.x);
        if (side > 2.4f) continue;
        float d = along - veh_def(o->type)->length * 0.5f - veh_def(v->type)->length * 0.5f;
        if (d < gap) gap = d;
    }
    *playerBlocking = false;
    if (g.pl.state == PL_FOOT) {
        V3 rel = v3_sub(g.pl.pos, v->pos);
        float along = rel.x * f.x + rel.z * f.z;
        float side = fabsf(rel.x * -f.z + rel.z * f.x);
        if (along > 0 && along < 14.0f && side < 1.8f) {
            float d = along - veh_def(v->type)->length * 0.5f;
            if (d < gap) { gap = d; *playerBlocking = true; }
        }
    }
    // pedestrians crossing in front
    for (int i = 0; i < MAX_PEDS; i++) {
        const Ped* p = &g.ped[i];
        if (!p->active || p->state == PS_KO) continue;
        V3 rel = v3_sub(p->pos, v->pos);
        float along = rel.x * f.x + rel.z * f.z;
        if (along <= 0 || along > 12.0f) continue;
        if (fabsf(rel.x * -f.z + rel.z * f.x) < 1.6f) {
            float d = along - veh_def(v->type)->length * 0.5f;
            if (d < gap) gap = d;
        }
    }
    return gap;
}

void traffic_attach(Vehicle* v)
{
    int i, j;
    city_nearest_node(v->pos, &i, &j);
    // pick the grid direction closest to the current heading
    V3 f = heading_fwd(v->yaw);
    int dx = 0, dz = 0;
    if (fabsf(f.x) > fabsf(f.z)) dx = f.x > 0 ? 1 : -1; else dz = f.z > 0 ? 1 : -1;
    V3 n = city_node(i, j);
    // if the node is behind us, head for the next one
    if ((n.x - v->pos.x) * dx + (n.z - v->pos.z) * dz < 0) { i += dx; j += dz; }
    if (!city_node_ok(i, j)) { i -= dx * 2; j -= dz * 2; dx = -dx; dz = -dz; }
    v->ni = (s16)clampi(i, 0, GRID - 1);
    v->nj = (s16)clampi(j, LAND_Z0, GRID - 1);
    v->dx = (s8)dx;
    v->dz = (s8)dz;
    v->ai = AI_TRAFFIC;
    v->siren = false;
    v->hasDriver = true;
}

static void pick_next(Vehicle* v)
{
    int fx = v->dx, fz = v->dz;
    int rx = -fz, rz = fx;      // right of travel
    int lx = fz, lz = -fx;      // left of travel
    int opts[3][2] = { { fx, fz }, { rx, rz }, { lx, lz } };
    float w[3] = { 0.5f, 0.25f, 0.25f };
    int choice = -1;
    float r = rng_f(&g.rng), acc = 0;
    for (int tries = 0; tries < 2 && choice < 0; tries++) {
        for (int k = 0; k < 3; k++) {
            acc += w[k];
            if ((tries == 1 || r < acc) && city_node_ok(v->ni + opts[k][0], v->nj + opts[k][1])) { choice = k; break; }
        }
    }
    int nx, nz;
    if (choice < 0) { nx = -fx; nz = -fz; }   // dead end: U-turn
    else { nx = opts[choice][0]; nz = opts[choice][1]; }
    v->ni = (s16)(v->ni + nx);
    v->nj = (s16)(v->nj + nz);
    v->dx = (s8)nx;
    v->dz = (s8)nz;
}

void traffic_ai(Vehicle* v, float dt)
{
    if (v->wrecked) { vehicle_drive(v, 0, 1, 0, true, dt); return; }
    if (v->ni < 0) traffic_attach(v);
    const VehDef* d = veh_def(v->type);
    V3 node = city_node(v->ni, v->nj);
    float dirYaw = atan2f((float)v->dx, (float)v->dz);
    V3 right = heading_right(dirYaw);
    V3 stop = v3(node.x - v->dx * 9.0f + right.x * LANE_OFF, 0, node.z - v->dz * 9.0f + right.z * LANE_OFF);
    float along = (stop.x - v->pos.x) * v->dx + (stop.z - v->pos.z) * v->dz;

    float desired = (v->type == VT_BUS ? 9.0f : 12.0f) + (float)(v->gen % 4);
    int dist = city_district_at(v->pos.x, v->pos.z);
    if (dist == D_DOWNTOWN) desired -= 2.0f;
    if (dist == D_SUBURBS || dist == D_PARK) desired -= 1.5f;

    int axis = v->dx != 0 ? 0 : 1;
    bool green = city_light_green(v->ni, v->nj, axis, g.time);
    if (!green && along > 0.3f && along < 24.0f) desired = minf(desired, (along - 0.3f) * 0.7f);

    bool pb = false;
    float gap = gap_ahead(v, &pb);
    if (gap < 16.0f) desired = minf(desired, maxf(0, (gap - 2.5f) * 0.9f));
    if (pb && v->speed < 1.0f && v->honk <= 0 && dist2d(v->pos, g.pl.pos) < 20.0f) {
        v->honk = 2.5f + rng_f(&g.rng) * 2.0f;
        audio_sfx(SFX_HORN, 0.5f, 0);
    }

    // reached the stop line: cross when green (or when already past it)
    if (along < 1.5f && (green || along < -1.0f)) {
        pick_next(v);
        node = city_node(v->ni, v->nj);
        dirYaw = atan2f((float)v->dx, (float)v->dz);
        right = heading_right(dirYaw);
    }
    // steer toward a point ~10 m ahead on our lane line
    float proj = (v->pos.x - node.x) * v->dx + (v->pos.z - node.z) * v->dz;   // negative before the node
    float ahead = minf(proj + 10.0f, -9.0f);
    V3 target = v3(node.x + v->dx * ahead + right.x * LANE_OFF, 0, node.z + v->dz * ahead + right.z * LANE_OFF);
    if (along < 1.5f && !green && along > -1.0f) target = stop;
    vehicle_steer_to(v, target, desired, dt);
    (void)d;
}

void traffic_update(float dt, float densityMul)
{
    s_spawnT -= dt;
    // despawn far / stuck-forever cars
    for (int i = 0; i < MAX_VEH; i++) {
        Vehicle* v = &g.veh[i];
        if (!v->active || v->playerIn || v->important || v->mission) continue;
        if (v->ai != AI_TRAFFIC && v->ai != AI_NONE && v->ai != AI_PARKED) continue;
        float d = dist2d(v->pos, g.pl.pos);
        if (d > 230.0f || (v->ai == AI_NONE && d > 140.0f)) v->active = false;
    }
    if (s_spawnT > 0) return;
    s_spawnT = 0.4f;

    int district = city_district_at(g.pl.pos.x, g.pl.pos.z);
    static const float kDensity[D_COUNT] = { 0, 6, 8, 6, 14, 12, 7, 4, 8 };
    int want = (int)(kDensity[clampi(district, 0, D_COUNT - 1)] * densityMul + 0.5f);
    int have = traffic_count();
    int free = 0;
    for (int i = 0; i < MAX_VEH; i++) if (!g.veh[i].active) free++;
    if (have >= want || free <= 6) return;

    V3 pos; float yaw; int ni, nj, dx, dz;
    if (!city_random_lane(&g.rng, g.pl.pos, 70.0f, 170.0f, &pos, &yaw, &ni, &nj, &dx, &dz)) return;
    if (gfx3d_sphere_visible(v3(pos.x, 1, pos.z), 3.0f) && dist2d(pos, g.pl.pos) < 110.0f) return;
    // don't spawn on top of another car
    for (int i = 0; i < MAX_VEH; i++) if (g.veh[i].active && dist2d_sq(g.veh[i].pos, pos) < 64.0f) return;

    int type;
    float r = rng_f(&g.rng);
    switch (city_district_at(pos.x, pos.z)) {
        case D_DOWNTOWN: type = r < 0.3f ? VT_TAXI : r < 0.5f ? VT_SEDAN : r < 0.62f ? VT_SPORTS : r < 0.72f ? VT_BUS : r < 0.85f ? VT_COMPACT : VT_VAN; break;
        case D_INDUSTRY: case D_HARBOR: type = r < 0.35f ? VT_PICKUP : r < 0.65f ? VT_VAN : r < 0.85f ? VT_SEDAN : VT_COMPACT; break;
        case D_SUBURBS: case D_PARK: type = r < 0.3f ? VT_COMPACT : r < 0.55f ? VT_SEDAN : r < 0.75f ? VT_PICKUP : r < 0.85f ? VT_MOTO : VT_SPORTS; break;
        default: type = r < 0.25f ? VT_SEDAN : r < 0.45f ? VT_COMPACT : r < 0.6f ? VT_TAXI : r < 0.7f ? VT_MOTO : r < 0.8f ? VT_SPORTS : r < 0.9f ? VT_PICKUP : VT_VAN; break;
    }
    int vi = vehicle_spawn(type, pos, yaw, AI_TRAFFIC);
    if (vi < 0) return;
    Vehicle* v = &g.veh[vi];
    v->ni = (s16)ni; v->nj = (s16)nj; v->dx = (s8)dx; v->dz = (s8)dz;
    v->speed = 8.0f;
}
