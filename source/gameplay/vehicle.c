// vehicle.c - see vehicle.h
#include "gameplay/vehicle.h"
#include "gameplay/player.h"
#include "gameplay/wanted.h"
#include "gameplay/side.h"
#include "ai/traffic.h"
#include "ai/peds.h"
#include "world/city.h"
#include "render/models.h"
#include "render/particles.h"
#include "render/camera.h"
#include "audio/audio.h"
#include "ui/hud.h"
#include <string.h>

static const u32 kPaints[] = { 0xE05050, 0x4A78C8, 0xF0C020, 0x50B070, 0xE8E8E8, 0x303038, 0xA050C0,
                               0xF08030, 0x60C0D0, 0x8A6A50, 0xC8C8D0, 0x2E5E8E };

int vehicle_spawn(int type, V3 pos, float yaw, int ai)
{
    for (int i = 0; i < MAX_VEH; i++) {
        Vehicle* v = &g.veh[i];
        if (v->active) continue;
        u8 gen = v->gen;
        memset(v, 0, sizeof *v);
        v->gen = (u8)(gen + 1);
        v->active = true;
        v->type = (u8)type;
        v->ai = (u8)ai;
        v->pos = pos;
        v->yaw = yaw;
        const VehDef* d = veh_def(type);
        v->health = d->health;
        v->paint = d->fixedPaint ? d->paint : (rng_f(&g.rng) < 0.3f ? d->paint : kPaints[rng_int(&g.rng, (int)(sizeof kPaints / sizeof kPaints[0]))]);
        v->hasDriver = (ai == AI_TRAFFIC || ai == AI_POLICE || ai == AI_ROUTE || ai == AI_RACER || ai == AI_FLEE || ai == AI_HELI);
        v->siren = (ai == AI_POLICE);
        v->groundY = d->water ? -0.45f : city_ground_y(pos.x, pos.z);
        if (!d->air) v->pos.y = v->groundY;
        v->ni = v->nj = -1;
        v->lastHitBy = 0;
        return i;
    }
    return -1;
}

void vehicle_free(int i)
{
    if (i < 0 || i >= MAX_VEH) return;
    Vehicle* v = &g.veh[i];
    if (v->playerIn) return;
    v->active = false;
}

void vehicles_clear(bool keepPlayers)
{
    for (int i = 0; i < MAX_VEH; i++) {
        if (keepPlayers && g.veh[i].playerIn) continue;
        g.veh[i].active = false;
        g.veh[i].playerIn = false;
    }
}

float vehicle_top_speed(const Vehicle* v)
{
    float top = veh_def(v->type)->topSpeed;
    if (v->playerIn) top *= 1.0f + g.pl.skills[SK_DRIVE] * 0.0012f;
    if (v->tuned) top *= 1.08f;
    if (v->ai == AI_POLICE) top *= 0.85f + 0.12f * g.difficulty;
    return top;
}

V3 vehicle_door(const Vehicle* v)
{
    const VehDef* d = veh_def(v->type);
    V3 r = heading_right(v->yaw);
    return v3(v->pos.x - r.x * (d->width * 0.5f + 0.8f), 0, v->pos.z - r.z * (d->width * 0.5f + 0.8f));
}

int vehicle_nearest(V3 p, float maxDist)
{
    int best = -1;
    float bd = maxDist * maxDist;
    for (int i = 0; i < MAX_VEH; i++) {
        Vehicle* v = &g.veh[i];
        if (!v->active || v->wrecked || v->type == VT_HELI) continue;
        float r = veh_def(v->type)->length * 0.5f;
        float d2 = dist2d_sq(p, v->pos) - r * r * 0.5f;
        if (d2 < bd) { bd = d2; best = i; }
    }
    return best;
}

int vehicle_count_ai(int ai)
{
    int n = 0;
    for (int i = 0; i < MAX_VEH; i++) if (g.veh[i].active && g.veh[i].ai == ai && !g.veh[i].wrecked) n++;
    return n;
}

