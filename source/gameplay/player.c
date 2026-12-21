// player.c - see player.h
#include "gameplay/player.h"
#include "gameplay/vehicle.h"
#include "gameplay/combat.h"
#include "gameplay/wanted.h"
#include "ai/peds.h"
#include "world/city.h"
#include "render/camera.h"
#include "render/models.h"
#include "render/particles.h"
#include "engine/input.h"
#include "engine/config.h"
#include "audio/audio.h"
#include "ui/hud.h"
#include <string.h>

#define JUMP_TAP 0.20f

// smoothed pose inputs for the player's rig (see draw_person)
typedef struct {
    float walkAmt, run, lean, roll, punch, land, air, lie, arms, idle;
    float prevSpd, prevYaw, fallV, attackPrev;
    int   punchArm;
    bool  wasGround;
} PlayerAnim;
static PlayerAnim s_pa;

// eased turn toward an angle, never faster than maxRate rad/s
static float turn_toward(float a, float target, float rate, float maxRate, float dt)
{
    float d = wrap_pi(target - a);
    float step = d * smooth_k(rate, dt);
    float lim = maxRate * dt;
    if (step > lim) step = lim;
    if (step < -lim) step = -lim;
    return wrap_pi(a + step);
}

void player_reset(V3 pos, float yaw)
{
    Player* p = &g.pl;
    if (p->state == PL_DRIVE && p->veh >= 0 && p->veh < MAX_VEH) g.veh[p->veh].playerIn = false;
    p->pos = pos;
    p->pos.y = city_ground_y(pos.x, pos.z);
    p->vel = v3(0, 0, 0);
    p->yaw = yaw;
    p->state = PL_FOOT;
    p->veh = -1;
    p->maxHp = 100.0f;
    p->hp = p->maxHp;
    p->maxStamina = 100.0f + p->skills[SK_STAMINA];
    p->stamina = p->maxStamina;
    p->lock = -1;
    p->attackCD = p->attackT = p->attackBuf = p->rollT = p->invuln = p->stun = p->net = p->koT = 0;
    p->aiming = false;
    p->sprintLatched = false;
    p->lastSafe = p->pos;
    p->onGround = true;
    memset(&s_pa, 0, sizeof s_pa);
    s_pa.prevYaw = yaw;
    s_pa.wasGround = true;
    audio_engine(false, 0);
    camera_reset();
}

int player_vehicle(void) { return g.pl.state == PL_DRIVE ? g.pl.veh : -1; }

bool player_driving_type(int type)
{
    return g.pl.state == PL_DRIVE && g.pl.veh >= 0 && g.veh[g.pl.veh].type == type;
}

void player_give_weapon(int w, int ammo)
{
    Player* p = &g.pl;
    p->owned |= (u8)(1u << w);
    p->ammo[w] = (s16)clampi(p->ammo[w] + ammo, 0, 999);
    p->weapon = w;
}

void player_heal(float amount) { g.pl.hp = minf(g.pl.maxHp, g.pl.hp + amount); }

void player_hurt(float dmg, V3 from, int flags)
{
    Player* p = &g.pl;
    if (p->state == PL_KO || p->state == PL_NABBED) return;
    if (p->state == PL_DRIVE) {
        if (p->veh >= 0) vehicle_damage(p->veh, dmg * 3.0f, 0);
        return;
    }
    if (p->invuln > 0 || g.god) return;
    p->hp -= dmg;
    p->flash = 0.15f;
    p->regenT = 0;
    camera_shake(clampf(dmg * 0.03f, 0.08f, 0.5f));
    particles_spawn(P_STAR, v3(p->pos.x, p->pos.y + 1.7f, p->pos.z), 3);
    if (flags & 4) p->stun = 0.6f;          // HIT_STUN
    if (flags & 8) p->net = 2.0f;           // HIT_NET
    if (flags & 1) {                         // HIT_KNOCK
        V3 away = v3_norm(v3_sub(p->pos, from));
        float k = (flags & 2) ? 9.0f : 5.0f;
        p->vel = v3(away.x * k, 4.0f, away.z * k);
        p->onGround = false;
        p->stun = maxf(p->stun, 0.5f);
    }
    if (p->hp <= 0) {
        p->hp = 0;
        p->state = PL_KO;
        p->koT = 0;
        p->aiming = false;
        audio_sfx(SFX_POOF, 1.0f, 0);
        particles_spawn(P_STAR, v3(p->pos.x, p->pos.y + 1.0f, p->pos.z), 10);
    }
}

