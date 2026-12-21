// models.c - see models.h
#include "render/models.h"
#include "render/mesh.h"
#include "engine/log.h"
#include <stdlib.h>
#include <string.h>

#define MODEL_CAP 720

static Model s_veh[VT_COUNT];

#define C_TIRE   0x202022
#define C_GLASS  0x2E3A4E
#define C_BUMPER 0x3A3C40
#define C_HEAD   0xFFF4D0
#define C_TAIL   0xFF2A2A

// ------------------------------------------------------------------ vehicle builders
static void wheels(MeshB* b, float W, float L, float wr, float inset)
{
    float zf = L * 0.5f - inset, zr = -L * 0.5f + inset;
    for (int i = 0; i < 4; i++) {
        float x = (i & 1) ? W * 0.5f - 0.12f : -W * 0.5f - 0.02f;
        float z = (i & 2) ? zf : zr;
        mb_box(b, x, 0.0f, z - wr, x + 0.14f, wr * 2.0f, z + wr, C_TIRE, A_SOLID, BF_SIDES | BF_TOP);
    }
}

static void lights(MeshB* b, float W, float L, float y)
{
    for (int s = -1; s <= 1; s += 2) {
        float x = s * (W * 0.5f - 0.32f);
        mb_box(b, x - 0.2f, y, L * 0.5f - 0.02f, x + 0.2f, y + 0.16f, L * 0.5f + 0.04f, C_HEAD, A_GLOW, BF_PZ | BF_TOP);
        mb_box(b, x - 0.2f, y, -L * 0.5f - 0.04f, x + 0.2f, y + 0.14f, -L * 0.5f + 0.02f, C_TAIL, A_GLOW, BF_NZ | BF_TOP);
    }
}

// cabin windows: dark quads on the 4 sides of a cabin box
static void windows(MeshB* b, float x0, float x1, float y0, float y1, float z0, float z1)
{
    float e = 0.03f;
    mb_quad(b, v3(x0 + 0.12f, y0, z1 + e), v3(x1 - 0.12f, y0, z1 + e), v3(x1 - 0.12f, y1, z1 + e), v3(x0 + 0.12f, y1, z1 + e), C_GLASS, A_SOLID);
    mb_quad(b, v3(x0 + 0.12f, y0, z0 - e), v3(x1 - 0.12f, y0, z0 - e), v3(x1 - 0.12f, y1, z0 - e), v3(x0 + 0.12f, y1, z0 - e), C_GLASS, A_SOLID);
    mb_quad(b, v3(x0 - e, y0, z0 + 0.15f), v3(x0 - e, y0, z1 - 0.15f), v3(x0 - e, y1, z1 - 0.15f), v3(x0 - e, y1, z0 + 0.15f), rgb_mul(C_GLASS, 1.2f), A_SOLID);
    mb_quad(b, v3(x1 + e, y0, z0 + 0.15f), v3(x1 + e, y0, z1 - 0.15f), v3(x1 + e, y1, z1 - 0.15f), v3(x1 + e, y1, z0 + 0.15f), rgb_mul(C_GLASS, 1.2f), A_SOLID);
}