void vehicle_set_route(int i, const float* xz, int n, float speed, int ai, bool loop)
{
    if (i < 0 || i >= MAX_VEH) return;
    Vehicle* v = &g.veh[i];
    v->route = xz;
    v->routeLen = n;
    v->routeIdx = 0;
    v->routeSpeed = speed;
    v->routeLoop = loop;
    v->ai = (u8)ai;
    v->hasDriver = true;
}

void vehicle_damage(int i, float amount, int byPlayer)
{
    Vehicle* v = &g.veh[i];
    if (!v->active || v->wrecked) return;
    if (v->playerIn && g.god) return;
    v->health -= amount;
    if (byPlayer) v->lastHitBy = 1;
    if (v->health <= 0) {
        v->health = 0;
        v->wrecked = true;
        v->wreckT = 0;
        v->siren = false;
        V3 c = v3(v->pos.x, v->pos.y + 1.0f, v->pos.z);
        particles_spawn(P_SMOKE, c, 10);
        particles_spawn(P_STAR, c, 10);
        particles_spawn(P_CONFETTI, c, 12);
        audio_sfx(SFX_CRASH, 1.0f, 0);
        audio_sfx(SFX_POOF, 0.9f, 0);
        game_chaos(v->pos, 25.0f);
        if (dist2d(v->pos, g.pl.pos) < 40) camera_shake(0.8f);
        v->vy = 5.0f;   // cartoon hop
        if (v->playerIn) {
            hud_msg(0xFFB040, "KA-BLOOEY! Your ride is toast.");
            player_exit_vehicle(true);
            player_hurt(15.0f, v->pos, 0);
        } else if (byPlayer && v->ai != AI_NONE) {
            wanted_crime(v->ai == AI_POLICE ? 1.2f : 0.5f, v->pos);
        }
    }
}