void player_nabbed(void)
{
    Player* p = &g.pl;
    if (p->state == PL_DRIVE) player_exit_vehicle(false);
    p->state = PL_NABBED;
    p->koT = 0;
    p->aiming = false;
    g.stats[STAT_NABBED]++;
}

void player_rescue_from_water(void)
{
    Player* p = &g.pl;
    particles_spawn(P_SPLASH, p->pos, 16);
    audio_sfx(SFX_SPLASH, 1.0f, 0);
    p->pos = p->lastSafe;
    p->pos.y = 0;
    p->vel = v3(0, 0, 0);
    if (!g.god) p->hp = maxf(1.0f, p->hp - 5.0f);
    hud_msg(0x80C0FF, "Splash! You scramble back ashore.");
}

void player_enter_vehicle(int vi)
{
    Player* p = &g.pl;
    Vehicle* v = &g.veh[vi];
    if (v->locked) { hud_msg(0xFFB060, "It's locked."); return; }
    if (v->hasDriver && v->ai != AI_NONE && v->ai != AI_PARKED && v->ai != AI_BLOCK) {
        ped_eject_driver(v);
        wanted_crime((v->type == VT_POLICE || v->type == VT_SWAT) ? 1.5f : 0.6f, v->pos);
        g.stats[STAT_CARS_TAKEN]++;
        hud_msg(0xFFD060, "Borrowed a %s %s!", veh_def(v->type)->brand, veh_def(v->type)->model);
    } else if (v->type == VT_POLICE || v->type == VT_SWAT) {
        wanted_crime(1.0f, v->pos);
    }
    wanted_vehicle_swap();
    v->ai = AI_NONE;
    v->hasDriver = false;
    v->playerIn = true;
    v->siren = false;
    p->state = PL_DRIVE;
    p->veh = vi;
    p->aiming = false;
    p->lock = -1;
    audio_sfx(SFX_DOOR, 0.9f, 0);
    hud_radio_popup();
}

void player_exit_vehicle(bool bail)
{
    Player* p = &g.pl;
    if (p->state != PL_DRIVE || p->veh < 0) return;
    Vehicle* v = &g.veh[p->veh];
    const VehDef* d = veh_def(v->type);
    V3 door = vehicle_door(v);
    if (d->water) {
        V3 pier = city_poi_door(POI_DOCK);
        if (!bail && dist2d(v->pos, pier) > 16.0f) {
            hud_msg(0x80C0FF, "Steer back to the harbor pier to get off.");
            return;
        }
        door = v3(pier.x, 0, pier.z + 4.0f);
    }
    float sp = fabsf(v->speed);
    v->playerIn = false;
    v->ai = AI_NONE;
    p->state = PL_FOOT;
    p->veh = -1;
    p->pos = v3(door.x, city_ground_y(door.x, door.z), door.z);
    city_collide(&p->pos.x, &p->pos.z, 0.38f, 0, NULL);
    if (city_in_water(p->pos.x, p->pos.z)) p->pos = v3(v->pos.x, 0, v->pos.z);
    p->yaw = v->yaw;
    p->vel = v3(0, 0, 0);
    p->lastSafe = p->pos;
    audio_engine(false, 0);
    audio_sfx(SFX_DOOR, 0.9f, 0);
    if (bail && sp > 6.0f) {
        V3 r = heading_right(v->yaw);
        p->vel = v3(-r.x * 5.0f + heading_fwd(v->yaw).x * sp * 0.4f, 3.0f, -r.z * 5.0f + heading_fwd(v->yaw).z * sp * 0.4f);
        p->rollT = 0.6f;
        p->rollDir = v3_norm(v3(p->vel.x, 0, p->vel.z));
        p->invuln = 0.6f;
        if (!g.god) p->hp = maxf(1.0f, p->hp - 6.0f);
        hud_msg(0xFFD060, "Bailed out!");
    }
}

// ------------------------------------------------------------------ on foot
static int next_weapon(int cur, int dir)
{
    for (int k = 1; k <= W_COUNT; k++) {
        int w = (cur + dir * k + W_COUNT * 4) % W_COUNT;
        if (!(g.pl.owned & (1u << w))) continue;
        if (weapon_def(w)->ranged && g.pl.ammo[w] <= 0) continue;
        return w;
    }
    return cur;
}

