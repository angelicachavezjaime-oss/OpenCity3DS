// sky.c - see sky.h
#include "world/sky.h"
#include "game.h"

static const struct { float h; u32 sky; float t[3]; } kKeys[] = {
    {  0.0f, 0x0C1028, { 0.30f, 0.34f, 0.55f } },
    {  5.0f, 0x1E1E46, { 0.36f, 0.38f, 0.58f } },
    {  6.2f, 0xF0966E, { 0.92f, 0.74f, 0.66f } },
    {  7.5f, 0xAAC8EB, { 1.00f, 0.96f, 0.92f } },
    { 12.0f, 0x82B9F0, { 1.00f, 1.00f, 1.00f } },
    { 17.0f, 0xB4BEDC, { 1.00f, 0.96f, 0.90f } },
    { 18.6f, 0xFA825A, { 0.95f, 0.70f, 0.60f } },
    { 19.6f, 0x463264, { 0.55f, 0.48f, 0.66f } },
    { 21.0f, 0x101430, { 0.32f, 0.35f, 0.56f } },
    { 24.0f, 0x0C1028, { 0.30f, 0.34f, 0.55f } },
};
#define NKEYS ((int)(sizeof kKeys / sizeof kKeys[0]))

static float s_weatherTimer = 200.0f;

const char* sky_weather_name(int w)
{
    static const char* n[] = { "Clear", "Rain", "Fog" };
    return (w >= 0 && w < WX_COUNT) ? n[w] : "?";
}

void sky_set_weather(int w) { g.weather = clampi(w, 0, WX_COUNT - 1); s_weatherTimer = 240.0f; }

float sky_daylight(void)
{
    float s = sinf((g.timeOfDay - 6.0f) / 12.0f * PI_F);
    return clampf(s * 1.6f + 0.15f, 0.0f, 1.0f);
}

bool sky_is_night(void) { return g.timeOfDay < 6.0f || g.timeOfDay > 19.5f; }

void sky_update(float dt)
{
    g.timeOfDay += dt / 30.0f;
    if (g.timeOfDay >= 24.0f) g.timeOfDay -= 24.0f;
    s_weatherTimer -= dt;
    if (s_weatherTimer <= 0) {
        float r = rng_f(&g.rng);
        g.weather = r < 0.6f ? WX_CLEAR : (r < 0.85f ? WX_RAIN : WX_FOG);
        s_weatherTimer = rng_range(&g.rng, 90.0f, 200.0f);
    }
    float target = g.weather == WX_RAIN ? 1.0f : 0.0f;
    g.rain = approachf(g.rain, target, dt * 0.15f);
    float fogTarget = g.weather == WX_FOG ? 1.0f : 0.0f;
    g.weatherT = approachf(g.weatherT, fogTarget, dt * 0.1f);
}

void sky_env(Env* out, float drawDist)
{
    float h = g.timeOfDay;
    int i = 0;
    while (i < NKEYS - 2 && h >= kKeys[i + 1].h) i++;
    float t = (h - kKeys[i].h) / (kKeys[i + 1].h - kKeys[i].h);
    t = clampf(t, 0, 1);
    u32 sky = rgb_lerp(kKeys[i].sky, kKeys[i + 1].sky, t);
    float tint[3];
    for (int k = 0; k < 3; k++) tint[k] = lerpf(kKeys[i].t[k], kKeys[i + 1].t[k], t);

    // rain: grey, darker
    if (g.rain > 0) {
        sky = rgb_lerp(sky, rgb_mul(0x7A8088, 0.4f + 0.6f * sky_daylight()), g.rain * 0.7f);
        for (int k = 0; k < 3; k++) tint[k] *= 1.0f - 0.25f * g.rain;
    }
    // fog: milky
    float fogStart = drawDist * 0.45f, fogEnd = drawDist;
    if (g.rain > 0) { fogStart = lerpf(fogStart, drawDist * 0.25f, g.rain); fogEnd = lerpf(fogEnd, drawDist * 0.85f, g.rain); }
    if (g.weatherT > 0) {
        sky = rgb_lerp(sky, rgb_mul(0xB4B8BE, 0.35f + 0.65f * sky_daylight()), g.weatherT * 0.8f);
        fogStart = lerpf(fogStart, 12.0f, g.weatherT);
        fogEnd = lerpf(fogEnd, minf(drawDist, 90.0f), g.weatherT);
    }
    out->sky = sky;
    for (int k = 0; k < 3; k++) out->tint[k] = tint[k];
    out->fogStart = fogStart;
    out->fogEnd = fogEnd;
}
