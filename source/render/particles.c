// particles.c - see particles.h
#include "render/particles.h"
#include "render/gfx3d.h"
#include <string.h>

#define MAX_PARTICLES 180

typedef struct {
    V3 pos, vel;
    float life, maxLife, size, spin;
    u32 color;
    u8 type, alive;
} Particle;

static Particle s_p[MAX_PARTICLES];
static int s_next;
static Rng s_rng = { 0x1234567u };

static const u32 kConfetti[] = { 0xFF4060, 0x40C0FF, 0xFFE040, 0x60FF80, 0xFF80FF, 0xFFA030 };

void particles_clear(void) { memset(s_p, 0, sizeof s_p); }

static Particle* alloc_p(void)
{
    for (int k = 0; k < MAX_PARTICLES; k++) {
        int i = (s_next + k) % MAX_PARTICLES;
        if (!s_p[i].alive) { s_next = i + 1; return &s_p[i]; }
    }
    // pool full: recycle the next one in round-robin order
    Particle* p = &s_p[s_next % MAX_PARTICLES];
    s_next++;
    return p;
}

void particles_burst(int type, V3 pos, V3 vel, int count, float spread)
{
    for (int i = 0; i < count; i++) {
        Particle* p = alloc_p();
        p->alive = 1;
        p->type = (u8)type;
        p->pos = pos;
        p->vel = v3(vel.x + rng_range(&s_rng, -spread, spread), vel.y + rng_range(&s_rng, -spread, spread) * 0.5f,
                    vel.z + rng_range(&s_rng, -spread, spread));
        p->spin = rng_range(&s_rng, -6, 6);
        switch (type) {
            case P_SMOKE:    p->maxLife = rng_range(&s_rng, 1.2f, 2.2f); p->size = 0.6f; p->color = 0x707070; p->vel.y += 1.2f; break;
            case P_SPARK:    p->maxLife = rng_range(&s_rng, 0.25f, 0.5f); p->size = 0.12f; p->color = 0xFFD060; break;
            case P_STAR:     p->maxLife = rng_range(&s_rng, 0.5f, 0.8f); p->size = 0.28f; p->color = 0xFFF060; p->vel.y += 2.5f; break;
            case P_CONFETTI: p->maxLife = rng_range(&s_rng, 1.5f, 2.6f); p->size = 0.16f;
                             p->color = kConfetti[rng_int(&s_rng, 6)]; p->vel.y += 4.0f; break;
            case P_SPLASH:   p->maxLife = rng_range(&s_rng, 0.4f, 0.8f); p->size = 0.18f; p->color = 0xB8E0FF; p->vel.y += 3.0f; break;
            case P_DUST:     p->maxLife = rng_range(&s_rng, 0.5f, 1.0f); p->size = 0.4f; p->color = 0xB0A088; p->vel.y += 0.6f; break;
            case P_EXHAUST:  p->maxLife = rng_range(&s_rng, 0.4f, 0.7f); p->size = 0.22f; p->color = 0x9A9A9A; p->vel.y += 0.4f; break;
            case P_WAKE:     p->maxLife = rng_range(&s_rng, 0.6f, 1.1f); p->size = 0.35f; p->color = 0xE8F4FF; break;
            default:         p->maxLife = 0.6f; p->size = 0.2f; p->color = 0xFFFFFF; break;
        }
        p->life = p->maxLife;
    }
}

void particles_spawn(int type, V3 pos, int count)
{
    float spread = (type == P_SPARK || type == P_CONFETTI || type == P_STAR) ? 3.0f : 0.8f;
    particles_burst(type, pos, v3(0, 0, 0), count, spread);
}

void particles_update(float dt)
{
    for (int i = 0; i < MAX_PARTICLES; i++) {
        Particle* p = &s_p[i];
        if (!p->alive) continue;
        p->life -= dt;
        if (p->life <= 0) { p->alive = 0; continue; }
        float grav = 0;
        switch (p->type) {
            case P_SPARK: case P_SPLASH: case P_STAR: grav = 9.0f; break;
            case P_CONFETTI: grav = 2.2f; p->vel.x *= 0.98f; p->vel.z *= 0.98f; break;
            case P_SMOKE: case P_DUST: case P_EXHAUST: p->size += dt * 0.9f; p->vel = v3_scale(p->vel, 0.97f); break;
            case P_WAKE: p->size += dt * 1.2f; break;
            default: break;
        }
        p->vel.y -= grav * dt;
        if (p->type == P_CONFETTI && p->vel.y < -1.2f) p->vel.y = -1.2f;
        p->pos = v3_madd(p->pos, p->vel, dt);
        if (p->pos.y < 0.02f && p->type != P_WAKE) { p->pos.y = 0.02f; p->vel.y = 0; p->vel.x *= 0.8f; p->vel.z *= 0.8f; }
    }
}

void particles_draw(void)
{
    const Cam* c = gfx3d_cam();
    for (int i = 0; i < MAX_PARTICLES; i++) {
        Particle* p = &s_p[i];
        if (!p->alive) continue;
        if (dist2d_sq(p->pos, c->pos) > 90.0f * 90.0f) continue;
        float s = p->size;
        if (p->type == P_STAR) s *= 0.6f + 0.4f * (p->life / p->maxLife);
        // grow in over the first instant and shrink away at the end instead of popping
        float born = clampf((p->maxLife - p->life) / 0.08f, 0, 1);
        float fade = clampf(p->life / (0.3f * p->maxLife), 0, 1);
        s *= (0.35f + 0.65f * born) * fade * (2.0f - fade);
        float a = p->spin * p->life;
        V3 r = v3_scale(v3_add(v3_scale(c->right, cosf(a)), v3_scale(c->up, sinf(a))), s);
        V3 u = v3_scale(v3_add(v3_scale(c->up, cosf(a)), v3_scale(c->right, -sinf(a))), s);
        u8 alpha = (p->type == P_SPARK || p->type == P_STAR || p->type == P_CONFETTI) ? A_GLOW : A_SOLID;
        if (p->type == P_WAKE) { r = v3(s, 0, 0); u = v3(0, 0, s); }
        dyn_quad(v3_sub(v3_sub(p->pos, r), u), v3_sub(v3_add(p->pos, r), u),
                 v3_add(v3_add(p->pos, r), u), v3_add(v3_sub(p->pos, r), u), p->color, alpha);
    }
}

int particles_alive(void)
{
    int n = 0;
    for (int i = 0; i < MAX_PARTICLES; i++) n += s_p[i].alive;
    return n;
}
