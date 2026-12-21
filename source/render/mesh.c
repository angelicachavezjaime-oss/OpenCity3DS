// mesh.c - see mesh.h
#include "render/mesh.h"
#include <math.h>

// light comes from the upper south-east; baked into vertex colors
static const V3 kLight = { 0.42f, 0.78f, -0.46f };

void mb_init(MeshB* b, Vtx* buf, int cap)
{
    b->v = buf;
    b->n = 0;
    b->cap = cap;
    b->overflow = false;
    b->ox = b->oy = b->oz = 0.0f;
}

float mb_shade(V3 n)
{
    n = v3_norm(n);
    if (n.y > 0.9f) return 1.0f;
    if (n.y < -0.9f) return 0.5f;
    float d = v3_dot(n, kLight);
    if (d < 0) d = 0;
    return 0.62f + 0.38f * d + 0.12f * (n.y > 0 ? n.y : 0);
}

static inline void put(MeshB* b, V3 p, u32 rgb, u8 a)
{
    Vtx* v = &b->v[b->n++];
    v->x = p.x - b->ox;
    v->y = p.y - b->oy;
    v->z = p.z - b->oz;
    v->r = (u8)rgb_r(rgb);
    v->g = (u8)rgb_g(rgb);
    v->b = (u8)rgb_b(rgb);
    v->a = a;
}

void mb_tri(MeshB* b, V3 a, V3 c, V3 d, u32 rgb, u8 alpha)
{
    if (b->n + 3 > b->cap) { b->overflow = true; return; }
    put(b, a, rgb, alpha);
    put(b, c, rgb, alpha);
    put(b, d, rgb, alpha);
}

void mb_quad(MeshB* b, V3 a, V3 c, V3 d, V3 e, u32 rgb, u8 alpha)
{
    if (b->n + 6 > b->cap) { b->overflow = true; return; }
    put(b, a, rgb, alpha); put(b, c, rgb, alpha); put(b, d, rgb, alpha);
    put(b, a, rgb, alpha); put(b, d, rgb, alpha); put(b, e, rgb, alpha);
}

void mb_quad_lit(MeshB* b, V3 a, V3 c, V3 d, V3 e, u32 rgb, u8 alpha)
{
    V3 n = v3_cross(v3_sub(c, a), v3_sub(d, a));
    // make the normal point "outward-ish": we do not know the side, so use
    // the more lit of the two orientations for upward faces and keep sides symmetric
    if (n.y < 0) n = v3_scale(n, -1.0f);
    float s = alpha == A_GLOW ? 1.0f : mb_shade(n);
    mb_quad(b, a, c, d, e, rgb_mul(rgb, s), alpha);
}

void mb_box(MeshB* b, float x0, float y0, float z0, float x1, float y1, float z1,
            u32 rgb, u8 alpha, int faces)
{
    bool glow = alpha == A_GLOW;
    if (faces & BF_TOP)
        mb_quad(b, v3(x0, y1, z0), v3(x1, y1, z0), v3(x1, y1, z1), v3(x0, y1, z1),
                glow ? rgb : rgb_mul(rgb, mb_shade(v3(0, 1, 0))), alpha);
    if (faces & BF_BOTTOM)
        mb_quad(b, v3(x0, y0, z0), v3(x0, y0, z1), v3(x1, y0, z1), v3(x1, y0, z0),
                glow ? rgb : rgb_mul(rgb, mb_shade(v3(0, -1, 0))), alpha);
    if (faces & BF_PX)
        mb_quad(b, v3(x1, y0, z0), v3(x1, y1, z0), v3(x1, y1, z1), v3(x1, y0, z1),
                glow ? rgb : rgb_mul(rgb, mb_shade(v3(1, 0, 0))), alpha);
    if (faces & BF_NX)
        mb_quad(b, v3(x0, y0, z1), v3(x0, y1, z1), v3(x0, y1, z0), v3(x0, y0, z0),
                glow ? rgb : rgb_mul(rgb, mb_shade(v3(-1, 0, 0))), alpha);
    if (faces & BF_PZ)
        mb_quad(b, v3(x1, y0, z1), v3(x1, y1, z1), v3(x0, y1, z1), v3(x0, y0, z1),
                glow ? rgb : rgb_mul(rgb, mb_shade(v3(0, 0, 1))), alpha);
    if (faces & BF_NZ)
        mb_quad(b, v3(x0, y0, z0), v3(x0, y1, z0), v3(x1, y1, z0), v3(x1, y0, z0),
                glow ? rgb : rgb_mul(rgb, mb_shade(v3(0, 0, -1))), alpha);
}

void mb_flat(MeshB* b, float x0, float z0, float x1, float z1, float y, u32 rgb, u8 alpha)
{
    mb_quad(b, v3(x0, y, z0), v3(x1, y, z0), v3(x1, y, z1), v3(x0, y, z1), rgb, alpha);
}

