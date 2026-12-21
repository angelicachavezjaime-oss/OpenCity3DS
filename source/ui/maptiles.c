// maptiles.c - see maptiles.h
#include "ui/maptiles.h"
#include "ui/text.h"
#include "world/city.h"
#include "engine/log.h"
#include <stdlib.h>
#include <string.h>

#define CACHE_N   28
#define PENDING_N 12
#define MAXFOOT   24

typedef struct { C3D_Tex tex; bool alloc, ready; s8 level; s16 tx, ty; u32 used; } Slot;
typedef struct { s8 level; s16 tx, ty; } Req;

static const float kMpp[MT_LEVELS] = { 8.0f, 4.0f, 2.0f, 1.0f };
static const int   kDim[MT_LEVELS] = { 1, 4, 8, 16 };
static const int   kPx[MT_LEVELS]  = { 256, 128, 128, 128 };

static bool  s_ok;
static GPU_TEXCOLOR s_fmt = GPU_RGB565;
static C3D_Tex s_l0;
static bool  s_l0ok;
static C3D_Tex s_l1[16];
static bool  s_l1ok[16];
static Slot  s_cache[CACHE_N];
static Req   s_pend[PENDING_N];
static int   s_npend;
static u32   s_frame = 1;
static u32*  s_canvas;            // RGB888 scratch, 256 x 256

// ------------------------------------------------------------------ palette (day; night is a draw tint)
#define C_SEA      0x6FA8D6
#define C_CANAL    0x7DB8E0
#define C_CASING   0xC7C2B8
#define C_SANDWALK 0xDCC896
#define C_ROAD     0xFFFFFF
#define C_LINE     0xF2C94C
#define C_BUILD    0xB9B4AC
#define C_TOWER    0xA9A7A6
#define C_PARKING  0xCBC9C5
#define C_YARD     0xB4A596
#define C_PATH     0xE6D8B8
#define C_ROCK     0x9AA08E
#define C_STRUCT   0xC2B9AE
#define C_TANK     0xD3D7DC
#define C_PIER     0xC39B70

static u32 ground_color(int d)
{
    switch (d) {
        case D_DOWNTOWN: return 0xDCD7CF;
        case D_MIDTOWN:  return 0xE4DFD5;
        case D_INDUSTRY: return 0xD2CDC4;
        case D_HARBOR:   return 0xCDD2D8;
        case D_BEACH:    return 0xF1E0AE;
        case D_SUBURBS:  return 0xD5E6C4;
        case D_PARK:     return 0xB6D8A0;
        default:         return 0xE0DCD4;
    }
}

// ------------------------------------------------------------------ canvas
typedef struct { u32* px; int n; float ox, oy, mpp; } Canvas;   // ox, oy: map-space origin

static void cv_fill(Canvas* c, float mx0, float my0, float mx1, float my1, u32 col, bool keep)
{
    float fx0 = (mx0 - c->ox) / c->mpp, fx1 = (mx1 - c->ox) / c->mpp;
    float fy0 = (my0 - c->oy) / c->mpp, fy1 = (my1 - c->oy) / c->mpp;
    int x0 = (int)ceilf(fx0 - 0.5f), x1 = (int)ceilf(fx1 - 0.5f);
    int y0 = (int)ceilf(fy0 - 0.5f), y1 = (int)ceilf(fy1 - 0.5f);
    // thin features never vanish: at least one texel when asked
    if (keep && x1 <= x0) { x0 = (int)floorf((fx0 + fx1) * 0.5f); x1 = x0 + 1; }
    if (keep && y1 <= y0) { y0 = (int)floorf((fy0 + fy1) * 0.5f); y1 = y0 + 1; }
    if (x0 < 0) x0 = 0;
    if (y0 < 0) y0 = 0;
    if (x1 > c->n) x1 = c->n;
    if (y1 > c->n) y1 = c->n;
    for (int y = y0; y < y1; y++) {
        u32* row = c->px + y * c->n;
        for (int x = x0; x < x1; x++) row[x] = col;
    }
}