static void update_foot(float dt)
{
    Player* p = &g.pl;
    const WeaponDef* w = weapon_def(p->weapon);
    bool stunned = p->stun > 0 || p->net > 0;

    // camera button: tap = recenter, hold = over-the-shoulder aim
    if (act_down(ACT_CAMERA)) p->rHeld = 0;
    if (act_held(ACT_CAMERA)) p->rHeld += dt;
    bool wasAiming = p->aiming;
    p->aiming = act_held(ACT_CAMERA) && p->rHeld > 0.25f && !stunned;
    if (p->aiming && !wasAiming) { p->aimYaw = p->yaw; p->aimPitch = 0; }
    if (act_up(ACT_CAMERA) && p->rHeld < 0.25f) camera_recenter();

    // lock-on: hold to lock, tap again while holding to cycle
    if (act_down(ACT_LOCKON)) {
        int t = ped_find_target(p->pos, p->yaw, 18.0f, p->lock >= 0 ? PI_F : 1.6f);
        if (p->lock >= 0) {
            // cycle: pick the next target that is not the current one
            int best = -1; float bd = 1e9f;
            for (int i = 0; i < MAX_PEDS; i++) {
                if (i == p->lock || !g.ped[i].active || ped_is_ko(i) || g.ped[i].kind == PK_CONTACT) continue;
                float d = dist2d(p->pos, g.ped[i].pos);
                if (d < 18.0f && d < bd) { bd = d; best = i; }
            }
            if (best >= 0) p->lock = best;
        } else p->lock = t;
    }
    if (!act_held(ACT_LOCKON) || (p->lock >= 0 && (!g.ped[p->lock].active || ped_is_ko(p->lock) ||
                                                  dist2d(p->pos, g.ped[p->lock].pos) > 22.0f)))
        p->lock = -1;

    // weapons
    if (act_down(ACT_WEAPON_NEXT)) { p->weapon = next_weapon(p->weapon, 1); audio_sfx(SFX_SELECT, 0.6f, 0); }
    if (act_down(ACT_WEAPON_PREV)) { p->weapon = next_weapon(p->weapon, -1); audio_sfx(SFX_SELECT, 0.6f, 0); }

    // movement intent
    float cy = camera_yaw();
    V3 cf = heading_fwd(cy), cr = heading_right(cy);
    V3 move = v3(cr.x * in.sx + cf.x * in.sy, 0, cr.z * in.sx + cf.z * in.sy);
    float mag = in.smag;

    // B: tap = jump, hold = sprint
    if (act_down(ACT_JUMP_SPRINT)) p->bHeld = 0;
    if (act_held(ACT_JUMP_SPRINT)) p->bHeld += dt;
    if (act_up(ACT_JUMP_SPRINT) && p->bHeld < JUMP_TAP && p->onGround && !stunned && !p->aiming) {
        p->vel.y = 5.4f;
        p->onGround = false;
        audio_sfx(SFX_JUMP, 0.6f, 0);
    }
    bool wantSprint = act_held(ACT_JUMP_SPRINT) && p->bHeld >= JUMP_TAP;
    if (cfg.sprintToggle) {
        if (wantSprint) p->sprintLatched = true;
        if (mag < 0.2f) p->sprintLatched = false;
        wantSprint = p->sprintLatched;
    }
    p->sprinting = wantSprint && p->stamina > 1.0f && mag > 0.2f && !p->aiming;

    // dodge roll
    if (act_down(ACT_DODGE) && p->rollT <= 0 && p->stamina >= 12.0f && p->onGround && !stunned) {
        p->rollT = 0.42f;
        p->invuln = 0.45f;
        p->stamina -= 12.0f;
        p->rollDir = mag > 0.2f ? v3_norm(move) : heading_fwd(p->yaw);
        audio_sfx(SFX_WHOOSH, 0.8f, 0);
    }

    // stamina
    if (p->sprinting) {
        p->stamina -= (20.0f - p->skills[SK_STAMINA] * 0.08f) * dt;
        p->staminaT = 0;
        p->skills[SK_STAMINA] = minf(100, p->skills[SK_STAMINA] + dt * 0.05f);
        p->maxStamina = 100.0f + p->skills[SK_STAMINA];
    } else {
        p->staminaT += dt;
        if (p->staminaT > 0.7f) p->stamina = minf(p->maxStamina, p->stamina + 18.0f * dt);
    }
    if (p->stamina < 0) p->stamina = 0;

    // velocity
    float speed = mag * (p->sprinting ? 7.6f : 5.0f);
    if (p->aiming) speed = mag * 1.8f;
    if (stunned) speed = 0;
    V3 wantVel = v3_scale(v3_norm(move), speed);
    float cur = len2d(p->vel.x, p->vel.z);
    // eased acceleration: quick to respond, no robotic linear ramp; stops a touch faster
    float rate = p->onGround ? (speed > cur + 0.1f ? 14.0f : 16.0f) : 2.2f;
    if (p->rollT > 0) { p->rollT -= dt; wantVel = v3_scale(p->rollDir, 9.0f); rate = 22.0f; }
    float acc = p->onGround ? 40.0f : 8.0f;
    float kx = (wantVel.x - p->vel.x) * smooth_k(rate, dt), kz = (wantVel.z - p->vel.z) * smooth_k(rate, dt);
    float kl = len2d(kx, kz), kmax = acc * 1.4f * dt;
    if (kl > kmax) { kx *= kmax / kl; kz *= kmax / kl; }
    p->vel.x += kx;
    p->vel.z += kz;

    // facing
    if (p->aiming) {
        p->aimYaw = wrap_pi(p->aimYaw - in.sx * 1.8f * dt);
        p->aimPitch = clampf(p->aimPitch + in.sy * 1.2f * dt, -0.6f, 0.7f);
        if (cfg.gyroAim) {
            p->aimYaw = wrap_pi(p->aimYaw + DEG2RAD(in.gyroYaw) * dt);
            p->aimPitch = clampf(p->aimPitch + DEG2RAD(in.gyroPitch) * dt, -0.6f, 0.7f);
        }
        p->yaw = p->aimYaw;
        // in aim mode the stick aims; don't walk with it
        p->vel.x = approachf(p->vel.x, 0, acc * dt);
        p->vel.z = approachf(p->vel.z, 0, acc * dt);
    } else if (p->lock >= 0) {
        p->yaw = turn_toward(p->yaw, yaw_to(p->pos, g.ped[p->lock].pos), 14.0f, 10.0f, dt);
    } else if (mag > 0.15f && p->rollT <= 0) {
        // eased turning: fast for big changes, soft at the end (no constant-speed swivel)
        p->yaw = turn_toward(p->yaw, atan2f(move.x, move.z), p->onGround ? 15.0f : 6.0f, 13.0f, dt);
    }

    // attack with ~6 frame input buffer; ranged weapons auto-fire while held
    if (act_down(ACT_ATTACK)) p->attackBuf = 0.2f;
    if (act_held(ACT_ATTACK) && w->ranged && p->attackBuf <= 0) p->attackBuf = 0.05f;
    if (p->attackBuf > 0) p->attackBuf -= dt;
    if (p->attackCD > 0) p->attackCD -= dt;
    if (p->attackT > 0) p->attackT -= dt;
    if (p->attackBuf > 0 && p->attackCD <= 0 && !stunned && p->rollT <= 0) {
        combat_player_attack();
        p->attackCD = w->cooldown;
        p->attackT = 0.25f;
        p->attackBuf = 0;
    }

    // vertical
    float gy = city_ground_y(p->pos.x, p->pos.z);
    if (!p->onGround || p->vel.y > 0) {
        p->vel.y -= 16.0f * dt;
        p->pos.y += p->vel.y * dt;
        if (p->pos.y <= gy) { p->pos.y = gy; p->vel.y = 0; p->onGround = true; }
    } else {
        if (gy < p->pos.y - 0.3f) p->onGround = false;   // walked off something
        else p->pos.y = gy;
    }

    // horizontal integrate + collisions
    float ox = p->pos.x, oz = p->pos.z;
    p->pos.x += p->vel.x * dt;
    p->pos.z += p->vel.z * dt;
    city_collide(&p->pos.x, &p->pos.z, 0.38f, p->pos.y, NULL);
    for (int i = 0; i < MAX_VEH; i++) {
        Vehicle* v = &g.veh[i];
        if (!v->active || veh_def(v->type)->air || veh_def(v->type)->water) continue;
        const VehDef* d = veh_def(v->type);
        if (p->pos.y > v->pos.y + d->height) continue;
        V3 rel = v3_sub(p->pos, v->pos);
        V3 f = heading_fwd(v->yaw), r = heading_right(v->yaw);
        float a = rel.x * f.x + rel.z * f.z, s = rel.x * r.x + rel.z * r.z;
        float hl = d->length * 0.5f + 0.35f, hw = d->width * 0.5f + 0.35f;
        if (fabsf(a) < hl && fabsf(s) < hw) {
            if (hl - fabsf(a) < hw - fabsf(s)) a = a > 0 ? hl : -hl; else s = s > 0 ? hw : -hw;
            p->pos.x = v->pos.x + f.x * a + r.x * s;
            p->pos.z = v->pos.z + f.z * a + r.z * s;
        }
    }
    if (city_in_water(p->pos.x, p->pos.z)) player_rescue_from_water();
    else if (p->onGround) p->lastSafe = p->pos;
    float moved = len2d(p->pos.x - ox, p->pos.z - oz);
    p->anim += moved * 3.0f;
    g.stats[STAT_DIST_WALKED] += (u32)(moved * 100.0f) / 100;

    // enter vehicles / interact
    p->interact = false;
    if (act_down(ACT_INTERACT) && !stunned) {
        int vi = vehicle_nearest(p->pos, 3.4f);
        if (vi >= 0 && veh_def(g.veh[vi].type)->water && dist2d(g.veh[vi].pos, p->pos) > 6.0f) vi = -1;
        if (vi < 0) {
            // boats bob next to the pier: allow a longer reach there
            int bi = -1; float bd = 7.0f * 7.0f;
            for (int i = 0; i < MAX_VEH; i++)
                if (g.veh[i].active && veh_def(g.veh[i].type)->water && dist2d_sq(g.veh[i].pos, p->pos) < bd) { bd = dist2d_sq(g.veh[i].pos, p->pos); bi = i; }
            vi = bi;
        }
        if (vi >= 0) player_enter_vehicle(vi);
        else p->interact = true;
    }

    // health regen (slow, only up to 60%) when out of trouble
    p->regenT += dt;
    if (p->regenT > 6.0f && p->hp < p->maxHp * 0.6f) p->hp = minf(p->maxHp * 0.6f, p->hp + 2.0f * dt);
}