// ------------------------------------------------------------------ physics
void vehicle_drive(Vehicle* v, float thr, float brk, float steerIn, bool hb, float dt)
{
    const VehDef* d = veh_def(v->type);
    if (v->wrecked) { thr = 0; brk = 0; steerIn = 0; hb = true; }
    float top = vehicle_top_speed(v);
    // steering: turn in at a steady rate, straighten up faster (feels planted, not twitchy)
    float st = clampf(steerIn, -1, 1);
    bool centering = fabsf(st) < fabsf(v->steer) || st * v->steer < 0;
    float steerRate = (d->twoWheel ? 6.0f : 3.8f) * (centering ? 1.7f : 1.0f);
    v->steer = approachf(v->steer, st, dt * steerRate);
    bool air = !d->water && !d->air && v->pos.y > v->groundY + 0.12f;

    if (!air) {
        float sp = v->speed;
        if (thr > 0) {
            if (sp < -0.5f) sp += d->brake * thr * dt;
            else {
                float f = clampf(sp / top, 0, 1);
                sp += d->accel * thr * (1.0f - f * f) * dt;
            }
        }
        if (brk > 0) {
            if (sp > 0.5f) sp -= d->brake * brk * dt;
            else sp = maxf(sp - d->accel * 0.6f * brk * dt, -top * 0.35f);
        }
        float drag = (thr == 0 && brk == 0) ? 0.35f : 0.08f;
        if (d->water) drag += 0.25f;
        sp -= sp * drag * dt;
        if (hb) sp = approachf(sp, 0, 4.0f * dt);
        if (thr == 0 && brk == 0 && fabsf(sp) < 0.3f) sp = 0;
        v->speed = sp;
    }

    // yaw from steering (turning right decreases yaw)
    float sp = v->speed;
    float steerFactor = clampf(fabsf(sp) / 5.0f, 0, 1) * (1.0f - 0.45f * clampf(fabsf(sp) / top, 0, 1));
    float yawRate = -v->steer * d->turn * steerFactor * (sp >= 0 ? 1.0f : -1.0f);
    if (hb) yawRate *= 1.4f;
    if (air) yawRate *= 0.15f;
    V3 f = heading_fwd(v->yaw), r = heading_right(v->yaw);
    float vx = f.x * v->speed + r.x * v->lateral, vz = f.z * v->speed + r.z * v->lateral;
    v->yaw = wrap_pi(v->yaw + yawRate * dt);
    f = heading_fwd(v->yaw);
    r = heading_right(v->yaw);
    v->speed = vx * f.x + vz * f.z;
    v->lateral = vx * r.x + vz * r.z;
    float grip = d->grip * (hb ? 0.2f : 1.0f) * (d->water ? 1.0f : 1.0f - 0.3f * g.rain);
    if (air) grip *= 0.05f;
    v->lateral *= expf(-grip * dt);
    v->skid = fabsf(v->lateral);

    v->pos.x += (f.x * v->speed + r.x * v->lateral) * dt;
    v->pos.z += (f.z * v->speed + r.z * v->lateral) * dt;

    // body motion on springs, driven by the real accelerations: cars roll out of a turn
    // and dive under braking, bikes lean into the turn; impacts (speed jumps from
    // collisions) jolt the body through the same springs
    float latAcc = sp * yawRate;                                  // + when turning left
    float lonAcc = clampf((v->speed - v->prevSpeed) / maxf(dt, 0.001f), -30.0f, 30.0f);
    v->prevSpeed = v->speed;
    float wantRoll, wantPitch;
    if (d->twoWheel) wantRoll = clampf(-atanf(latAcc / 9.81f), -0.6f, 0.6f);
    else wantRoll = clampf(latAcc * 0.0045f, -0.1f, 0.1f);
    wantPitch = clampf(-lonAcc * 0.0035f, -0.07f, 0.09f);
    if (air) wantPitch = -0.08f;
    if (d->water) wantPitch -= clampf(fabsf(sp) / top, 0, 1) * 0.07f;   // boats lift their bow
    float kR = d->twoWheel ? 70.0f : 95.0f, cR = d->twoWheel ? 15.0f : 9.0f;
    v->rollVel += ((wantRoll - v->roll) * kR - v->rollVel * cR) * dt;
    v->roll += v->rollVel * dt;
    v->pitchVel += ((wantPitch - v->pitch) * 110.0f - v->pitchVel * 10.0f) * dt;
    v->pitch += v->pitchVel * dt;
    v->roll = clampf(v->roll, -0.7f, 0.7f);
    v->pitch = clampf(v->pitch, -0.3f, 0.3f);

    // suspension spring
    v->bounceVel += (-60.0f * v->bounce - 7.0f * v->bounceVel) * dt;
    v->bounce += v->bounceVel * dt;
    v->bounce = clampf(v->bounce, -0.25f, 0.25f);
}

static void ground(Vehicle* v, int vi, float dt)
{
    const VehDef* d = veh_def(v->type);
    if (d->air) return;
    if (d->water) {
        v->pos.y = -0.45f + 0.07f * sinf(g.time * 2.2f + v->pos.x * 0.25f);
        v->groundY = v->pos.y;
        v->pitch += 0.02f * sinf(g.time * 3.0f + v->pos.z * 0.2f) * clampf(fabsf(v->speed) / 10.0f, 0, 1);
        return;
    }
    float prevGround = v->groundY;
    float gy = city_ground_y(v->pos.x, v->pos.z);
    bool wasOnGround = v->pos.y <= prevGround + 0.06f;
    v->groundY = gy;
    if (wasOnGround) {
        if (gy >= prevGround - 0.02f) {
            v->vy = maxf(0, (gy - v->pos.y) / dt);
            v->pos.y = gy;
            v->airT = 0;
        } else {
            // the ground fell away (end of a ramp): keep our upward speed and fly
            v->pos.y += v->vy * dt;
            if (v->playerIn && city_ramp_at(v->pos.x - heading_fwd(v->yaw).x * 3, v->pos.z - heading_fwd(v->yaw).z * 3) >= 0)
                side_jump_takeoff(city_ramp_at(v->pos.x - heading_fwd(v->yaw).x * 3, v->pos.z - heading_fwd(v->yaw).z * 3), v->pos);
        }
    } else {
        v->vy -= 18.0f * dt;
        v->pos.y += v->vy * dt;
        v->airT += dt;
        if (v->pos.y <= gy) {
            float impact = -v->vy;
            v->pos.y = gy;
            v->vy = 0;
            v->bounceVel -= impact * 0.25f;
            if (impact > 7.0f) vehicle_damage(vi, (impact - 7.0f) * 15.0f, 0);
            if (v->playerIn) {
                if (impact > 4) camera_shake(0.3f);
                side_jump_land(v->pos, v->airT);
                particles_spawn(P_DUST, v->pos, 6);
            }
            v->airT = 0;
        }
    }
    // fell into the water (pier end, etc.)
    if (city_in_water(v->pos.x, v->pos.z) && v->pos.y < 0.3f && !v->wrecked) {
        particles_spawn(P_SPLASH, v->pos, 20);
        audio_sfx(SFX_SPLASH, 1.0f, 0);
        if (v->playerIn) {
            player_exit_vehicle(true);
            player_rescue_from_water();
        }
        v->health = 0;
        v->wrecked = true;
        v->active = false;
    }
}