static void build_car(MeshB* b, Model* m, int type, const VehDef* d)
{
    float L = d->length, W = d->width, H = d->height;
    float wr = (type == VT_SPORTS) ? 0.32f : (type == VT_VAN || type == VT_SWAT || type == VT_PICKUP) ? 0.42f : 0.36f;
    float y0 = wr * 0.7f;
    float yb = y0 + (H - y0) * (type == VT_SPORTS ? 0.5f : 0.45f);     // top of lower body
    float c0 = -L * 0.30f, c1 = L * 0.18f;                             // cabin z range
    switch (type) {
        case VT_COMPACT: c0 = -L * 0.33f; c1 = L * 0.22f; break;
        case VT_SPORTS:  c0 = -L * 0.22f; c1 = L * 0.10f; break;
        case VT_PICKUP:  c0 = -L * 0.02f; c1 = L * 0.26f; break;
        case VT_VAN: case VT_SWAT: c0 = -L * 0.5f; c1 = L * 0.30f; break;
        default: break;
    }
    // ---- paint
    m->paintStart = b->n;
    mb_box(b, -W * 0.5f, y0, -L * 0.5f, W * 0.5f, yb, L * 0.5f, 0xFFFFFF, A_SOLID, BF_ALL);
    mb_box(b, -W * 0.5f + 0.08f, yb, c0, W * 0.5f - 0.08f, H, c1, 0xFFFFFF, A_SOLID, BF_TOP | BF_PX | BF_NX);
    if (type == VT_SPORTS)   // rear spoiler
        mb_box(b, -W * 0.5f + 0.1f, yb + 0.25f, -L * 0.5f + 0.05f, W * 0.5f - 0.1f, yb + 0.32f, -L * 0.5f + 0.45f, 0xFFFFFF, A_SOLID, BF_ALL);
    if (type == VT_PICKUP) { // bed walls
        mb_box(b, -W * 0.5f, yb, -L * 0.5f, -W * 0.5f + 0.1f, yb + 0.45f, c0, 0xFFFFFF, A_SOLID, BF_ALL);
        mb_box(b, W * 0.5f - 0.1f, yb, -L * 0.5f, W * 0.5f, yb + 0.45f, c0, 0xFFFFFF, A_SOLID, BF_ALL);
        mb_box(b, -W * 0.5f, yb, -L * 0.5f, W * 0.5f, yb + 0.45f, -L * 0.5f + 0.1f, 0xFFFFFF, A_SOLID, BF_ALL);
    }
    m->paintCount = b->n - m->paintStart;
    // ---- details
    windows(b, -W * 0.5f + 0.08f, W * 0.5f - 0.08f, yb + 0.12f, H - 0.12f, c0, c1);
    mb_box(b, -W * 0.5f - 0.03f, y0 - 0.05f, L * 0.5f - 0.1f, W * 0.5f + 0.03f, y0 + 0.22f, L * 0.5f + 0.1f, C_BUMPER, A_SOLID, BF_ALL);
    mb_box(b, -W * 0.5f - 0.03f, y0 - 0.05f, -L * 0.5f - 0.1f, W * 0.5f + 0.03f, y0 + 0.22f, -L * 0.5f + 0.1f, C_BUMPER, A_SOLID, BF_ALL);
    wheels(b, W, L, wr, L * 0.2f);
    lights(b, W, L, yb - 0.3f);
    if (type == VT_TAXI)
        mb_box(b, -0.35f, H, -0.25f, 0.35f, H + 0.3f, 0.25f, 0xFFE060, A_GLOW, BF_ALL);
    if (type == VT_POLICE) {
        mb_box(b, -W * 0.5f - 0.02f, y0 + 0.15f, -L * 0.25f, W * 0.5f + 0.02f, yb - 0.05f, L * 0.25f, 0x2848A8, A_SOLID, BF_PX | BF_NX);
        mb_box(b, -0.6f, H, -0.18f, 0.6f, H + 0.08f, 0.18f, 0x202020, A_SOLID, BF_ALL);
    }
    if (type == VT_SWAT) {
        mb_box(b, -W * 0.5f - 0.02f, yb - 0.4f, -L * 0.45f, W * 0.5f + 0.02f, yb - 0.2f, L * 0.45f, 0xE8E8E8, A_SOLID, BF_PX | BF_NX);
        mb_box(b, -0.7f, H, -0.18f, 0.7f, H + 0.08f, 0.18f, 0x202020, A_SOLID, BF_ALL);
    }
    if (type == VT_VAN) // Zippy Parcel logo stripe
        mb_box(b, -W * 0.5f - 0.02f, yb + 0.3f, -L * 0.4f, W * 0.5f + 0.02f, yb + 0.6f, L * 0.1f, 0x2A62C8, A_SOLID, BF_PX | BF_NX);
}