// ------------------------------------------------------------------ driving
static void update_drive(float dt)
{
    Player* p = &g.pl;
    if (p->veh < 0 || !g.veh[p->veh].active) { p->state = PL_FOOT; p->veh = -1; return; }
    Vehicle* v = &g.veh[p->veh];
    const VehDef* d = veh_def(v->type);
    float thr = act_held(ACT_GAS) ? 1.0f : 0.0f;
    float brk = act_held(ACT_BRAKE) ? 1.0f : 0.0f;
    bool hb = act_held(ACT_HANDBRAKE);
    // response curve: fine control near the centre, full lock at the edge
    float steer = in.sx * (0.4f + 0.6f * fabsf(in.sx));
    if (d->air) { thr = brk = 0; }
    vehicle_drive(v, thr, brk, steer, hb, dt);
    float before = len2d(p->pos.x, p->pos.z);
    (void)before;
    float moved = dist2d(p->pos, v->pos);
    p->pos = v->pos;
    p->yaw = v->yaw;
    p->interact = false;
    if (moved < 10.0f) {
        g.stats[STAT_DIST_DRIVEN] += (u32)moved;
        p->skills[SK_DRIVE] = minf(100, p->skills[SK_DRIVE] + moved * 0.0005f);
    }

    if (act_down(ACT_HORN)) {
        if (v->type == VT_POLICE || v->type == VT_SWAT) { v->siren = !v->siren; audio_sfx(SFX_BLIP, 0.8f, 0); }
        else audio_sfx(SFX_HORN, 1.0f, 0);
        game_chaos(v->pos, 10.0f);
    }
    if (act_down(ACT_RADIO_NEXT)) { g.radio = g.radio >= RADIO_STATIONS ? -1 : g.radio + 1; if (g.radio == 0) g.radio = 1; hud_radio_popup(); }
    if (act_down(ACT_RADIO_PREV)) { g.radio = g.radio == -1 ? RADIO_STATIONS : (g.radio <= 1 ? -1 : g.radio - 1); hud_radio_popup(); }
    if (act_down(ACT_EXIT)) player_exit_vehicle(fabsf(v->speed) > 6.0f);
    if (p->state == PL_DRIVE)
        audio_engine(!v->wrecked && d->accel > 0, fabsf(v->speed) / vehicle_top_speed(v));
}