static void collide_static(Vehicle* v, int vi)
{
    const VehDef* d = veh_def(v->type);
    if (d->air) return;
    V3 f = heading_fwd(v->yaw);
    float rr = d->twoWheel ? 0.45f : d->width * 0.5f;
    float off = d->length * 0.5f - rr;
    if (off < 0) off = 0;
    float vx = f.x * v->speed + heading_right(v->yaw).x * v->lateral;
    float vz = f.z * v->speed + heading_right(v->yaw).z * v->lateral;
    for (int k = -1; k <= 1; k += 2) {
        float cx = v->pos.x + f.x * off * k, cz = v->pos.z + f.z * off * k;
        if (d->water) {
            if (!city_in_water(cx, cz)) {
                // ran aground: push back
                v->pos.x -= vx * 0.05f;
                v->pos.z -= vz * 0.05f;
                v->speed *= -0.2f;
                v->lateral = 0;
                return;
            }
            continue;
        }
        float ox = cx, oz = cz;
        V3 n;
        if (city_collide(&cx, &cz, rr, v->pos.y + 0.3f, &n)) {
            v->pos.x += cx - ox;
            v->pos.z += cz - oz;
            float into = -(vx * n.x + vz * n.z);
            if (into > 0) {
                vx += n.x * into * 1.3f;
                vz += n.z * into * 1.3f;
                V3 r = heading_right(v->yaw);
                v->speed = vx * f.x + vz * f.z;
                v->lateral = vx * r.x + vz * r.z;
                if (into > 4.0f) {
                    vehicle_damage(vi, (into - 4.0f) * 14.0f, 0);
                    particles_spawn(P_SPARK, v3(cx - n.x * rr, v->pos.y + 0.6f, cz - n.z * rr), 6);
                    v->bounceVel += 0.8f;
                    if (v->playerIn) { camera_shake(clampf(into * 0.05f, 0.1f, 0.6f)); audio_sfx(SFX_CRASH, clampf(into / 15.0f, 0.3f, 1.0f), 0); }
                    if (into > 8.0f) game_chaos(v->pos, 18.0f);
                }
            }
        }
    }
}

