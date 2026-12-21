// camera.c - see camera.h
//
// The follow camera is an orbit around a smoothed look point: yaw, pitch, distance and
// height are each eased on their own, and the final position is computed from them.
// That keeps the motion fluid (no lerp-chasing of the final position, which cut corners
// and lagged unevenly) and lets the wall check shorten the arm instantly without the
// smoothing ever dragging the lens back through a building.
#include "render/camera.h"
#include "game.h"
#include "engine/input.h"
#include "engine/config.h"
#include "world/city.h"

static int   s_mode = CAM_FOLLOW;
static float s_yaw, s_pitch = 0.30f;
static V3    s_pos, s_look;
static float s_fov = 52.0f;
static float s_shake, s_shakeT;
static float s_recenter;
static float s_manualT, s_followRamp;
static float s_orbitVel;
static bool  s_init;
// follow rig
static V3    s_lookS, s_lookVel;          // smoothed look point + its spring velocity
static V3    s_lead;                       // look-ahead in the direction of travel
static float s_dist = 4.4f, s_height = 0.9f;
static float s_arm = 1.0f;                 // fraction of the arm that is free of walls
static float s_dip, s_dipVel;              // vertical spring (landings, bumps)
static float s_aimBlend;                   // 0 = chase camera, 1 = over the shoulder
// hand-off blend after a cinematic shot
static float s_handT, s_handDur = 0.7f;
static V3    s_handPos, s_handLook;
// cinematic
static V3    s_cPos, s_cTarget;
static float s_cT;
// sightseeing tour
static float s_tourT, s_tourDur, s_tourA;
// title orbit
static V3    s_oCenter;
static float s_oR, s_oH, s_oSpeed, s_oA;
// free camera
static V3    s_fPos;
static float s_fYaw, s_fPitch;

#define HANDOFF 0.7f

void camera_reset(void)
{
    s_init = false;
    s_mode = CAM_FOLLOW;
    s_cT = 0;
    s_tourT = 0;
    s_shake = 0;
    s_handT = 0;
    s_handDur = HANDOFF;
    s_lead = v3(0, 0, 0);
    s_aimBlend = 0;
    s_dip = s_dipVel = 0;
    s_orbitVel = 0;
    s_arm = 1.0f;
}
void camera_shake(float a) { if (a > s_shake) s_shake = a; }
void camera_recenter(void) { s_recenter = 0.45f; }
void camera_impulse(float down) { s_dipVel -= down; }
int  camera_mode(void) { return s_mode; }

void camera_cinematic(V3 pos, V3 target, float seconds)
{
    s_cPos = pos;
    s_cTarget = target;
    s_cT = seconds;
}

void camera_tour(float seconds)
{
    s_tourT = s_tourDur = seconds;
    s_tourA = atan2f(s_pos.z - 1150.0f, s_pos.x - 1100.0f);
}

bool camera_touring(void) { return s_tourT > 0; }

void camera_orbit(V3 center, float radius, float height, float speed)
{
    s_mode = CAM_ORBIT;
    s_oCenter = center; s_oR = radius; s_oH = height; s_oSpeed = speed;
}

float camera_yaw(void) { return atan2f(s_look.x - s_pos.x, s_look.z - s_pos.z); }

// critically damped spring (no overshoot); smoothTime ~ time to close most of the gap
static float damp(float cur, float target, float* vel, float smoothTime, float dt)
{
    float omega = 2.0f / smoothTime;
    float x = omega * dt;
    float ex = 1.0f / (1.0f + x + 0.48f * x * x + 0.235f * x * x * x);
    float change = cur - target;
    float temp = (*vel + omega * change) * dt;
    *vel = (*vel - omega * temp) * ex;
    return target + (change + temp) * ex;
}

static V3 damp3(V3 cur, V3 target, V3* vel, float smoothTime, float dt)
{
    return v3(damp(cur.x, target.x, &vel->x, smoothTime, dt),
              damp(cur.y, target.y, &vel->y, smoothTime, dt),
              damp(cur.z, target.z, &vel->z, smoothTime, dt));
}