// world rect (x, z) -> map space
static void wfill(Canvas* c, float x0, float z0, float x1, float z1, u32 col, bool keep)
{
    cv_fill(c, WORLD_MAX - x1, WORLD_MAX - z1, WORLD_MAX - x0, WORLD_MAX - z0, col, keep);
}

static void bake_cell_ground(Canvas* c, int cx, int cz, MapRect* fp)
{
    int d = city_district(cx, cz);
    if (d == D_SEA) return;
    float ox = cx * CELL, oz = cz * CELL;
    if (d == D_CANAL) {
        wfill(c, ox + ROADW, oz + ROADW, ox + CELL, oz + CELL, C_CANAL, false);
        return;
    }
    wfill(c, ox + ROADW, oz + ROADW, ox + CELL, oz + CELL, d == D_BEACH ? C_SANDWALK : C_CASING, false);
    wfill(c, ox + 15, oz + 15, ox + 61, oz + 61, ground_color(d), false);
    int n = city_cell_footprints(cx, cz, fp, MAXFOOT);
    for (int i = 0; i < n; i++) {
        const MapRect* r = &fp[i];
        u32 col;
        switch (r->kind) {
            case MAPK_POI:     col = rgb_lerp(r->color, C_BUILD, 0.35f); break;
            case MAPK_WATER:   col = C_CANAL; break;
            case MAPK_PARKING: col = C_PARKING; break;
            case MAPK_YARD:    col = C_YARD; break;
            case MAPK_PATH:    col = C_PATH; break;
            case MAPK_GREEN:   col = C_ROCK; break;
            case MAPK_STRUCT:  col = C_STRUCT; break;
            case MAPK_TANK:    col = C_TANK; break;
            default:           col = d == D_DOWNTOWN ? C_TOWER : C_BUILD; break;
        }
        wfill(c, r->x0, r->z0, r->x1, r->z1, col, r->kind == MAPK_PATH);
    }
}

static void bake_cell_roads(Canvas* c, int cx, int cz)
{
    if (city_district(cx, cz) == D_SEA) return;
    float ox = cx * CELL, oz = cz * CELL;
    // roads read better a little fatter when zoomed out
    float g = c->mpp >= 8.0f ? 3.0f : (c->mpp >= 4.0f ? 1.0f : 0.0f);
    wfill(c, ox - g, oz, ox + ROADW + g, oz + CELL, C_ROAD, true);           // north-south along the west edge
    wfill(c, ox + ROADW, oz - g, ox + CELL, oz + ROADW + g, C_ROAD, true);   // east-west along the south edge
    if (c->mpp <= 1.0f) {   // dashed center lines up close
        for (float t = 2.0f; t < CELL; t += 8.0f) {
            wfill(c, ox + 5.7f, oz + t, ox + 6.3f, oz + t + 4.0f, C_LINE, true);
            if (t > ROADW) wfill(c, ox + t, oz + 5.7f, ox + t + 4.0f, oz + 6.3f, C_LINE, true);
        }
    }
}

// bake the map-space square [ox, ox + n*mpp) x [oy, oy + n*mpp) into the canvas
static void bake_area(Canvas* c)
{
    int n = c->n;
    for (int i = 0; i < n * n; i++) c->px[i] = C_SEA;
    float span = n * c->mpp;
    // map -> world: x = W - mx, z = W - my
    float x0 = WORLD_MAX - (c->ox + span), x1 = WORLD_MAX - c->ox;
    float z0 = WORLD_MAX - (c->oy + span), z1 = WORLD_MAX - c->oy;
    int cx0 = clampi((int)floorf(x0 / CELL) - 1, 0, GRID - 1), cx1 = clampi((int)floorf(x1 / CELL) + 1, 0, GRID - 1);
    int cz0 = clampi((int)floorf(z0 / CELL) - 1, 0, GRID - 1), cz1 = clampi((int)floorf(z1 / CELL) + 1, 0, GRID - 1);
    MapRect fp[MAXFOOT];
    for (int cz = cz0; cz <= cz1; cz++)
        for (int cx = cx0; cx <= cx1; cx++) bake_cell_ground(c, cx, cz, fp);
    for (int cz = cz0; cz <= cz1; cz++)
        for (int cx = cx0; cx <= cx1; cx++) bake_cell_roads(c, cx, cz);
    float px0, pz0, px1, pz1;
    city_pier_box(&px0, &pz0, &px1, &pz1);
    wfill(c, px0, pz0, px1, pz1, C_PIER, true);
}