static void collide_vehicles(void)
{
    for (int i = 0; i < MAX_VEH; i++) {
        Vehicle* a = &g.veh[i];
        if (!a->active || veh_def(a->type)->air) continue;
        const VehDef* da = veh_def(a->type);
        for (int j = i + 1; j < MAX_VEH; j++) {
            Vehicle* b = &g.veh[j];
            if (!b->active || veh_def(b->type)->air) continue;
            const VehDef* db = veh_def(b->type);
            if (da->water != db->water) continue;
            float reach = (da->length + db->length) * 0.5f;
            if (dist2d_sq(a->pos, b->pos) > reach * reach) continue;
            if (fabsf(a->pos.y - b->pos.y) > 1.5f) continue;
            // two circles per vehicle
            V3 fa = heading_fwd(a->yaw), fb = heading_fwd(b->yaw);
            float ra = da->width * 0.55f, rb = db->width * 0.55f;
            float oa = maxf(0, da->length * 0.5f - ra), ob = maxf(0, db->length * 0.5f - rb);
            for (int ka = -1; ka <= 1; ka += 2) {
                for (int kb = -1; kb <= 1; kb += 2) {
                    V3 pa = v3(a->pos.x + fa.x * oa * ka, 0, a->pos.z + fa.z * oa * ka);
                    V3 pb = v3(b->pos.x + fb.x * ob * kb, 0, b->pos.z + fb.z * ob * kb);
                    float dx = pb.x - pa.x, dz = pb.z - pa.z;
                    float d2 = dx * dx + dz * dz, rsum = ra + rb;
                    if (d2 >= rsum * rsum || d2 < 1e-6f) continue;
                    float dd = sqrtf(d2);
                    float nx = dx / dd, nz = dz / dd, pen = rsum - dd;
                    float wa = db->mass / (da->mass + db->mass), wb = 1.0f - wa;
                    a->pos.x -= nx * pen * wa; a->pos.z -= nz * pen * wa;
                    b->pos.x += nx * pen * wb; b->pos.z += nz * pen * wb;
                    // relative velocity along the normal
                    V3 ra3 = heading_right(a->yaw), rb3 = heading_right(b->yaw);
                    float avx = fa.x * a->speed + ra3.x * a->lateral, avz = fa.z * a->speed + ra3.z * a->lateral;
                    float bvx = fb.x * b->speed + rb3.x * b->lateral, bvz = fb.z * b->speed + rb3.z * b->lateral;
                    float rel = (avx - bvx) * nx + (avz - bvz) * nz;
                    if (rel > 0) {
                        float imp = rel * 1.2f;
                        avx -= nx * imp * wa; avz -= nz * imp * wa;
                        bvx += nx * imp * wb; bvz += nz * imp * wb;
                        a->speed = avx * fa.x + avz * fa.z; a->lateral = avx * ra3.x + avz * ra3.z;
                        b->speed = bvx * fb.x + bvz * fb.z; b->lateral = bvx * rb3.x + bvz * rb3.z;
                        if (rel > 3.5f) {
                            float dmg = (rel - 3.5f) * 12.0f;
                            vehicle_damage(i, dmg * wa * 2.0f, b->playerIn);
                            vehicle_damage(j, dmg * wb * 2.0f, a->playerIn);
                            V3 c = v3((pa.x + pb.x) * 0.5f, a->pos.y + 0.7f, (pa.z + pb.z) * 0.5f);
                            particles_spawn(P_SPARK, c, 8);
                            if (a->playerIn || b->playerIn) {
                                audio_sfx(SFX_CRASH, clampf(rel / 15.0f, 0.3f, 1.0f), 0);
                                camera_shake(clampf(rel * 0.04f, 0.1f, 0.7f));
                                Vehicle* other = a->playerIn ? b : a;
                                if (other->ai == AI_POLICE) wanted_crime(0.5f, c);
                                else if (other->ai == AI_TRAFFIC && rel > 7.0f) wanted_crime(0.15f, c);
                            }
                            a->bounceVel += 0.6f; b->bounceVel += 0.6f;
                        }
                    }
                }
            }
        }
    }
}

