// camera.c - see camera.h
#include "render/camera.h"
#include "game.h"
#include "engine/input.h"
#include "engine/config.h"
#include "world/city.h"

static int   s_mode = CAM_FOLLOW;
static float s_yaw, s_pitch = 0.30f;
static V3    s_pos, s_look;
static float s_fov = 52.0f;
static float s_shake;
static float s_recenter;
static float s_manualT;
static bool  s_init;
// cinematic
static V3    s_cPos, s_cTarget;
static float s_cT;
// title orbit
static V3    s_oCenter;
static float s_oR, s_oH, s_oSpeed, s_oA;
// free camera
static V3    s_fPos;
static float s_fYaw, s_fPitch;
static Rng   s_rng = { 0xC0FFEEu };

void camera_reset(void) { s_init = false; s_mode = CAM_FOLLOW; s_cT = 0; s_shake = 0; }
void camera_shake(float a) { if (a > s_shake) s_shake = a; }
void camera_recenter(void) { s_recenter = 0.4f; }
int  camera_mode(void) { return s_mode; }

void camera_cinematic(V3 pos, V3 target, float seconds)
{
    s_cPos = pos;
    s_cTarget = target;
    s_cT = seconds;
}

void camera_orbit(V3 center, float radius, float height, float speed)
{
    s_mode = CAM_ORBIT;
    s_oCenter = center; s_oR = radius; s_oH = height; s_oSpeed = speed;
}

float camera_yaw(void) { return atan2f(s_look.x - s_pos.x, s_look.z - s_pos.z); }

static void follow(float dt)
{
    Player* p = &g.pl;
    V3 look;
    float dist, height, targetYaw;
    bool driving = p->state == PL_DRIVE && p->veh >= 0;
    float speed = 0;
    if (driving) {
        Vehicle* v = &g.veh[p->veh];
        const VehDef* d = veh_def(v->type);
        speed = fabsf(v->speed);
        look = v3(v->pos.x, v->pos.y + d->height * 0.8f + 0.4f, v->pos.z);
        dist = 4.2f + d->length * 0.6f + clampf(speed, 0, 40) * 0.06f;
        height = 1.0f + d->height * 0.35f;
        targetYaw = v->yaw;
        if (v->speed < -2.0f) targetYaw = v->yaw + PI_F;
        if (d->air) { dist += 6; height += 3; }
        if (act_held(ACT_LOOKBACK)) targetYaw += PI_F;
    } else {
        look = v3(p->pos.x, p->pos.y + 1.45f, p->pos.z);
        dist = 4.4f;
        height = 0.9f;
        targetYaw = p->yaw;
    }

    // manual orbit: D-pad (or face buttons in left-handed mode) and the New 3DS C-stick
    float orbit = 0;
    if (act_held(ACT_CAM_LEFT)) orbit += 1;
    if (act_held(ACT_CAM_RIGHT)) orbit -= 1;
    orbit -= in.cx * 1.2f;
    if (cfg.invertCamX) orbit = -orbit;
    if (driving && (act_held(ACT_RADIO_NEXT) || act_held(ACT_RADIO_PREV))) { /* D-pad up/down is the radio */ }
    if (orbit != 0) { s_yaw += orbit * 2.4f * dt; s_manualT = 0; }
    else s_manualT += dt;
    if (in.cy != 0) s_pitch = clampf(s_pitch - in.cy * 1.5f * dt, -0.05f, 1.1f);

    // lock-on framing (on foot)
    if (!driving && p->lock >= 0 && g.ped[p->lock].active) {
        targetYaw = yaw_to(p->pos, g.ped[p->lock].pos);
        s_yaw = approach_angle(s_yaw, targetYaw, 4.0f * dt);
        s_manualT = 0;
    } else if (s_recenter > 0) {
        s_recenter -= dt;
        s_yaw = approach_angle(s_yaw, targetYaw, 9.0f * dt);
    } else if (driving && s_manualT > 1.0f && speed > 2.5f) {
        s_yaw = approach_angle(s_yaw, targetYaw, (1.6f + speed * 0.05f) * dt);
    } else if (!driving && s_manualT > 1.5f && in.smag > 0.3f) {
        s_yaw = approach_angle(s_yaw, targetYaw, 0.7f * dt);
    }
    if (!s_init) { s_yaw = targetYaw; }

    float cp = cosf(s_pitch), sp = sinf(s_pitch);
    V3 want = v3(look.x - sinf(s_yaw) * dist * cp, look.y + height * 0.3f + dist * sp, look.z - cosf(s_yaw) * dist * cp);
    // spring arm: pull in when a building is in the way
    float frac = city_ray_frac(look, want);
    if (frac < 1.0f) want = v3_lerp(look, want, maxf(frac - 0.06f, 0.18f));
    if (want.y < 0.45f) want.y = 0.45f;

    float fov = 52.0f + (driving ? clampf(speed - 8.0f, 0, 30) * 0.45f : 0);
    if (!s_init) { s_pos = want; s_look = look; s_init = true; }
    s_pos = v3_lerp(s_pos, want, smooth_k(driving ? 9.0f : 11.0f, dt));
    s_look = v3_lerp(s_look, look, smooth_k(16.0f, dt));
    s_fov = lerpf(s_fov, fov, smooth_k(3.0f, dt));
}