static void build_bus(MeshB* b, Model* m, const VehDef* d)
{
    float L = d->length, W = d->width, H = d->height, wr = 0.5f, y0 = 0.35f;
    m->paintStart = b->n;
    mb_box(b, -W * 0.5f, y0, -L * 0.5f, W * 0.5f, H, L * 0.5f, 0xFFFFFF, A_SOLID, BF_ALL);
    m->paintCount = b->n - m->paintStart;
    for (int i = 0; i < 6; i++) {
        float z0 = -L * 0.42f + i * (L * 0.8f / 6.0f), z1 = z0 + L * 0.8f / 6.0f - 0.3f;
        for (int s = -1; s <= 1; s += 2) {
            float x = s * (W * 0.5f + 0.03f);
            mb_quad(b, v3(x, H * 0.5f, z0), v3(x, H * 0.5f, z1), v3(x, H - 0.4f, z1), v3(x, H - 0.4f, z0), C_GLASS, A_SOLID);
        }
    }
    mb_quad(b, v3(-W * 0.5f + 0.15f, H * 0.42f, L * 0.5f + 0.03f), v3(W * 0.5f - 0.15f, H * 0.42f, L * 0.5f + 0.03f),
            v3(W * 0.5f - 0.15f, H - 0.5f, L * 0.5f + 0.03f), v3(-W * 0.5f + 0.15f, H - 0.5f, L * 0.5f + 0.03f), C_GLASS, A_SOLID);
    mb_box(b, -W * 0.4f, H - 0.42f, L * 0.5f, W * 0.4f, H - 0.12f, L * 0.5f + 0.05f, 0xFF9020, A_GLOW, BF_PZ);
    mb_box(b, -W * 0.5f - 0.02f, y0 + 0.2f, -L * 0.5f, W * 0.5f + 0.02f, y0 + 0.5f, L * 0.5f, 0x3070C0, A_SOLID, BF_PX | BF_NX);
    wheels(b, W, L, wr, 1.6f);
    lights(b, W, L, 0.7f);
}

static void build_moto(MeshB* b, Model* m, const VehDef* d)
{
    float L = d->length;
    m->paintStart = b->n;
    mb_box(b, -0.18f, 0.45f, -0.55f, 0.18f, 0.8f, 0.6f, 0xFFFFFF, A_SOLID, BF_ALL);    // body
    mb_box(b, -0.2f, 0.7f, 0.45f, 0.2f, 1.05f, 0.75f, 0xFFFFFF, A_SOLID, BF_ALL);      // front cowl
    m->paintCount = b->n - m->paintStart;
    mb_box(b, -0.16f, 0.8f, -0.6f, 0.16f, 0.92f, 0.05f, 0x222222, A_SOLID, BF_ALL);     // seat
    mb_box(b, -0.35f, 1.05f, 0.62f, 0.35f, 1.1f, 0.68f, 0x606060, A_SOLID, BF_ALL);     // handlebar
    mb_box(b, -0.07f, 0.0f, L * 0.5f - 0.62f, 0.07f, 0.6f, L * 0.5f - 0.02f, C_TIRE, A_SOLID, BF_ALL);
    mb_box(b, -0.08f, 0.0f, -L * 0.5f + 0.02f, 0.08f, 0.6f, -L * 0.5f + 0.62f, C_TIRE, A_SOLID, BF_ALL);
    mb_box(b, -0.1f, 0.85f, 0.74f, 0.1f, 1.0f, 0.79f, C_HEAD, A_GLOW, BF_PZ | BF_TOP);
    mb_box(b, -0.08f, 0.7f, -0.62f, 0.08f, 0.8f, -0.58f, C_TAIL, A_GLOW, BF_NZ);
}

static void build_boat(MeshB* b, Model* m, const VehDef* d)
{
    float L = d->length, W = d->width;
    float zb = L * 0.5f - 1.4f;   // where the bow taper starts
    m->paintStart = b->n;
    mb_box(b, -W * 0.5f, -0.2f, -L * 0.5f, W * 0.5f, 0.7f, zb, 0xFFFFFF, A_SOLID, BF_SIDES | BF_BOTTOM);
    // bow: two slanted side quads + deck triangle
    V3 tip = v3(0, 0.75f, L * 0.5f), tipLow = v3(0, -0.2f, L * 0.5f - 0.3f);
    mb_quad_lit(b, v3(-W * 0.5f, -0.2f, zb), v3(-W * 0.5f, 0.7f, zb), tip, tipLow, 0xFFFFFF, A_SOLID);
    mb_quad_lit(b, v3(W * 0.5f, -0.2f, zb), v3(W * 0.5f, 0.7f, zb), tip, tipLow, 0xFFFFFF, A_SOLID);
    m->paintCount = b->n - m->paintStart;
    mb_flat(b, -W * 0.5f + 0.05f, -L * 0.5f + 0.05f, W * 0.5f - 0.05f, zb, 0.7f, 0xC8A878, A_SOLID);
    mb_tri(b, v3(-W * 0.5f, 0.7f, zb), v3(W * 0.5f, 0.7f, zb), tip, 0xC8A878, A_SOLID);
    mb_box(b, -W * 0.5f - 0.02f, 0.0f, -L * 0.5f, W * 0.5f + 0.02f, 0.25f, zb, 0x2A62C8, A_SOLID, BF_PX | BF_NX);
    // windshield + console
    mb_box(b, -W * 0.4f, 0.7f, 0.2f, W * 0.4f, 1.3f, 0.35f, C_GLASS, A_SOLID, BF_ALL);
    mb_box(b, -0.3f, 0.7f, -0.4f, 0.3f, 1.05f, 0.1f, 0x505050, A_SOLID, BF_NOBOTTOM);
    // outboard motor
    mb_box(b, -0.3f, 0.1f, -L * 0.5f - 0.6f, 0.3f, 1.2f, -L * 0.5f, 0x2A2A2A, A_SOLID, BF_ALL);
    mb_box(b, -0.1f, 0.85f, L * 0.5f - 0.05f, 0.1f, 1.0f, L * 0.5f + 0.05f, C_HEAD, A_GLOW, BF_ALL);
}