// eased turn toward an angle, never faster than maxRate rad/s
static float ease_angle(float a, float target, float rate, float maxRate, float dt)
{
    float d = wrap_pi(target - a);
    float step = d * smooth_k(rate, dt);
    float lim = maxRate * dt;
    if (step > lim) step = lim;
    if (step < -lim) step = -lim;
    return wrap_pi(a + step);
}

static void follow(float dt, V3* outPos, V3* outLook)
{
    Player* p = &g.pl;
    V3 look, vel;
    float dist, height, targetYaw;
    bool driving = p->state == PL_DRIVE && p->veh >= 0;
    float speed = 0;
    if (driving) {
        Vehicle* v = &g.veh[p->veh];
        const VehDef* d = veh_def(v->type);
        speed = fabsf(v->speed);
        look = v3(v->pos.x, v->pos.y + d->height * 0.8f + 0.4f, v->pos.z);
        V3 f = heading_fwd(v->yaw), r = heading_right(v->yaw);
        vel = v3(f.x * v->speed + r.x * v->lateral, 0, f.z * v->speed + r.z * v->lateral);
        dist = 4.2f + d->length * 0.6f + clampf(speed, 0, 40) * 0.06f;
        height = 1.0f + d->height * 0.35f;
        targetYaw = v->yaw;
        if (v->speed < -2.0f) targetYaw = v->yaw + PI_F;
        if (d->air) { dist += 6; height += 3; }
        if (act_held(ACT_LOOKBACK)) targetYaw += PI_F;
        // a faint rumble near top speed
        if (speed > 26.0f) camera_shake(minf((speed - 26.0f) * 0.004f, 0.06f));
    } else {
        look = v3(p->pos.x, p->pos.y + 1.45f, p->pos.z);
        vel = v3(p->vel.x, 0, p->vel.z);
        dist = p->sprinting ? 4.8f : 4.4f;
        height = 0.9f;
        targetYaw = p->yaw;
    }

    // manual orbit with a little inertia: D-pad (or face buttons when left-handed), C-stick
    float orbit = 0;
    if (act_held(ACT_CAM_LEFT)) orbit += 1;
    if (act_held(ACT_CAM_RIGHT)) orbit -= 1;
    orbit -= in.cx * 1.2f;
    if (cfg.invertCamX) orbit = -orbit;
    s_orbitVel = lerpf(s_orbitVel, orbit * 2.4f, smooth_k(14.0f, dt));
    if (fabsf(s_orbitVel) < 0.01f) s_orbitVel = 0;
    if (orbit != 0) { s_manualT = 0; s_followRamp = 0; }
    else s_manualT += dt;
    s_yaw = wrap_pi(s_yaw + s_orbitVel * dt);
    if (in.cy != 0) s_pitch = clampf(s_pitch - in.cy * 1.5f * dt, -0.05f, 1.1f);

    // automatic yaw: lock-on framing, recenter, or drifting in behind the motion
    if (!driving && p->lock >= 0 && g.ped[p->lock].active) {
        V3 tp = g.ped[p->lock].pos;
        // frame both: aim between the player and the target
        targetYaw = yaw_to(p->pos, tp);
        s_yaw = ease_angle(s_yaw, targetYaw, 6.0f, 5.0f, dt);
        s_manualT = 0;
        look = v3_lerp(look, v3(tp.x, look.y, tp.z), 0.25f);
    } else if (s_recenter > 0) {
        s_recenter -= dt;
        s_yaw = ease_angle(s_yaw, targetYaw, 12.0f, 9.0f, dt);
    } else if (driving && s_manualT > 0.9f && speed > 2.5f) {
        s_followRamp = minf(1.0f, s_followRamp + dt * 1.5f);
        s_yaw = ease_angle(s_yaw, targetYaw, (1.4f + speed * 0.06f) * s_followRamp, 4.0f, dt);
    } else if (!driving && s_manualT > 1.4f && in.smag > 0.3f) {
        s_followRamp = minf(1.0f, s_followRamp + dt * 1.2f);
        s_yaw = ease_angle(s_yaw, targetYaw, 1.1f * s_followRamp * in.smag, 1.5f, dt);
    } else if (in.smag < 0.1f && !driving) {
        s_followRamp = 0;
    }

    // look-ahead: lead the target a little in its direction of travel
    float leadT = driving ? 0.2f : 0.1f, leadMax = driving ? 5.0f : 0.7f;
    V3 lw = v3(vel.x * leadT, 0, vel.z * leadT);
    float ll = len2d(lw.x, lw.z);
    if (ll > leadMax) lw = v3_scale(lw, leadMax / ll);
    s_lead = v3_lerp(s_lead, lw, smooth_k(driving ? 2.2f : 3.5f, dt));
    look = v3_add(look, s_lead);

    if (!s_init) {
        s_yaw = targetYaw;
        s_lookS = look;
        s_lookVel = v3(0, 0, 0);
        s_dist = dist;
        s_height = height;
        s_lead = v3(0, 0, 0);
        s_arm = 1.0f;
        s_init = true;
    }
    s_lookS = damp3(s_lookS, look, &s_lookVel, driving ? 0.07f : 0.09f, dt);
    s_dist = lerpf(s_dist, dist, smooth_k(2.5f, dt));
    s_height = lerpf(s_height, height, smooth_k(3.0f, dt));

    float cp = cosf(s_pitch), sp = sinf(s_pitch);
    V3 full = v3(s_lookS.x - sinf(s_yaw) * s_dist * cp, s_lookS.y + s_height * 0.3f + s_dist * sp,
                 s_lookS.z - cosf(s_yaw) * s_dist * cp);
    // spring arm: shorten at once when a building is in the way, lengthen again gently
    float frac = city_ray_frac(s_lookS, full);
    float wantArm = frac < 1.0f ? maxf(frac - 0.06f, 0.18f) : 1.0f;
    if (wantArm < s_arm) s_arm = wantArm;
    else s_arm = lerpf(s_arm, wantArm, smooth_k(2.2f, dt));
    V3 pos = v3_lerp(s_lookS, full, s_arm);
    if (pos.y < 0.45f) pos.y = 0.45f;

    // landing / bump dip
    s_dipVel += (-90.0f * s_dip - 13.0f * s_dipVel) * dt;
    s_dip += s_dipVel * dt;
    s_dip = clampf(s_dip, -0.5f, 0.3f);
    pos.y += s_dip;

    float fov = 52.0f + (driving ? clampf(speed - 8.0f, 0, 30) * 0.45f : (p->sprinting ? 4.0f : 0.0f));
    s_fov = lerpf(s_fov, fov, smooth_k(2.5f, dt));
    *outPos = pos;
    *outLook = v3_add(s_lookS, v3(0, s_dip * 0.6f, 0));
}