static inline u32 morton8(u32 x, u32 y)
{
    return (x & 1) | ((y & 1) << 1) | ((x & 2) << 1) | ((y & 2) << 2) | ((x & 4) << 2) | ((y & 4) << 3);
}

// swizzle the canvas into a PICA texture (8x8 tiles, Morton order, rows bottom-up)
static void upload(C3D_Tex* t, const Canvas* c)
{
    int n = c->n;
    for (int y = 0; y < n; y++) {
        u32 my = (u32)(n - 1 - y);
        u32 rowBase = (my >> 3) * (u32)(n >> 3) * 64u, iy = my & 7;
        const u32* src = c->px + y * n;
        if (s_fmt == GPU_RGB565) {
            u16* dst = (u16*)t->data;
            for (int x = 0; x < n; x++) {
                u32 v = src[x];
                dst[rowBase + ((u32)x >> 3) * 64u + morton8((u32)x & 7, iy)] =
                    (u16)(((v >> 8) & 0xF800) | ((v >> 5) & 0x07E0) | ((v >> 3) & 0x001F));
            }
        } else {
            u32* dst = (u32*)t->data;
            for (int x = 0; x < n; x++) dst[rowBase + ((u32)x >> 3) * 64u + morton8((u32)x & 7, iy)] = (src[x] << 8) | 0xFF;
        }
    }
    C3D_TexFlush(t);
}

static bool tex_new(C3D_Tex* t, int n)
{
    if (!C3D_TexInit(t, (u16)n, (u16)n, s_fmt)) return false;
    C3D_TexSetFilter(t, GPU_LINEAR, GPU_LINEAR);
    C3D_TexSetWrap(t, GPU_CLAMP_TO_EDGE, GPU_CLAMP_TO_EDGE);
    return true;
}

static void bake_tile(C3D_Tex* t, int level, int tx, int ty)
{
    Canvas c;
    c.px = s_canvas;
    c.n = kPx[level];
    c.mpp = kMpp[level];
    c.ox = tx * c.n * c.mpp;
    c.oy = ty * c.n * c.mpp;
    bake_area(&c);
    upload(t, &c);
}

// ------------------------------------------------------------------ API
bool maptiles_init(void)
{
    if (s_ok || s_canvas) return s_ok;
    if (text_probe_tex_ok(GPU_RGB565)) s_fmt = GPU_RGB565;
    else if (text_probe_tex_ok(GPU_RGBA8)) s_fmt = GPU_RGBA8;
    else { LOGW("map: no texture path works here; using the vector map"); return false; }
    s_canvas = (u32*)malloc(256 * 256 * sizeof(u32));
    if (!s_canvas) { LOGW("map: no memory for the canvas; using the vector map"); return false; }
    s_ok = true;
    return true;
}

void maptiles_bake_base(void)
{
    if (!s_ok) return;
    u64 t0 = svcGetSystemTick();
    if (!s_l0ok && tex_new(&s_l0, 256)) { bake_tile(&s_l0, MT_L0, 0, 0); s_l0ok = true; }
    for (int i = 0; i < 16; i++)
        if (!s_l1ok[i] && tex_new(&s_l1[i], 128)) { bake_tile(&s_l1[i], MT_L1, i & 3, i >> 2); s_l1ok[i] = true; }
    if (!s_l0ok) { s_ok = false; LOGW("map: overview texture failed; using the vector map"); return; }
    LOGI("map: base tiles (%s) baked in %.1f ms, linear free %lu KB", s_fmt == GPU_RGB565 ? "rgb565" : "rgba8",
         (double)((svcGetSystemTick() - t0) / (float)SYSCLOCK_ARM11 * 1000.0f), (unsigned long)(linearSpaceFree() / 1024));
}