void mb_cyl(MeshB* b, float cx, float cz, float r, float y0, float y1, int sides,
            u32 rgb, u8 alpha, bool cap)
{
    for (int i = 0; i < sides; i++) {
        float a0 = TAU_F * i / sides, a1 = TAU_F * (i + 1) / sides;
        V3 p0 = v3(cx + cosf(a0) * r, y0, cz + sinf(a0) * r);
        V3 p1 = v3(cx + cosf(a1) * r, y0, cz + sinf(a1) * r);
        float am = (a0 + a1) * 0.5f;
        u32 c = alpha == A_GLOW ? rgb : rgb_mul(rgb, mb_shade(v3(cosf(am), 0, sinf(am))));
        mb_quad(b, p0, v3(p0.x, y1, p0.z), v3(p1.x, y1, p1.z), p1, c, alpha);
        if (cap) mb_tri(b, v3(cx, y1, cz), v3(p0.x, y1, p0.z), v3(p1.x, y1, p1.z), rgb, alpha);
    }
}

void mb_cone(MeshB* b, float cx, float cz, float r, float y0, float y1, int sides, u32 rgb)
{
    for (int i = 0; i < sides; i++) {
        float a0 = TAU_F * i / sides, a1 = TAU_F * (i + 1) / sides;
        float am = (a0 + a1) * 0.5f;
        u32 c = rgb_mul(rgb, mb_shade(v3(cosf(am), 0.6f, sinf(am))));
        mb_tri(b, v3(cx + cosf(a0) * r, y0, cz + sinf(a0) * r), v3(cx, y1, cz),
               v3(cx + cosf(a1) * r, y0, cz + sinf(a1) * r), c, A_SOLID);
    }
}

void mb_roof(MeshB* b, float x0, float z0, float x1, float z1, float y0, float y1,
             bool ridgeAlongX, u32 roofRgb, u32 gableRgb)
{
    if (ridgeAlongX) {
        float zm = (z0 + z1) * 0.5f;
        // two slopes
        mb_quad(b, v3(x0, y0, z0), v3(x1, y0, z0), v3(x1, y1, zm), v3(x0, y1, zm), rgb_mul(roofRgb, 0.80f), A_SOLID);
        mb_quad(b, v3(x0, y0, z1), v3(x1, y0, z1), v3(x1, y1, zm), v3(x0, y1, zm), rgb_mul(roofRgb, 0.97f), A_SOLID);
        // gables
        mb_tri(b, v3(x0, y0, z0), v3(x0, y0, z1), v3(x0, y1, zm), rgb_mul(gableRgb, mb_shade(v3(-1, 0, 0))), A_SOLID);
        mb_tri(b, v3(x1, y0, z0), v3(x1, y0, z1), v3(x1, y1, zm), rgb_mul(gableRgb, mb_shade(v3(1, 0, 0))), A_SOLID);
    } else {
        float xm = (x0 + x1) * 0.5f;
        mb_quad(b, v3(x0, y0, z0), v3(x0, y0, z1), v3(xm, y1, z1), v3(xm, y1, z0), rgb_mul(roofRgb, 0.83f), A_SOLID);
        mb_quad(b, v3(x1, y0, z0), v3(x1, y0, z1), v3(xm, y1, z1), v3(xm, y1, z0), rgb_mul(roofRgb, 0.98f), A_SOLID);
        mb_tri(b, v3(x0, y0, z0), v3(x1, y0, z0), v3(xm, y1, z0), rgb_mul(gableRgb, mb_shade(v3(0, 0, -1))), A_SOLID);
        mb_tri(b, v3(x0, y0, z1), v3(x1, y0, z1), v3(xm, y1, z1), rgb_mul(gableRgb, mb_shade(v3(0, 0, 1))), A_SOLID);
    }
}

// ramp: rises from 0 to h along direction dir (0:+x 1:-x 2:+z 3:-z)
void mb_wedge(MeshB* b, float x0, float z0, float x1, float z1, float h, int dir, u32 rgb)
{
    V3 p[4] = { v3(x0, 0, z0), v3(x1, 0, z0), v3(x1, 0, z1), v3(x0, 0, z1) };
    float hy[4];
    for (int i = 0; i < 4; i++) {
        float t;
        switch (dir) {
            case 0:  t = (p[i].x - x0) / (x1 - x0); break;
            case 1:  t = (x1 - p[i].x) / (x1 - x0); break;
            case 2:  t = (p[i].z - z0) / (z1 - z0); break;
            default: t = (z1 - p[i].z) / (z1 - z0); break;
        }
        hy[i] = t * h;
    }
    V3 q[4];
    for (int i = 0; i < 4; i++) q[i] = v3(p[i].x, hy[i], p[i].z);
    mb_quad(b, q[0], q[1], q[2], q[3], rgb_mul(rgb, 0.95f), A_SOLID);
    // side walls (only where height > 0)
    for (int i = 0; i < 4; i++) {
        int j = (i + 1) & 3;
        if (hy[i] > 0.01f || hy[j] > 0.01f)
            mb_quad(b, p[i], q[i], q[j], p[j], rgb_mul(rgb, 0.7f), A_SOLID);
    }
}