static void build_heli(MeshB* b, Model* m, const VehDef* d)
{
    (void)d;
    m->paintStart = b->n;
    mb_box(b, -0.9f, 0.6f, -1.2f, 0.9f, 2.2f, 1.6f, 0xFFFFFF, A_SOLID, BF_ALL);
    mb_box(b, -0.18f, 1.4f, -5.0f, 0.18f, 1.9f, -1.2f, 0xFFFFFF, A_SOLID, BF_ALL);
    mb_box(b, -0.05f, 1.6f, -5.2f, 0.05f, 2.9f, -4.5f, 0xFFFFFF, A_SOLID, BF_ALL);
    m->paintCount = b->n - m->paintStart;
    mb_box(b, -0.85f, 1.0f, 1.6f, 0.85f, 2.0f, 2.3f, C_GLASS, A_SOLID, BF_ALL);
    mb_box(b, -1.1f, 0.0f, -1.3f, -0.95f, 0.12f, 1.8f, 0x303030, A_SOLID, BF_ALL);
    mb_box(b, 0.95f, 0.0f, -1.3f, 1.1f, 0.12f, 1.8f, 0x303030, A_SOLID, BF_ALL);
    mb_box(b, -0.08f, 2.2f, -0.08f, 0.08f, 2.6f, 0.08f, 0x303030, A_SOLID, BF_SIDES);
    mb_box(b, -0.12f, 0.6f, 0.0f, 0.12f, 0.75f, 0.3f, 0xFF3030, A_GLOW, BF_ALL);
}

void models_init(void)
{
    static Vtx tmp[MODEL_CAP];
    for (int t = 0; t < VT_COUNT; t++) {
        MeshB b;
        mb_init(&b, tmp, MODEL_CAP);
        Model* m = &s_veh[t];
        const VehDef* d = veh_def(t);
        switch (t) {
            case VT_BUS:  build_bus(&b, m, d); break;
            case VT_MOTO: build_moto(&b, m, d); break;
            case VT_BOAT: build_boat(&b, m, d); break;
            case VT_HELI: build_heli(&b, m, d); break;
            default:      build_car(&b, m, t, d); break;
        }
        if (b.overflow) LOGW("model %d overflow", t);
        m->n = b.n;
        m->v = (Vtx*)malloc(sizeof(Vtx) * (size_t)b.n);
        if (m->v) memcpy(m->v, tmp, sizeof(Vtx) * (size_t)b.n);
        else m->n = 0;
    }
}

const Model* model_vehicle(int type) { return &s_veh[clampi(type, 0, VT_COUNT - 1)]; }

// ------------------------------------------------------------------ characters
static void part(const Mat34* root, V3 pivot, float pitch, float roll, V3 scl, u32 c, bool flash)
{
    Mat34 lp, w;
    mat34_trs(&lp, pivot, 0, pitch, roll, scl);
    mat34_mul(&w, root, &lp);
    dyn_box(&w, flash ? 0xFFFFFF : c, A_SOLID);
}

void draw_shadow(V3 pos, float r)
{
    dyn_flat_disc(v3(pos.x, pos.y + 0.03f, pos.z), r, 0x2E3034, A_SOLID);
}