static void aim_target(V3* outPos, V3* outLook)
{
    Player* p = &g.pl;
    V3 head = v3(p->pos.x, p->pos.y + 1.62f, p->pos.z);
    V3 dir = v3(sinf(p->aimYaw) * cosf(p->aimPitch), sinf(p->aimPitch), cosf(p->aimYaw) * cosf(p->aimPitch));
    V3 pos = v3_madd(head, heading_right(p->aimYaw), -0.35f);   // over the right shoulder
    pos = v3_madd(pos, dir, -0.6f);
    *outPos = pos;
    *outLook = v3_madd(pos, dir, 10.0f);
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

static float ease_io(float t) { t = clampf(t, 0, 1); return t * t * (3.0f - 2.0f * t); }

void camera_update(float dt)
{
    s_shakeT += dt;
    if (g.freeCam) {
        if (s_mode != CAM_FREE) { s_fPos = s_pos; s_fYaw = camera_yaw(); s_fPitch = -0.2f; }
        s_mode = CAM_FREE;
        freecam(dt);
    } else if (s_tourT > 0) {
        // a slow helicopter loop around the island, rising out of the street and back
        s_tourT -= dt;
        float k = 1.0f - s_tourT / s_tourDur;
        float lift = sinf(clampf(k, 0, 1) * PI_F);
        s_tourA += dt * 0.32f;
        V3 c = v3(1100.0f, 0, 1150.0f);
        V3 want = v3(c.x + cosf(s_tourA) * 760.0f, 40.0f + 190.0f * lift, c.z + sinf(s_tourA) * 760.0f);
        float k2 = smooth_k(k < 0.15f || k > 0.85f ? 1.6f : 3.0f, dt);
        s_pos = v3_lerp(s_pos, want, k2);
        s_look = v3_lerp(s_look, v3(c.x, 30.0f, c.z), smooth_k(2.0f, dt));
        s_fov = lerpf(s_fov, 58.0f, smooth_k(2.0f, dt));
        if (s_tourT <= 0) { s_handT = HANDOFF * 1.6f; s_handPos = s_pos; s_handLook = s_look; }
    } else if (s_cT > 0) {
        s_cT -= dt;
        s_pos = v3_lerp(s_pos, s_cPos, smooth_k(3.0f, dt));
        s_look = v3_lerp(s_look, s_cTarget, smooth_k(4.0f, dt));
        if (s_cT <= 0) { s_handT = HANDOFF; s_handPos = s_pos; s_handLook = s_look; }
    } else if (s_mode == CAM_ORBIT) {
        s_oA += s_oSpeed * dt;
        s_pos = v3(s_oCenter.x + cosf(s_oA) * s_oR, s_oH * (1.0f + 0.12f * sinf(s_oA * 0.7f)), s_oCenter.z + sinf(s_oA) * s_oR);
        s_look = s_oCenter;
        s_fov = 55.0f;
        s_init = false;
    } else {
        bool aiming = g.pl.aiming && g.pl.state == PL_FOOT;
        s_mode = aiming ? CAM_AIM : CAM_FOLLOW;
        if (aiming) { s_yaw = g.pl.aimYaw; s_manualT = 0; }
        V3 fp, fl;
        follow(dt, &fp, &fl);
        s_aimBlend = lerpf(s_aimBlend, aiming ? 1.0f : 0.0f, smooth_k(aiming ? 16.0f : 11.0f, dt));
        if (s_aimBlend < 0.002f) s_aimBlend = 0;
        if (s_aimBlend > 0) {
            V3 ap, al;
            aim_target(&ap, &al);
            float k = ease_io(s_aimBlend);
            fp = v3_lerp(fp, ap, k);
            fl = v3_lerp(fl, al, k);
            s_fov = lerpf(s_fov, 40.0f, smooth_k(14.0f, dt) * k);
        }
        if (s_handT > 0) {
            if (s_handT > s_handDur) s_handDur = s_handT;
            s_handT -= dt;
            float k = ease_io(1.0f - s_handT / s_handDur);
            if (s_handT <= 0) s_handDur = HANDOFF;
            fp = v3_lerp(s_handPos, fp, k);
            fl = v3_lerp(s_handLook, fl, k);
        }
        s_pos = fp;
        s_look = fl;
    }
    if (s_shake > 0) s_shake = maxf(0, s_shake - dt * 2.2f);
}

void camera_get(Cam* out)
{
    V3 pos = s_pos;
    V3 f = v3_norm(v3_sub(s_look, pos));
    if (fabsf(f.y) > 0.98f) f = v3_norm(v3(f.x + 0.01f, f.y * 0.98f, f.z + 0.01f));
    V3 r = v3_norm(v3_cross(f, v3(0, 1, 0)));
    V3 u = v3_cross(r, f);
    if (s_shake > 0.001f) {
        // smooth multi-frequency rumble instead of per-frame random jitter
        float a = s_shake * (0.6f + 0.4f * s_shake);
        float t = s_shakeT;
        float nx = sinf(t * 37.0f) * 0.6f + sinf(t * 61.0f + 1.3f) * 0.4f;
        float ny = sinf(t * 43.0f + 0.7f) * 0.6f + sinf(t * 71.0f + 2.1f) * 0.4f;
        pos = v3_madd(pos, r, nx * a * 0.22f);
        pos = v3_madd(pos, u, ny * a * 0.22f);
        float roll = sinf(t * 29.0f + 0.4f) * a * 0.045f;
        float cr = cosf(roll), sr = sinf(roll);
        V3 r2 = v3(r.x * cr + u.x * sr, r.y * cr + u.y * sr, r.z * cr + u.z * sr);
        V3 u2 = v3(u.x * cr - r.x * sr, u.y * cr - r.y * sr, u.z * cr - r.z * sr);
        r = r2;
        u = u2;
    }
    out->pos = pos;
    out->fwd = f;
    out->right = r;
    out->up = u;
    out->fovY = DEG2RAD(s_fov);
    out->nearZ = 0.3f;
    out->farZ = 300.0f;
}