static void aim(float dt)
{
    (void)dt;
    Player* p = &g.pl;
    V3 head = v3(p->pos.x, p->pos.y + 1.62f, p->pos.z);
    V3 dir = v3(sinf(p->aimYaw) * cosf(p->aimPitch), sinf(p->aimPitch), cosf(p->aimYaw) * cosf(p->aimPitch));
    s_pos = v3_madd(head, heading_right(p->aimYaw), -0.35f);   // over the right shoulder
    s_pos = v3_madd(s_pos, dir, -0.6f);
    s_look = v3_madd(s_pos, dir, 10.0f);
    s_yaw = p->aimYaw;
    s_fov = lerpf(s_fov, 40.0f, 0.3f);
}

static void freecam(float dt)
{
    s_fYaw += ((act_held(ACT_CAM_LEFT) ? 1.0f : 0.0f) - (act_held(ACT_CAM_RIGHT) ? 1.0f : 0.0f) - in.cx) * 1.6f * dt;
    s_fPitch = clampf(s_fPitch + in.cy * 1.2f * dt, -1.3f, 1.3f);
    V3 f = v3(sinf(s_fYaw) * cosf(s_fPitch), sinf(s_fPitch), cosf(s_fYaw) * cosf(s_fPitch));
    V3 r = heading_right(s_fYaw);
    float sp = (in.held & KEY_B) ? 60.0f : 18.0f;
    s_fPos = v3_madd(s_fPos, f, in.sy * sp * dt);
    s_fPos = v3_madd(s_fPos, r, in.sx * sp * dt);
    if (in.held & KEY_DUP) s_fPos.y += sp * dt;
    if (in.held & KEY_DDOWN) s_fPos.y -= sp * dt;
    s_pos = s_fPos;
    s_look = v3_add(s_fPos, f);
}

void camera_update(float dt)
{
    if (g.freeCam) {
        if (s_mode != CAM_FREE) { s_fPos = s_pos; s_fYaw = camera_yaw(); s_fPitch = -0.2f; }
        s_mode = CAM_FREE;
        freecam(dt);
    } else if (s_cT > 0) {
        s_cT -= dt;
        s_pos = v3_lerp(s_pos, s_cPos, smooth_k(3.0f, dt));
        s_look = v3_lerp(s_look, s_cTarget, smooth_k(4.0f, dt));
    } else if (s_mode == CAM_ORBIT) {
        s_oA += s_oSpeed * dt;
        s_pos = v3(s_oCenter.x + cosf(s_oA) * s_oR, s_oH * (1.0f + 0.12f * sinf(s_oA * 0.7f)), s_oCenter.z + sinf(s_oA) * s_oR);
        s_look = s_oCenter;
        s_fov = 55.0f;
        s_init = false;
    } else {
        s_mode = g.pl.aiming ? CAM_AIM : CAM_FOLLOW;
        if (s_mode == CAM_AIM) aim(dt); else follow(dt);
    }
    if (s_shake > 0) s_shake = maxf(0, s_shake - dt * 2.5f);
}

void camera_get(Cam* out)
{
    V3 pos = s_pos;
    if (s_shake > 0.001f) {
        pos.x += rng_range(&s_rng, -1, 1) * s_shake * 0.25f;
        pos.y += rng_range(&s_rng, -1, 1) * s_shake * 0.25f;
    }
    V3 f = v3_norm(v3_sub(s_look, pos));
    if (fabsf(f.y) > 0.98f) f = v3_norm(v3(f.x + 0.01f, f.y * 0.98f, f.z + 0.01f));
    V3 r = v3_norm(v3_cross(f, v3(0, 1, 0)));
    out->pos = pos;
    out->fwd = f;
    out->right = r;
    out->up = v3_cross(r, f);
    out->fovY = DEG2RAD(s_fov);
    out->nearZ = 0.3f;
    out->farZ = 300.0f;
}
