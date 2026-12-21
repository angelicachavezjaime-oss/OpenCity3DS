// ease.h - easing curves (t in 0..1) used by every animated piece of UI text.
#pragma once
#include <math.h>

static inline float ez_clamp(float t) { return t < 0 ? 0 : (t > 1 ? 1 : t); }
static inline float ease_linear(float t) { return ez_clamp(t); }
static inline float ease_out_quad(float t) { t = ez_clamp(t); return 1 - (1 - t) * (1 - t); }
static inline float ease_out_cubic(float t) { t = ez_clamp(t); float u = 1 - t; return 1 - u * u * u; }
static inline float ease_in_cubic(float t) { t = ez_clamp(t); return t * t * t; }
static inline float ease_in_out_cubic(float t) { t = ez_clamp(t); return t < 0.5f ? 4 * t * t * t : 1 - powf(-2 * t + 2, 3) / 2; }
static inline float ease_in_out_sine(float t) { t = ez_clamp(t); return -(cosf(3.14159265f * t) - 1) / 2; }
static inline float ease_out_expo(float t) { t = ez_clamp(t); return t >= 1 ? 1 : 1 - powf(2, -10 * t); }
static inline float ease_out_back(float t)
{
    t = ez_clamp(t);
    const float c1 = 1.70158f, c3 = c1 + 1;
    float u = t - 1;
    return 1 + c3 * u * u * u + c1 * u * u;
}
static inline float ease_out_elastic(float t)
{
    t = ez_clamp(t);
    if (t <= 0 || t >= 1) return t;
    return powf(2, -10 * t) * sinf((t * 10 - 0.75f) * (2.0943951f)) + 1;
}
static inline float ease_out_bounce(float t)
{
    t = ez_clamp(t);
    const float n1 = 7.5625f, d1 = 2.75f;
    if (t < 1 / d1) return n1 * t * t;
    if (t < 2 / d1) { t -= 1.5f / d1; return n1 * t * t + 0.75f; }
    if (t < 2.5f / d1) { t -= 2.25f / d1; return n1 * t * t + 0.9375f; }
    t -= 2.625f / d1;
    return n1 * t * t + 0.984375f;
}
// 0 below a, 1 above b, smooth in between
static inline float smooth_step(float a, float b, float x)
{
    float t = ez_clamp((x - a) / (b - a));
    return t * t * (3 - 2 * t);
}
// fade in over [a, a+fin], hold, fade out over [b-fout, b]
static inline float fade_window(float x, float a, float fin, float b, float fout)
{
    return smooth_step(a, a + fin, x) * (1.0f - smooth_step(b - fout, b, x));
}