void draw_spotlight(V3 pos, float r)
{
    dyn_flat_disc(v3(pos.x, pos.y + 0.05f, pos.z), r, 0xF8F0C0, A_GLOW);
}

void draw_person(const PersonPose* p)
{
    float s = p->scale > 0 ? p->scale : 1.0f;
    float lie = clampf(p->lie, 0, 1);
    float sit = clampf(p->sit, 0, 1);
    Mat34 root;
    mat34_trs(&root, v3(p->pos.x, p->pos.y + lie * 0.25f * s - sit * 0.35f * s, p->pos.z), p->yaw,
              p->lean - lie * (PI_F * 0.5f), 0, v3(s, s, s));
    if (p->shadow) draw_shadow(p->pos, 0.45f * s);

    float sw = sinf(p->walk) * p->walkAmt;
    bool fl = p->flash;
    if (p->lod) {
        part(&root, v3(0, 0.85f, 0), sit * -1.4f, 0, v3(0.42f, -0.85f, 0.24f), p->pants, fl);
        part(&root, v3(0, 0.85f, 0), 0, 0, v3(0.72f, 0.62f, 0.3f), p->jacket, fl);
        part(&root, v3(0, 1.47f, 0), 0, 0, v3(0.3f, 0.36f, 0.28f), p->skin, fl);
        return;
    }
    // legs (negative y scale = hang down from the hip)
    float legL = sit > 0.5f ? -1.45f : sw * 0.65f;
    float legR = sit > 0.5f ? -1.45f : -sw * 0.65f;
    part(&root, v3(-0.13f, 0.85f, 0), legL, 0, v3(0.2f, -0.85f, 0.22f), p->pants, fl);
    part(&root, v3(0.13f, 0.85f, 0), legR, 0, v3(0.2f, -0.85f, 0.22f), p->pants, fl);
    // torso + head
    part(&root, v3(0, 0.85f, 0), 0, 0, v3(0.5f, 0.62f, 0.3f), p->jacket, fl);
    part(&root, v3(0, 1.47f, 0), 0, 0, v3(0.3f, 0.3f, 0.28f), p->skin, fl);
    // eyes
    part(&root, v3(-0.07f, 1.6f, 0.141f), 0, 0, v3(0.05f, 0.05f, 0.01f), 0x101010, false);
    part(&root, v3(0.07f, 1.6f, 0.141f), 0, 0, v3(0.05f, 0.05f, 0.01f), 0x101010, false);
    // hair / hats
    switch (p->hat) {
        case 1: // cop cap
            part(&root, v3(0, 1.73f, 0), 0, 0, v3(0.33f, 0.1f, 0.31f), p->hatColor, fl);
            part(&root, v3(0, 1.73f, 0.16f), 0, 0, v3(0.3f, 0.03f, 0.14f), 0x111111, fl);
            break;
        case 2: // beanie
            part(&root, v3(0, 1.68f, 0), 0, 0, v3(0.33f, 0.16f, 0.31f), p->hatColor, fl);
            break;
        case 3: // captain hat
            part(&root, v3(0, 1.74f, 0), 0, 0, v3(0.42f, 0.05f, 0.4f), p->hatColor, fl);
            part(&root, v3(0, 1.77f, 0), 0, 0, v3(0.3f, 0.16f, 0.28f), p->hatColor, fl);
            part(&root, v3(0, 1.82f, 0.145f), 0, 0, v3(0.12f, 0.06f, 0.01f), 0xE8C040, false);
            break;
        case 4: // helmet
            part(&root, v3(0, 1.62f, 0), 0, 0, v3(0.36f, 0.24f, 0.34f), p->hatColor, fl);
            break;
        default:
            part(&root, v3(0, 1.72f, -0.01f), 0, 0, v3(0.32f, 0.09f, 0.3f), p->hair, fl);
            part(&root, v3(0, 1.5f, -0.13f), 0, 0, v3(0.32f, 0.22f, 0.04f), p->hair, fl);
            break;
    }
    // arms
    float up = clampf(p->armsUp, 0, 1);
    float armL = -sw * 0.7f - up * 2.7f - sit * 0.9f;
    float armR = sw * 0.7f - clampf(p->punch, 0, 1) * 1.55f - up * 2.7f - sit * 0.9f;
    part(&root, v3(-0.33f, 1.42f, 0), armL, 0.08f, v3(0.14f, -0.6f, 0.14f), p->jacket, fl);
    part(&root, v3(0.33f, 1.42f, 0), armR, -0.08f, v3(0.14f, -0.6f, 0.14f), p->jacket, fl);
    // held weapon at the right hand
    if (p->held != W_FISTS) {
        Mat34 arm, lp, w;
        mat34_trs(&lp, v3(0.33f, 1.42f, 0), 0, armR, -0.08f, v3(1, 1, 1));
        mat34_mul(&arm, &root, &lp);
        Mat34 wl;
        switch (p->held) {
            case W_BAT:      mat34_trs(&wl, v3(0, -0.55f, 0.02f), 0, 0, 0, v3(0.09f, -0.85f, 0.09f)); break;
            case W_BATON:    mat34_trs(&wl, v3(0, -0.55f, 0.02f), 0, 0, 0, v3(0.07f, -0.6f, 0.07f)); break;
            case W_CONFETTI: mat34_trs(&wl, v3(0, -0.62f, -0.1f), 0, -PI_F * 0.5f, 0, v3(0.2f, 0.55f, 0.2f)); break;
            default:         mat34_trs(&wl, v3(0, -0.62f, 0.0f), 0, -PI_F * 0.5f, 0, v3(0.1f, 0.32f, 0.14f)); break;
        }
        mat34_mul(&w, &arm, &wl);
        dyn_box(&w, fl ? 0xFFFFFF : weapon_def(p->held)->color, p->held == W_BATON ? A_GLOW : A_SOLID);
    }
}

