// mathx.h - small header-only math kit: vectors, angles, colors, a 3x4 affine
// matrix for CPU-side transforms, and a deterministic xorshift RNG.
//
// Conventions used across the game:
//   * Y is up. The ground is the XZ plane.
//   * heading/yaw 0 faces +Z; forward(yaw) = (sin yaw, 0, cos yaw).
//   * right(yaw) = forward x up = (-cos yaw, 0, sin yaw).  Turning right
//     DEcreases yaw.
//   * colors are packed 0xRRGGBB.
#pragma once
#include <math.h>
#include <stdbool.h>
#include <stdint.h>

#define PI_F  3.14159265f
#define TAU_F 6.28318531f
#define DEG2RAD(d) ((d) * (PI_F / 180.0f))

typedef struct { float x, y, z; } V3;

static inline V3 v3(float x, float y, float z) { V3 r = { x, y, z }; return r; }
static inline V3 v3_add(V3 a, V3 b) { return v3(a.x + b.x, a.y + b.y, a.z + b.z); }
static inline V3 v3_sub(V3 a, V3 b) { return v3(a.x - b.x, a.y - b.y, a.z - b.z); }
static inline V3 v3_scale(V3 a, float s) { return v3(a.x * s, a.y * s, a.z * s); }
static inline V3 v3_madd(V3 a, V3 b, float s) { return v3(a.x + b.x * s, a.y + b.y * s, a.z + b.z * s); }
static inline V3 v3_lerp(V3 a, V3 b, float t) { return v3(a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t, a.z + (b.z - a.z) * t); }
static inline float v3_dot(V3 a, V3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
static inline float v3_len(V3 a) { return sqrtf(v3_dot(a, a)); }
static inline V3 v3_cross(V3 a, V3 b) { return v3(a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x); }
static inline V3 v3_norm(V3 a) { float l = v3_len(a); return l > 1e-6f ? v3_scale(a, 1.0f / l) : v3(0, 0, 0); }

static inline float dist2d_sq(V3 a, V3 b) { float dx = a.x - b.x, dz = a.z - b.z; return dx * dx + dz * dz; }
static inline float dist2d(V3 a, V3 b) { return sqrtf(dist2d_sq(a, b)); }
static inline float len2d(float x, float z) { return sqrtf(x * x + z * z); }

static inline float clampf(float v, float lo, float hi) { return v < lo ? lo : (v > hi ? hi : v); }
static inline float lerpf(float a, float b, float t) { return a + (b - a) * t; }
static inline float minf(float a, float b) { return a < b ? a : b; }
static inline float maxf(float a, float b) { return a > b ? a : b; }
static inline float signf(float a) { return a < 0 ? -1.0f : 1.0f; }
static inline int clampi(int v, int lo, int hi) { return v < lo ? lo : (v > hi ? hi : v); }

static inline float wrap_pi(float a)
{
    while (a > PI_F) a -= TAU_F;
    while (a < -PI_F) a += TAU_F;
    return a;
}
static inline float approachf(float v, float target, float step)
{
    if (v < target) { v += step; if (v > target) v = target; }
    else if (v > target) { v -= step; if (v < target) v = target; }
    return v;
}
static inline float approach_angle(float a, float target, float step)
{
    float d = wrap_pi(target - a);
    if (d > step) d = step;
    if (d < -step) d = -step;
    return wrap_pi(a + d);
}
// frame-rate independent exponential smoothing factor
static inline float smooth_k(float rate, float dt) { return 1.0f - expf(-rate * dt); }

static inline V3 heading_fwd(float yaw) { return v3(sinf(yaw), 0.0f, cosf(yaw)); }
static inline V3 heading_right(float yaw) { return v3(-cosf(yaw), 0.0f, sinf(yaw)); }
static inline float yaw_to(V3 from, V3 to) { return atan2f(to.x - from.x, to.z - from.z); }

// ------------------------------------------------------------------ colors
static inline uint32_t rgb(int r, int g, int b) { return ((uint32_t)(r & 255) << 16) | ((uint32_t)(g & 255) << 8) | (uint32_t)(b & 255); }
static inline int rgb_r(uint32_t c) { return (c >> 16) & 255; }
static inline int rgb_g(uint32_t c) { return (c >> 8) & 255; }
static inline int rgb_b(uint32_t c) { return c & 255; }
static inline uint32_t rgb_mul(uint32_t c, float k)
{
    int r = (int)(rgb_r(c) * k), g = (int)(rgb_g(c) * k), b = (int)(rgb_b(c) * k);
    return rgb(r > 255 ? 255 : r, g > 255 ? 255 : g, b > 255 ? 255 : b);
}
static inline uint32_t rgb_lerp(uint32_t a, uint32_t b, float t)
{
    return rgb((int)lerpf((float)rgb_r(a), (float)rgb_r(b), t),
               (int)lerpf((float)rgb_g(a), (float)rgb_g(b), t),
               (int)lerpf((float)rgb_b(a), (float)rgb_b(b), t));
}

// ------------------------------------------------------------------ RNG / hashing
typedef struct { uint32_t s; } Rng;

static inline uint32_t rng_u32(Rng* r)
{
    uint32_t x = r->s;
    x ^= x << 13; x ^= x >> 17; x ^= x << 5;
    r->s = x ? x : 0x9E3779B9u;
    return r->s;
}
static inline float rng_f(Rng* r) { return (float)(rng_u32(r) >> 8) * (1.0f / 16777216.0f); }
static inline float rng_range(Rng* r, float a, float b) { return a + (b - a) * rng_f(r); }
static inline int rng_int(Rng* r, int n) { return n > 0 ? (int)(rng_u32(r) % (uint32_t)n) : 0; }
static inline uint32_t hash3(int a, int b, int c)
{
    uint32_t h = (uint32_t)a * 0x8DA6B343u ^ (uint32_t)b * 0xD8163841u ^ (uint32_t)c * 0xCB1AB31Fu;
    h ^= h >> 13; h *= 0x5BD1E995u; h ^= h >> 15;
    return h;
}
static inline Rng rng_seeded(uint32_t seed) { Rng r = { seed ? seed : 1u }; rng_u32(&r); return r; }

// ------------------------------------------------------------------ 3x4 affine matrix
typedef struct { float m[3][4]; } Mat34;

static inline void mat34_identity(Mat34* o)
{
    for (int i = 0; i < 3; i++) for (int j = 0; j < 4; j++) o->m[i][j] = (i == j) ? 1.0f : 0.0f;
}

// o = T(pos) * Ry(yaw) * Rx(pitch) * Rz(roll) * S(scl)
static inline void mat34_trs(Mat34* o, V3 pos, float yaw, float pitch, float roll, V3 scl)
{
    float cy = cosf(yaw), sy = sinf(yaw), cp = cosf(pitch), sp = sinf(pitch), cr = cosf(roll), sr = sinf(roll);
    o->m[0][0] = (cy * cr + sy * sp * sr) * scl.x;
    o->m[0][1] = (-cy * sr + sy * sp * cr) * scl.y;
    o->m[0][2] = (sy * cp) * scl.z;
    o->m[0][3] = pos.x;
    o->m[1][0] = (cp * sr) * scl.x;
    o->m[1][1] = (cp * cr) * scl.y;
    o->m[1][2] = (-sp) * scl.z;
    o->m[1][3] = pos.y;
    o->m[2][0] = (-sy * cr + cy * sp * sr) * scl.x;
    o->m[2][1] = (sy * sr + cy * sp * cr) * scl.y;
    o->m[2][2] = (cy * cp) * scl.z;
    o->m[2][3] = pos.z;
}

// o = a * b (affine). o may not alias a or b.
static inline void mat34_mul(Mat34* o, const Mat34* a, const Mat34* b)
{
    for (int i = 0; i < 3; i++) {
        for (int j = 0; j < 4; j++) {
            float v = a->m[i][0] * b->m[0][j] + a->m[i][1] * b->m[1][j] + a->m[i][2] * b->m[2][j];
            if (j == 3) v += a->m[i][3];
            o->m[i][j] = v;
        }
    }
}

static inline V3 mat34_apply(const Mat34* m, float x, float y, float z)
{
    return v3(m->m[0][0] * x + m->m[0][1] * y + m->m[0][2] * z + m->m[0][3],
              m->m[1][0] * x + m->m[1][1] * y + m->m[1][2] * z + m->m[1][3],
              m->m[2][0] * x + m->m[2][1] * y + m->m[2][2] * z + m->m[2][3]);
}