static void hit_people(Vehicle* v, int vi)
{
    float sp = fabsf(v->speed);
    if (sp < 2.5f || veh_def(v->type)->air || veh_def(v->type)->water) return;
    const VehDef* d = veh_def(v->type);
    V3 f = heading_fwd(v->yaw);
    for (int i = 0; i < MAX_PEDS; i++) {
        Ped* p = &g.ped[i];
        if (!p->active || p->state == PS_KO || p->state == PS_KNOCK || p->state == PS_DOWN) continue;
        V3 rel = v3_sub(p->pos, v->pos);
        float along = rel.x * f.x + rel.z * f.z;
        float side = fabsf(rel.x * -f.z + rel.z * f.x);
        if (fabsf(along) > d->length * 0.5f + 0.4f || side > d->width * 0.5f + 0.4f) continue;
        V3 fly = v3(f.x * v->speed * 0.6f, 3.0f + sp * 0.15f, f.z * v->speed * 0.6f);
        ped_hit(i, sp * 3.0f, v->pos, HIT_KNOCK | HIT_BIG | (v->playerIn ? HIT_BYPLAYER : 0), fly);
        if (v->playerIn) {
            wanted_crime(p->kind == PK_COP ? 1.0f : 0.5f, p->pos);
            camera_shake(0.25f);
        }
        v->speed *= 0.92f;
    }
    // the player on foot
    if (g.pl.state == PL_FOOT && !v->playerIn && g.pl.invuln <= 0) {
        V3 rel = v3_sub(g.pl.pos, v->pos);
        float along = rel.x * f.x + rel.z * f.z;
        float side = fabsf(rel.x * -f.z + rel.z * f.x);
        if (fabsf(along) < d->length * 0.5f + 0.4f && side < d->width * 0.5f + 0.4f && g.pl.pos.y < v->pos.y + 1.5f) {
            player_hurt(sp * 2.0f, v->pos, HIT_KNOCK);
            g.pl.vel = v3(f.x * v->speed * 0.5f, 4.0f, f.z * v->speed * 0.5f);
            v->speed *= 0.8f;
            (void)vi;
        }
    }
}

void vehicle_steer_to(Vehicle* v, V3 target, float desired, float dt)
{
    float want = yaw_to(v->pos, target);
    float diff = wrap_pi(want - v->yaw);
    float steer = clampf(-diff * 2.2f, -1, 1);
    float dist = dist2d(v->pos, target);
    float ds = desired * (1.0f - clampf(fabsf(diff) / 1.4f, 0, 0.65f));
    float thr = 0, brk = 0;
    if (v->unstick > 0) {
        v->unstick -= dt;
        vehicle_drive(v, 0, 1.0f, -steer, false, dt);
        return;
    }
    if (fabsf(diff) > 2.3f && dist < 14.0f) {
        brk = 1.0f; steer = -steer;           // target behind: back up while turning
    } else if (v->speed < ds - 0.5f) thr = clampf((ds - v->speed) * 0.5f, 0.35f, 1.0f);
    else if (v->speed > ds + 1.0f) brk = clampf((v->speed - ds) * 0.25f, 0.15f, 1.0f);
    if (ds < 0.3f && v->speed < 1.0f) { thr = 0; brk = 0.5f; }
    vehicle_drive(v, thr, brk, steer, false, dt);
    if (thr > 0.3f && fabsf(v->speed) < 0.8f) v->stuck += dt;
    else v->stuck = maxf(0, v->stuck - dt);
    if (v->stuck > 1.6f) { v->stuck = 0; v->unstick = 1.1f; }
}

static void route_ai(Vehicle* v, float dt)
{
    if (!v->route || v->routeLen <= 0) { vehicle_drive(v, 0, 1, 0, false, dt); return; }
    V3 t = v3(v->route[v->routeIdx * 2], 0, v->route[v->routeIdx * 2 + 1]);
    float speed = v->routeSpeed;
    if (v->ai == AI_RACER) {
        // rubber band: faster when behind the player, slower when far ahead
        float pd = dist2d(v->pos, g.pl.pos);
        bool ahead = (v->checkpoint > side_race_player_cp()) ||
                     (v->checkpoint == side_race_player_cp() && dist2d(v->pos, t) < dist2d(g.pl.pos, t));
        speed *= ahead ? clampf(1.05f - pd / 250.0f, 0.75f, 1.05f) : clampf(1.0f + pd / 200.0f, 1.0f, 1.3f);
    }
    if (v->ai == AI_FLEE && dist2d(v->pos, g.pl.pos) < 25.0f) speed *= 1.15f;
    vehicle_steer_to(v, t, speed, dt);
    if (dist2d(v->pos, t) < (v->ai == AI_RACER ? 9.0f : 7.0f)) {
        v->routeIdx++;
        v->checkpoint++;
        if (v->routeIdx >= v->routeLen) {
            if (v->routeLoop) v->routeIdx = 0;
            else { v->routeIdx = v->routeLen - 1; v->routeSpeed = 0; }
        }
    }
}