// ------------------------------------------------------------------ vehicles
void draw_vehicle(const Vehicle* v, bool lod)
{
    const VehDef* d = veh_def(v->type);
    const Model* m = model_vehicle(v->type);
    if (!m->n) return;
    Mat34 M;
    mat34_trs(&M, v3(v->pos.x, v->pos.y + v->bounce, v->pos.z), v->yaw, v->pitch, v->roll, v3(1, 1, 1));

    // ground shadow (not for things in the air or on water)
    if (!d->air && !d->water) {
        V3 f = heading_fwd(v->yaw), r = heading_right(v->yaw);
        float gy = v->groundY + 0.04f;
        float hl = d->length * 0.5f + 0.1f, hw = d->width * 0.5f + 0.1f;
        V3 c = v3(v->pos.x, gy, v->pos.z);
        dyn_quad(v3(c.x + f.x * hl + r.x * hw, gy, c.z + f.z * hl + r.z * hw),
                 v3(c.x + f.x * hl - r.x * hw, gy, c.z + f.z * hl - r.z * hw),
                 v3(c.x - f.x * hl - r.x * hw, gy, c.z - f.z * hl - r.z * hw),
                 v3(c.x - f.x * hl + r.x * hw, gy, c.z - f.z * hl + r.z * hw), 0x2E3034, A_SOLID);
    }

    float shade = v->wrecked ? 0.3f : 0.7f + 0.3f * clampf(v->health / d->health, 0, 1);
    u32 paint = v->wrecked ? 0x505050 : v->paint;
    dyn_mesh(m->v, m->n, &M, paint, m->paintStart, m->paintCount, shade, -1);

    if (lod) return;
    // flashing lightbars
    if ((v->type == VT_POLICE || v->type == VT_SWAT) && !v->wrecked) {
        bool ph = v->siren && fmodf(v->sirenT, 0.5f) < 0.25f;
        Mat34 lp, w;
        mat34_trs(&lp, v3(-0.32f, d->height + 0.08f, 0), 0, 0, 0, v3(0.5f, 0.16f, 0.3f));
        mat34_mul(&w, &M, &lp);
        dyn_box(&w, v->siren ? (ph ? 0xFF2020 : 0x501010) : 0x802020, A_GLOW);
        mat34_trs(&lp, v3(0.32f, d->height + 0.08f, 0), 0, 0, 0, v3(0.5f, 0.16f, 0.3f));
        mat34_mul(&w, &M, &lp);
        dyn_box(&w, v->siren ? (ph ? 0x101050 : 0x2040FF) : 0x202080, A_GLOW);
    }
    if (v->type == VT_HELI) {
        float a = v->t * 22.0f;
        for (int i = 0; i < 2; i++) {
            Mat34 lp, w;
            mat34_trs(&lp, v3(0, 2.62f, 0), a + i * PI_F * 0.5f, 0, 0, v3(0.25f, 0.06f, 9.0f));
            mat34_mul(&w, &M, &lp);
            dyn_box(&w, 0x202020, A_SOLID);
        }
    }
    // a visible driver for AI cars (head + shoulders through the windows)
    if (v->hasDriver && !v->playerIn && d->height > 1.0f && v->type != VT_MOTO && v->type != VT_HELI) {
        Mat34 lp, w;
        float sy = d->height - 0.62f;
        mat34_trs(&lp, v3(-0.38f, sy - 0.35f, 0.15f), 0, 0, 0, v3(0.45f, 0.4f, 0.3f));
        mat34_mul(&w, &M, &lp);
        dyn_box(&w, v->type == VT_POLICE || v->type == VT_SWAT ? 0x283C78 : 0x6A5A8A, A_SOLID);
        mat34_trs(&lp, v3(-0.38f, sy + 0.05f, 0.15f), 0, 0, 0, v3(0.26f, 0.26f, 0.24f));
        mat34_mul(&w, &M, &lp);
        dyn_box(&w, 0xD8A880, A_SOLID);
    }
}