bool  maptiles_ok(void) { return s_ok && s_l0ok; }
float maptiles_mpp(int level) { return kMpp[clampi(level, 0, MT_LEVELS - 1)]; }
int   maptiles_dim(int level) { return kDim[clampi(level, 0, MT_LEVELS - 1)]; }
int   maptiles_px(int level) { return kPx[clampi(level, 0, MT_LEVELS - 1)]; }

const C3D_Tex* maptiles_tile(int level, int tx, int ty)
{
    if (!maptiles_ok() || level < 0 || level >= MT_LEVELS) return NULL;
    int dim = kDim[level];
    if (tx < 0 || ty < 0 || tx >= dim || ty >= dim) return NULL;
    if (level == MT_L0) return &s_l0;
    if (level == MT_L1) return s_l1ok[ty * 4 + tx] ? &s_l1[ty * 4 + tx] : NULL;
    for (int i = 0; i < CACHE_N; i++) {
        Slot* sl = &s_cache[i];
        if (sl->ready && sl->level == level && sl->tx == tx && sl->ty == ty) { sl->used = s_frame; return &sl->tex; }
    }
    for (int i = 0; i < s_npend; i++) if (s_pend[i].level == level && s_pend[i].tx == tx && s_pend[i].ty == ty) return NULL;
    if (s_npend < PENDING_N) { s_pend[s_npend].level = (s8)level; s_pend[s_npend].tx = (s16)tx; s_pend[s_npend].ty = (s16)ty; s_npend++; }
    return NULL;
}

void maptiles_pump(float budgetMs)
{
    s_frame++;
    if (!maptiles_ok()) { s_npend = 0; return; }
    u64 t0 = svcGetSystemTick();
    int done = 0;
    while (s_npend > 0) {
        // never evict something drawn this frame or the last one
        int best = -1;
        u32 oldest = 0xFFFFFFFFu;
        for (int i = 0; i < CACHE_N; i++) {
            Slot* sl = &s_cache[i];
            if (!sl->ready) { best = i; break; }
            if (sl->used + 1 < s_frame && sl->used < oldest) { oldest = sl->used; best = i; }
        }
        Req r = s_pend[0];
        memmove(&s_pend[0], &s_pend[1], sizeof(Req) * (size_t)(s_npend - 1));
        s_npend--;
        if (best < 0) continue;
        Slot* sl = &s_cache[best];
        if (!sl->alloc) {
            if (!tex_new(&sl->tex, 128)) { LOGW("map: tile texture alloc failed"); s_npend = 0; return; }
            sl->alloc = true;
        }
        bake_tile(&sl->tex, r.level, r.tx, r.ty);
        sl->ready = true;
        sl->level = r.level;
        sl->tx = r.tx;
        sl->ty = r.ty;
        sl->used = s_frame;
        done++;
        if ((svcGetSystemTick() - t0) / (float)SYSCLOCK_ARM11 * 1000.0f > budgetMs) break;
    }
    (void)done;
}

void maptiles_stats(int* cached, int* cacheMax, int* kb, int* pending)
{
    int n = 0, bytes = 0, bpp = s_fmt == GPU_RGB565 ? 2 : 4;
    for (int i = 0; i < CACHE_N; i++) { if (s_cache[i].ready) n++; if (s_cache[i].alloc) bytes += 128 * 128 * bpp; }
    if (s_l0ok) bytes += 256 * 256 * bpp;
    for (int i = 0; i < 16; i++) if (s_l1ok[i]) bytes += 128 * 128 * bpp;
    if (cached) *cached = n;
    if (cacheMax) *cacheMax = CACHE_N;
    if (kb) *kb = bytes / 1024;
    if (pending) *pending = s_npend;
}

void maptiles_exit(void)
{
    for (int i = 0; i < CACHE_N; i++) if (s_cache[i].alloc) { C3D_TexDelete(&s_cache[i].tex); s_cache[i].alloc = s_cache[i].ready = false; }
    for (int i = 0; i < 16; i++) if (s_l1ok[i]) { C3D_TexDelete(&s_l1[i]); s_l1ok[i] = false; }
    if (s_l0ok) { C3D_TexDelete(&s_l0); s_l0ok = false; }
    free(s_canvas);
    s_canvas = NULL;
    s_ok = false;
}