static void anim_update(float dt)
{
    Player* p = &g.pl;
    PlayerAnim* a = &s_pa;
    a->idle += dt;
    bool foot = p->state == PL_FOOT;
    float spd = len2d(p->vel.x, p->vel.z);

    // landing: squash, camera dip and a puff of dust scaled by the fall speed
    if (foot && !p->onGround) a->fallV = p->vel.y;
    if (foot && p->onGround && !a->wasGround) {
        float impact = -a->fallV;
        if (impact > 2.0f) {
            a->land = clampf(impact / 9.0f, 0.3f, 1.0f);
            camera_impulse(clampf(impact * 0.07f, 0.15f, 0.9f));
            if (impact > 6.0f) particles_spawn(P_DUST, p->pos, 3);
        }
        a->fallV = 0;
    }
    a->wasGround = !foot || p->onGround;
    a->land = maxf(0.0f, a->land - dt * 3.2f);

    float wantWalk = (foot && p->onGround && p->rollT <= 0) ? clampf(spd / 3.2f, 0, 1.55f) : 0.0f;
    a->walkAmt = lerpf(a->walkAmt, wantWalk, smooth_k(9.0f, dt));
    a->run = lerpf(a->run, (p->sprinting && spd > 4.0f) ? 1.0f : 0.0f, smooth_k(5.0f, dt));
    a->air = lerpf(a->air, (foot && !p->onGround && p->rollT <= 0) ? 1.0f : 0.0f, smooth_k(10.0f, dt));

    // lean with speed and acceleration, roll into turns
    float accel = (spd - a->prevSpd) / maxf(dt, 0.001f);
    a->prevSpd = spd;
    float wantLean = foot ? spd * 0.018f + clampf(accel * 0.012f, -0.12f, 0.14f) + (p->sprinting ? 0.08f : 0.0f) : 0.0f;
    a->lean = lerpf(a->lean, wantLean, smooth_k(7.0f, dt));
    float yawRate = wrap_pi(p->yaw - a->prevYaw) / maxf(dt, 0.001f);
    a->prevYaw = p->yaw;
    float wantRoll = foot && p->onGround ? clampf(-yawRate * spd * 0.02f, -0.3f, 0.3f) : 0.0f;
    a->roll = lerpf(a->roll, wantRoll, smooth_k(6.0f, dt));

    // punches: quick extension, slower recovery; fists alternate arms
    if (p->attackT > a->attackPrev + 0.01f && p->weapon == W_FISTS) a->punchArm ^= 1;
    if (p->weapon != W_FISTS) a->punchArm = 0;
    a->attackPrev = p->attackT;
    float want = 0;
    if (p->attackT > 0) {
        float t = 1.0f - p->attackT / 0.25f;
        want = t < 0.3f ? 1.0f - (1.0f - t / 0.3f) * (1.0f - t / 0.3f) : 1.0f - (t - 0.3f) / 0.7f;
    }
    if (p->aiming || (weapon_def(p->weapon)->ranged && act_held(ACT_ATTACK))) want = 1.0f;
    if (!foot) want = 0;
    a->punch = p->attackT > 0 ? want : lerpf(a->punch, want, smooth_k(want > a->punch ? 20.0f : 9.0f, dt));

    a->lie = lerpf(a->lie, p->state == PL_KO ? 1.0f : 0.0f, smooth_k(p->state == PL_KO ? 7.0f : 5.0f, dt));
    a->arms = lerpf(a->arms, p->state == PL_NABBED ? 1.0f : 0.0f, smooth_k(8.0f, dt));
}