void vehicles_update(float dt)
{
    for (int i = 0; i < MAX_VEH; i++) {
        Vehicle* v = &g.veh[i];
        if (!v->active) continue;
        v->t += dt;
        v->sirenT += dt;
        if (v->honk > 0) v->honk -= dt;
        if (!v->playerIn) {
            switch (v->ai) {
                case AI_TRAFFIC: traffic_ai(v, dt); break;
                case AI_POLICE:  police_car_ai(v, dt); break;
                case AI_HELI:    heli_ai(v, dt); break;
                case AI_ROUTE: case AI_RACER: case AI_FLEE: route_ai(v, dt); break;
                default:         vehicle_drive(v, 0, v->ai == AI_NONE ? 0.25f : 1.0f, 0, false, dt); break;
            }
        }
        if (!veh_def(v->type)->air) {
            collide_static(v, i);
            ground(v, i, dt);
            if (!v->active) continue;
            hit_people(v, i);
        }
        // smoke when badly damaged
        const VehDef* d = veh_def(v->type);
        if (!v->wrecked && v->health < d->health * 0.35f) {
            v->smoke -= dt;
            if (v->smoke <= 0) {
                v->smoke = 0.25f;
                V3 f = heading_fwd(v->yaw);
                particles_spawn(P_SMOKE, v3(v->pos.x + f.x * d->length * 0.35f, v->pos.y + d->height * 0.8f, v->pos.z + f.z * d->length * 0.35f), 1);
            }
        }
        if (v->wrecked) {
            v->wreckT += dt;
            if (fmodf(v->wreckT, 0.6f) < dt) particles_spawn(P_SMOKE, v3(v->pos.x, v->pos.y + 1.2f, v->pos.z), 1);
            if (v->wreckT > 25.0f && !v->important && dist2d(v->pos, g.pl.pos) > 30.0f) v->active = false;
        }
        // skid dust / boat wake
        if (v->skid > 4.0f && dist2d_sq(v->pos, g.pl.pos) < 60 * 60 && fmodf(v->t, 0.1f) < dt)
            particles_spawn(d->water ? P_WAKE : P_DUST, v->pos, 1);
        if (d->water && fabsf(v->speed) > 3.0f && fmodf(v->t, 0.08f) < dt) {
            V3 f = heading_fwd(v->yaw);
            particles_burst(P_WAKE, v3(v->pos.x - f.x * d->length * 0.5f, -0.5f, v->pos.z - f.z * d->length * 0.5f), v3(0, 0, 0), 1, 0.3f);
        }
    }
    collide_vehicles();
}

void vehicles_draw(void)
{
    const Cam* c = gfx3d_cam();
    // the player's ride first (a full dynamic buffer drops the last things drawn), then the rest
    for (int pass = 0; pass < 2; pass++) {
        for (int i = 0; i < MAX_VEH; i++) {
            Vehicle* v = &g.veh[i];
            if (!v->active || v->playerIn != (pass == 0)) continue;
            const VehDef* d = veh_def(v->type);
            float dist = dist2d(v->pos, c->pos);
            if (dist > c->farZ) continue;
            if (!gfx3d_sphere_visible(v3(v->pos.x, v->pos.y + d->height * 0.5f, v->pos.z), d->length * 0.6f + 1.0f)) continue;
            draw_vehicle(v, dist > 70.0f);
        }
    }
}