// ------------------------------------------------------------------ props
void draw_marker(V3 pos, u32 color, float t, int shape)
{
    dyn_flat_disc(v3(pos.x, pos.y + 0.08f, pos.z), 1.5f + 0.15f * sinf(t * 4.0f), rgb_mul(color, 0.85f), A_GLOW);
    float bob = 2.2f + 0.25f * sinf(t * 3.0f);
    Mat34 m;
    switch (shape) {
        case 1:  mat34_trs(&m, v3(pos.x, pos.y + bob, pos.z), t * 2.0f, 0, 0, v3(0.7f, 0.7f, 0.7f)); dyn_box(&m, color, A_GLOW); break;
        case 2:
            mat34_trs(&m, v3(pos.x, pos.y + bob, pos.z), t * 1.5f, 0, 0, v3(0.8f, 0.6f, 0.8f)); dyn_box(&m, color, A_GLOW);
            mat34_trs(&m, v3(pos.x, pos.y + bob + 0.6f, pos.z), t * 1.5f + 0.785f, 0, 0, v3(0.6f, 0.4f, 0.6f)); dyn_box(&m, rgb_mul(color, 0.7f), A_GLOW);
            break;
        case 3:
            mat34_trs(&m, v3(pos.x, pos.y, pos.z), 0, 0, 0, v3(0.08f, 3.2f, 0.08f)); dyn_box(&m, 0xE0E0E0, A_SOLID);
            mat34_trs(&m, v3(pos.x + 0.5f, pos.y + 2.4f, pos.z), 0, 0, sinf(t * 5) * 0.1f, v3(1.0f, 0.7f, 0.05f)); dyn_box(&m, color, A_GLOW);
            break;
        default:
            mat34_trs(&m, v3(pos.x, pos.y + bob, pos.z), t * 2.0f, 0, 0.785f, v3(0.6f, 0.6f, 0.6f)); dyn_box(&m, color, A_GLOW);
            break;
    }
}

void draw_crate(V3 pos, float yaw, float size, u32 color)
{
    Mat34 m;
    mat34_trs(&m, pos, yaw, 0, 0, v3(size, size, size));
    dyn_box(&m, color, A_SOLID);
    mat34_trs(&m, v3(pos.x, pos.y + size * 0.45f, pos.z), yaw, 0, 0, v3(size * 1.02f, size * 0.1f, size * 1.02f));
    dyn_box(&m, rgb_mul(color, 0.6f), A_SOLID);
}

void draw_tape(V3 pos, float t)
{
    Mat34 m;
    float y = pos.y + 0.8f + 0.15f * sinf(t * 3.0f);
    mat34_trs(&m, v3(pos.x, y, pos.z), t * 2.5f, 0, 0, v3(0.55f, 0.36f, 0.12f));
    dyn_box(&m, 0x303038, A_SOLID);
    mat34_trs(&m, v3(pos.x, y + 0.08f, pos.z), t * 2.5f, 0, 0, v3(0.45f, 0.18f, 0.13f));
    dyn_box(&m, 0xFF70C0, A_GLOW);
    draw_shadow(pos, 0.3f);
}