void player_update(float dt)
{
    Player* p = &g.pl;
    if (p->flash > 0) p->flash -= dt;
    if (p->invuln > 0) p->invuln -= dt;
    if (p->stun > 0) p->stun -= dt;
    if (p->net > 0) p->net -= dt;
    switch (p->state) {
        case PL_FOOT:  update_foot(dt); break;
        case PL_DRIVE: update_drive(dt); break;
        case PL_KO:
        case PL_NABBED:
            p->koT += dt;
            p->vel.x *= 0.9f; p->vel.z *= 0.9f;
            p->pos.x += p->vel.x * dt; p->pos.z += p->vel.z * dt;
            p->pos.y = city_ground_y(p->pos.x, p->pos.z);
            p->interact = false;
            if (fmodf(p->koT, 0.5f) < dt && p->state == PL_KO) particles_spawn(P_STAR, v3(p->pos.x, p->pos.y + 0.6f, p->pos.z), 1);
            break;
    }
    anim_update(dt);
}

void player_draw(void)
{
    Player* p = &g.pl;
    PersonPose pose;
    memset(&pose, 0, sizeof pose);
    pose.yaw = p->yaw;
    pose.scale = 1.0f;
    pose.jacket = p->jacket; pose.pants = p->pants; pose.skin = p->skin; pose.hair = p->hair;
    pose.flash = p->flash > 0;
    pose.shadow = true;
    pose.held = p->weapon;
    if (p->state == PL_DRIVE && p->veh >= 0) {
        Vehicle* v = &g.veh[p->veh];
        const VehDef* d = veh_def(v->type);
        if (v->type == VT_MOTO || v->type == VT_BOAT) {
            // sit on the seat as the body leans and pitches, and lean with it
            Mat34 M;
            mat34_trs(&M, v3(v->pos.x, v->pos.y + v->bounce, v->pos.z), v->yaw, v->pitch, v->roll, v3(1, 1, 1));
            float back = v->type == VT_MOTO ? -0.2f : -0.6f;
            pose.pos = mat34_apply(&M, 0, v->type == VT_MOTO ? 0.55f : 0.45f, back);
            pose.yaw = v->yaw;
            pose.sit = 1.0f;
            pose.hi = true;
            pose.idle = s_pa.idle;
            pose.lean = (v->type == VT_MOTO ? 0.25f : 0.0f) + v->pitch;
            pose.roll = v->roll;
            pose.shadow = false;
            pose.held = W_FISTS;
            pose.hat = v->type == VT_MOTO ? 4 : 0;
            pose.hatColor = 0xE04040;
            draw_person(&pose);
        } else if (!d->air) {
            Mat34 M, lp, w;
            mat34_trs(&M, v3(v->pos.x, v->pos.y + v->bounce, v->pos.z), v->yaw, v->pitch, v->roll, v3(1, 1, 1));
            float sy = d->height - 0.62f;
            mat34_trs(&lp, v3(-0.38f, sy - 0.35f, 0.15f), 0, 0, 0, v3(0.45f, 0.4f, 0.3f));
            mat34_mul(&w, &M, &lp);
            dyn_box(&w, p->jacket, A_SOLID);
            mat34_trs(&lp, v3(-0.38f, sy + 0.05f, 0.15f), 0, 0, 0, v3(0.26f, 0.26f, 0.24f));
            mat34_mul(&w, &M, &lp);
            dyn_box(&w, p->skin, A_SOLID);
        }
        return;
    }
    const PlayerAnim* a = &s_pa;
    pose.pos = p->pos;
    pose.walk = p->anim;
    pose.walkAmt = a->walkAmt;
    pose.run = a->run;
    pose.lean = a->lean;
    pose.roll = a->roll;
    pose.punch = a->punch;
    pose.punchArm = a->punchArm;
    pose.air = a->air;
    pose.land = a->land;
    pose.lie = a->lie;
    pose.armsUp = a->arms;
    pose.idle = a->idle;
    pose.hi = true;
    if (p->rollT > 0) pose.spin = (1.0f - p->rollT / 0.42f) * TAU_F;   // forward roll
    if (camera_mode() == CAM_AIM) return;   // first-person-ish: hide our own body
    draw_person(&pose);
    if (p->net > 0) {
        Mat34 m;
        for (int k = 0; k < 3; k++) {
            mat34_trs(&m, v3(p->pos.x, p->pos.y + 0.3f + k * 0.55f, p->pos.z), g.time + k, 0, 0, v3(0.8f, 0.06f, 0.8f));
            dyn_box(&m, 0xF0F0F0, A_SOLID);
        }
    }
}
