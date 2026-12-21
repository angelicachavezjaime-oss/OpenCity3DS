// city.c - see city.h
#include "world/city.h"
#include "render/gfx3d.h"
#include "render/mesh.h"
#include "engine/log.h"
#include <stdlib.h>
#include <string.h>

#define SEED        0x5EA5u
#define SLOT_VERTS  3600
#define MAX_SLOTS   76
#define MAX_CELL_BOXES 64
#define SW_Y        0.06f      // sidewalk / block ground height

// ------------------------------------------------------------------ palettes
#define C_ROAD     0x34363C
#define C_SIDEWALK 0xA8A8A2
#define C_MARK_Y   0xE6C83C
#define C_MARK_W   0xE6E6E6
#define C_WALL     0x8C8C88
#define C_RAIL     0x6E7078
#define C_WATER    0x2A6A9A
#define C_CANAL    0x2C6488
#define C_WIN_LIT  0xF0D896
#define C_WIN_DARK 0x46556E
#define C_TRUNK    0x6E4A2E
#define C_POLE     0x6E7078
#define C_LAMP     0xFFE6A0

static const u32 kGlass[]     = { 0x7FA3C0, 0x5E7FA0, 0x9AA8B8, 0x6E9488, 0xA89070, 0x7088B0, 0x8898A8, 0xB0B8C0 };
static const u32 kBrick[]     = { 0xA85A48, 0xC8A884, 0x9696A0, 0xBE7A5A, 0xDCC8A0, 0x8C6E5A, 0xB4B4A0, 0xC89070 };
static const u32 kPastel[]    = { 0xE6D2B4, 0xC8DCE6, 0xF0C8C8, 0xD2E6C8, 0xFAF0D2, 0xE6C8E6 };
static const u32 kRoof[]      = { 0x963C32, 0x5A5A64, 0x465A82, 0x785032 };
static const u32 kContainer[] = { 0xC83C32, 0x326EBE, 0x3CA05A, 0xDCAA32, 0xAA50A0, 0x50A0A0 };
static const u32 kKiosk[]     = { 0xF06060, 0x50B0F0, 0xF0D040, 0x60D080, 0xF090C0 };
static const u32 kLeaf[]      = { 0x3C8C3C, 0x4E9A46, 0x2E7A3A, 0x5AA048 };
#define PICK(arr, r) arr[rng_int(r, (int)(sizeof(arr) / sizeof(arr[0])))]

// ------------------------------------------------------------------ static tables
static const PoiDef kPoi[POI_COUNT] = {
    [POI_DEPOT]     = { "Zippy Parcel Depot", "Where it all went wrong.", 13, 7, 9, 0xE8B04A, 0xFF8A20 },
    [POI_SAFEHOUSE] = { "The Kestrel Nest", "Safehouse: save, heal, park a car.", 20, 7, 8, 0x7C8FA8, 0x50E0FF },
    [POI_MART]      = { "Vesper Mart", "Gadgets, gear and questionable toys.", 16, 9, 7, 0xD06090, 0xFF60C0 },
    [POI_SPRAY]     = { "Spray Away", "Drive in: new paint, heat gone. $100", 9, 19, 7, 0x60A060, 0x80FF60 },
    [POI_CLINIC]    = { "Sunny Side Clinic", "Full health for $50.", 18, 21, 10, 0xE8E8E0, 0x60FF90 },
    [POI_PRECINCT]  = { "Vesper PD Precinct 3", "Where nabbed folks end up.", 24, 10, 12, 0x4A6FA8, 0x60A0FF },
    [POI_CASINO]    = { "The Lucky Lobster", "Hi-Lo cards. House always wins-ish.", 17, 15, 26, 0xB03030, 0xFFD040 },
    [POI_BANK]      = { "Vesper Savings & Loan", "Very secure. Probably.", 15, 17, 30, 0xC8C0A0, 0xFFF0A0 },
    [POI_PEARL]     = { "Auntie Pearl's Noodles", "Best broth on the boardwalk.", 16, 3, 5, 0xF0A040, 0xFF5050 },
    [POI_HQ]        = { "Tidewater Warehouse 9", "Corvina's harbor office.", 4, 4, 14, 0x506070, 0x40C0C0 },
    [POI_SCRAPYARD] = { "Chrome Gulls Scrapyard", "Keep out. Seriously.", 3, 12, 6, 0x806040, 0xC0C0C0 },
    [POI_DOCK]      = { "Harbor Pier", "Boats tied up at the end.", 6, 3, 4, 0x8A6A4A, 0x40A0FF },
    [POI_RACE]      = { "Grand Loop Start", "Street race. $100 entry.", 21, 12, 6, 0x303030, 0xFFFFFF },
};

// ramps: road 0 = NS road (local x 0..12), road 1 = EW road (local z 0..12);
// a..b = extent along the road; the ramp covers only the lane of its direction.
static const struct { s8 cx, cz, road; float a, b, h; s8 dir; } kRampDef[] = {
    { 14, 12, 0, 22, 34, 2.4f, 2 },
    { 25, 15, 1, 22, 34, 2.4f, 0 },
    {  8, 10, 0, 34, 46, 2.6f, 3 },
    { 19, 26, 1, 34, 46, 2.2f, 1 },
    { 12, 22, 0, 22, 34, 2.8f, 2 },
    { 28,  6, 1, 22, 34, 2.4f, 0 },
};
#define NUM_RAMPS ((int)(sizeof kRampDef / sizeof kRampDef[0]))
static Ramp s_ramps[NUM_RAMPS];

// pier south of cell (6,3), world coordinates
#define PIER_X0 404.0f
#define PIER_X1 412.0f
#define PIER_Z0 168.0f
#define PIER_Z1 192.0f

// ------------------------------------------------------------------ collision tables
static Box* s_boxes;
static int  s_boxCount, s_boxCap;
static int  s_cellStart[GRID * GRID];
static u8   s_cellN[GRID * GRID];
static int  s_buildNext;

// ------------------------------------------------------------------ streaming
typedef struct { s16 cx, cz; int first, nLow, nAll; u32 used; bool ready; } Slot;
static Slot s_slot[MAX_SLOTS];
static s8   s_cellSlot[GRID][GRID];
static u32  s_need[GRID][GRID];
static u32  s_frame = 10;

// ------------------------------------------------------------------ districts
int city_district(int cx, int cz)
{
    if (cx < 0 || cz < 0 || cx >= GRID || cz >= GRID || cz < LAND_Z0) return D_SEA;
    if (cx == 11) return D_CANAL;
    if (cz <= 5 && cx <= 10) return D_HARBOR;
    if (cz <= 4 && cx >= 12) return D_BEACH;
    if (cx <= 10 && cz >= 6 && cz <= 17) return D_INDUSTRY;
    if (cx <= 10 && cz >= 21) return D_PARK;
    if (cx >= 13 && cx <= 21 && cz >= 10 && cz <= 19) return D_DOWNTOWN;
    if (cx >= 22 && cz >= 12) return D_SUBURBS;
    if (cx >= 12 && cz >= 24) return D_SUBURBS;
    return D_MIDTOWN;
}

int city_district_at(float x, float z) { return city_district((int)floorf(x / CELL), (int)floorf(z / CELL)); }
bool city_cell_land(int cx, int cz) { return city_district(cx, cz) != D_SEA; }

const char* city_district_name(int d)
{
    static const char* n[D_COUNT] = { "Open Sea", "Harbor Docks", "Boardwalk Beach", "Rustline Yards",
                                      "Downtown Vesper", "Midtown", "Maple Hollow", "Lantern Hill Park", "Old Canal" };
    return (d >= 0 && d < D_COUNT) ? n[d] : "?";
}

u32 city_district_color(int d)
{
    static const u32 c[D_COUNT] = { 0x1E4A78, 0x7A8088, 0xE2CC94, 0x6A625A, 0x5A6E90, 0x8C8478, 0x78AA64, 0x4E9446, 0x2C6488 };
    return (d >= 0 && d < D_COUNT) ? c[d] : 0;
}

static int poi_for_cell(int cx, int cz)
{
    for (int i = 0; i < POI_COUNT; i++) if (kPoi[i].cx == cx && kPoi[i].cz == cz) return i;
    return -1;
}

const PoiDef* city_poi(int id) { return (id >= 0 && id < POI_COUNT) ? &kPoi[id] : NULL; }

V3 city_poi_door(int id)
{
    const PoiDef* p = city_poi(id);
    if (!p) return v3(0, 0, 0);
    if (id == POI_DOCK) return v3((PIER_X0 + PIER_X1) * 0.5f, 0, PIER_Z0 + 5.0f);
    if (id == POI_RACE) return v3(p->cx * CELL + 6.0f, 0, p->cz * CELL + 24.0f);
    return v3(p->cx * CELL + 16.5f, 0, p->cz * CELL + 38.0f);
}

int city_poi_at(V3 p, float radius)
{
    for (int i = 0; i < POI_COUNT; i++)
        if (dist2d_sq(p, city_poi_door(i)) < radius * radius) return i;
    return -1;
}

V3 city_pier_end(void) { return v3((PIER_X0 + PIER_X1) * 0.5f, -0.4f, PIER_Z0 - 5.0f); }

// ------------------------------------------------------------------ layout
enum { K_TOWER, K_MID, K_WAREHOUSE, K_HOUSE, K_KIOSK, K_TANK, K_CONTAINERS, K_CRANE, K_POI,
       K_POND, K_ROCK, K_GAZEBO, K_CHIMNEY, K_LIFEGUARD, K_PARKING, K_SCRAPWALL, K_SCRAP };

typedef struct { u8 kind, style; s8 door; float x0, z0, x1, z1, h; u32 c1, c2; } Bld;
typedef struct { int n; Bld b[14]; int poi; } Layout;

static Bld* add_bld(Layout* L, int kind, float x0, float z0, float x1, float z1, float h, u32 c1, u32 c2)
{
    if (L->n >= 14) return NULL;
    Bld* b = &L->b[L->n++];
    b->kind = (u8)kind; b->style = 0; b->door = -1;
    b->x0 = x0; b->z0 = z0; b->x1 = x1; b->z1 = z1; b->h = h; b->c1 = c1; b->c2 = c2;
    return b;
}

static void layout_cell(int cx, int cz, Layout* L)
{
    Rng r = rng_seeded(hash3(cx, cz, SEED));
    int d = city_district(cx, cz);
    L->n = 0;
    L->poi = poi_for_cell(cx, cz);
    if (d == D_SEA || d == D_CANAL) return;

    if (L->poi >= 0 && L->poi != POI_DOCK && L->poi != POI_RACE) {
        const PoiDef* p = &kPoi[L->poi];
        if (L->poi == POI_SCRAPYARD) {
            add_bld(L, K_POI, 42, 42, 57, 57, p->h, p->color, p->sign);
            add_bld(L, K_SCRAPWALL, 16, 16, 60, 60, 4.0f, 0x7A746A, 0);
            for (int i = 0; i < 4; i++) {
                float x = 22 + rng_range(&r, 0, 14), z = 20 + i * 9.0f;
                add_bld(L, K_SCRAP, x, z, x + rng_range(&r, 3, 6), z + rng_range(&r, 2.5f, 4), rng_range(&r, 1.5f, 3.2f),
                        PICK(kContainer, &r), 0x505050);
            }
            return;
        }
        float x1 = (L->poi == POI_PEARL) ? 30.0f : 44.0f;
        float z0 = (L->poi == POI_PEARL) ? 30.0f : 24.0f, z1 = (L->poi == POI_PEARL) ? 46.0f : 52.0f;
        add_bld(L, K_POI, 18, z0, x1, z1, p->h, p->color, p->sign);
        // filler on the east side of the block
        if (d == D_DOWNTOWN || d == D_MIDTOWN) {
            Bld* b = add_bld(L, d == D_DOWNTOWN ? K_TOWER : K_MID, 48, 17, 60, 59,
                             d == D_DOWNTOWN ? rng_range(&r, 30, 60) : rng_range(&r, 9, 20),
                             d == D_DOWNTOWN ? PICK(kGlass, &r) : PICK(kBrick, &r), 0);
            if (b) b->style = (u8)rng_int(&r, 2);
        } else if (d == D_HARBOR) {
            for (int k = 0; k < 3; k++) add_bld(L, K_CONTAINERS, 46, 18 + k * 14.0f, 60, 20.6f + k * 14.0f, 2.6f, 0, 0);
        }
        return;
    }

    switch (d) {
        case D_DOWNTOWN: {
            float dd = len2d((float)(cx - 17), (float)(cz - 15));
            float hb = 40.0f + 70.0f * clampf(1.0f - dd / 6.5f, 0.0f, 1.0f);
            int pat = rng_int(&r, 3);
            if (pat == 0) {
                float m = rng_range(&r, 2, 7);
                Bld* b = add_bld(L, K_TOWER, 16 + m, 16 + m, 60 - m, 60 - m, hb * rng_range(&r, 0.85f, 1.25f), PICK(kGlass, &r), 0);
                if (b) b->style = (u8)rng_int(&r, 2);
            } else if (pat == 1) {
                for (int i = 0; i < 2; i++) {
                    float x0 = i ? 40.0f : 16.0f;
                    Bld* b = add_bld(L, K_TOWER, x0, 16 + rng_range(&r, 0, 6), x0 + 20, 60 - rng_range(&r, 0, 6),
                                     hb * rng_range(&r, 0.6f, 1.2f), PICK(kGlass, &r), 0);
                    if (b) b->style = (u8)rng_int(&r, 2);
                }
            } else {
                for (int i = 0; i < 4; i++) {
                    float x0 = (i & 1) ? 40.0f : 16.0f, z0 = (i & 2) ? 40.0f : 16.0f;
                    Bld* b = add_bld(L, K_TOWER, x0, z0, x0 + 20, z0 + 20, hb * rng_range(&r, 0.35f, 0.95f), PICK(kGlass, &r), 0);
                    if (b) b->style = (u8)rng_int(&r, 2);
                }
            }
        } break;

        case D_MIDTOWN: {
            if (rng_f(&r) < 0.18f) {
                Bld* b = add_bld(L, K_MID, 17, 17, 59, 38, rng_range(&r, 10, 24), PICK(kBrick, &r), 0);
                if (b) b->style = (u8)rng_int(&r, 2);
                for (int i = 0; i < 2; i++) {
                    float x0 = i ? 40.0f : 16.0f;
                    if (rng_f(&r) < 0.15f) { add_bld(L, K_PARKING, x0, 40, x0 + 20, 60, 0, 0, 0); continue; }
                    b = add_bld(L, K_MID, x0 + rng_range(&r, 0.5f, 3), 41, x0 + 20 - rng_range(&r, 0.5f, 3), 59,
                                rng_range(&r, 8, 22), PICK(kBrick, &r), 0);
                    if (b) b->style = (u8)rng_int(&r, 2);
                }
            } else {
                for (int i = 0; i < 4; i++) {
                    float x0 = (i & 1) ? 40.0f : 16.0f, z0 = (i & 2) ? 40.0f : 16.0f;
                    if (rng_f(&r) < 0.13f) { add_bld(L, K_PARKING, x0, z0, x0 + 20, z0 + 20, 0, 0, 0); continue; }
                    Bld* b = add_bld(L, K_MID, x0 + rng_range(&r, 0.5f, 3), z0 + rng_range(&r, 0.5f, 3),
                                     x0 + 20 - rng_range(&r, 0.5f, 3), z0 + 20 - rng_range(&r, 0.5f, 3),
                                     rng_range(&r, 8, 28), PICK(kBrick, &r), 0);
                    if (b) b->style = (u8)rng_int(&r, 2);
                }
            }
        } break;

        case D_INDUSTRY: {
            float w = rng_range(&r, 22, 38), dz = rng_range(&r, 18, 34);
            add_bld(L, K_WAREHOUSE, 17, 18, 17 + w, 18 + dz, rng_range(&r, 9, 14),
                    PICK(kBrick, &r), 0x5A6068);
            int tanks = 1 + rng_int(&r, 2);
            for (int i = 0; i < tanks; i++) {
                float rr = rng_range(&r, 3.5f, 5.0f);
                float tx = 52.0f, tz = 24.0f + i * 14.0f;
                if (17 + w > 46) { tx = 24.0f + i * 14.0f; tz = 54.0f; }
                add_bld(L, K_TANK, tx - rr, tz - rr, tx + rr, tz + rr, rng_range(&r, 7, 12),
                        i ? 0xD8D8D0 : 0xB8BCC0, 0);
            }
            if (rng_f(&r) < 0.35f) add_bld(L, K_CHIMNEY, 55, 54, 58, 57, rng_range(&r, 20, 30), 0xB04030, 0xE8E8E8);
        } break;

        case D_HARBOR: {
            if ((cx + cz) % 3 == 0) add_bld(L, K_CRANE, 18, 34, 46, 38, 28, 0xE07020, 0x303030);
            int rows = 2 + rng_int(&r, 2);
            for (int i = 0; i < rows; i++) {
                float z0 = 18.0f + i * 12.0f;
                if ((cx + cz) % 3 == 0 && z0 > 30 && z0 < 42) continue;
                add_bld(L, K_CONTAINERS, 18, z0, 58, z0 + 2.6f, 2.6f, 0, 0);
            }
            if (rng_f(&r) < 0.4f) add_bld(L, K_WAREHOUSE, 20, 46, 58, 59, rng_range(&r, 8, 11), 0x8A8F96, 0x606870);
        } break;

        case D_BEACH: {
            int k = 1 + rng_int(&r, 3);
            for (int i = 0; i < k; i++) {
                float x0 = 18.0f + i * 14.0f + rng_range(&r, 0, 3);
                add_bld(L, K_KIOSK, x0, 40, x0 + 5, 44.5f, 3.0f, PICK(kKiosk, &r), 0xF8F8F0);
            }
            if (rng_f(&r) < 0.35f) add_bld(L, K_LIFEGUARD, 48, 20, 52, 24, 4.5f, 0xE04040, 0xF0F0F0);
        } break;

        case D_SUBURBS: {
            for (int i = 0; i < 4; i++) {
                float lx = (i & 1) ? 40.0f : 16.0f, lz = (i & 2) ? 40.0f : 16.0f;
                float cxl = lx + 10, czl = lz + 10;
                float hw = rng_range(&r, 4.0f, 5.5f), hd = rng_range(&r, 3.8f, 5.0f);
                Bld* b = add_bld(L, K_HOUSE, cxl - hw, czl - hd, cxl + hw, czl + hd,
                                 rng_f(&r) < 0.4f ? 6.2f : 3.4f, PICK(kPastel, &r), PICK(kRoof, &r));
                if (b) { b->style = (u8)rng_int(&r, 2); b->door = (i & 1) ? 1 : 0; }
            }
        } break;

        case D_PARK: {
            if (rng_f(&r) < 0.4f) add_bld(L, K_POND, 28, 28, 48, 48, 0, C_WATER, 0x8A8A86);
            else if (rng_f(&r) < 0.4f) add_bld(L, K_GAZEBO, 33, 33, 43, 43, 4.2f, 0xF0F0EA, 0xA05040);
            int rocks = rng_int(&r, 3);
            for (int i = 0; i < rocks; i++) {
                float x = rng_f(&r) < 0.5f ? rng_range(&r, 17, 24) : rng_range(&r, 50, 56);
                float z = rng_range(&r, 17, 55), s = rng_range(&r, 2.5f, 5.0f);
                add_bld(L, K_ROCK, x, z, x + s, z + s * 0.8f, rng_range(&r, 1.5f, 4.0f), 0x7A7A72, 0);
            }
        } break;
        default: break;
    }
}

// ------------------------------------------------------------------ map data
void city_pier_box(float* x0, float* z0, float* x1, float* z1)
{
    *x0 = PIER_X0; *z0 = PIER_Z0; *x1 = PIER_X1; *z1 = PIER_Z1;
}

// Building footprints and ground features of one cell, from the same layout the 3D
// city is built from, so the map always matches the world.
int city_cell_footprints(int cx, int cz, MapRect* out, int max)
{
    int d = city_district(cx, cz);
    if (d == D_SEA || d == D_CANAL || max <= 0) return 0;
    Layout L;
    layout_cell(cx, cz, &L);
    float ox = cx * CELL, oz = cz * CELL;
    int n = 0;
    #define MR(X0, Z0, X1, Z1, K, C) do { if (n < max) { MapRect* m_ = &out[n++]; m_->x0 = ox + (X0); m_->z0 = oz + (Z0); \
        m_->x1 = ox + (X1); m_->z1 = oz + (Z1); m_->kind = (u8)(K); m_->color = (C); } } while (0)
    if (d == D_PARK) { MR(37, 15, 39, 61, MAPK_PATH, 0); MR(15, 37, 61, 39, MAPK_PATH, 0); }
    if (d == D_SUBURBS)
        for (int i = 0; i < 4; i++) {
            float lz = (i & 2) ? 50.0f : 26.0f, x0 = (i & 1) ? 54.0f : 15.0f;
            MR(x0, lz - 1.0f, x0 + 7.0f, lz + 1.0f, MAPK_PATH, 0);
        }
    for (int i = 0; i < L.n; i++) {
        const Bld* b = &L.b[i];
        int k;
        u32 c = b->c1;
        switch (b->kind) {
            case K_POI:        k = MAPK_POI; c = L.poi >= 0 ? kPoi[L.poi].color : b->c1; break;
            case K_POND:       k = MAPK_WATER; break;
            case K_PARKING:    k = MAPK_PARKING; break;
            case K_CONTAINERS: case K_SCRAP: case K_SCRAPWALL: k = MAPK_YARD; break;
            case K_ROCK:       k = MAPK_GREEN; break;
            case K_TANK:       k = MAPK_TANK; break;
            case K_CRANE: case K_GAZEBO: case K_KIOSK: case K_LIFEGUARD: case K_CHIMNEY: k = MAPK_STRUCT; break;
            default:           k = MAPK_BUILDING; break;
        }
        if (b->kind == K_SCRAPWALL) {   // just the wall ring, not a filled block
            MR(b->x0, b->z0, b->x1, b->z0 + 1, k, c); MR(b->x0, b->z1 - 1, b->x1, b->z1, k, c);
            MR(b->x0, b->z0, b->x0 + 1, b->z1, k, c); MR(b->x1 - 1, b->z0, b->x1, b->z1, k, c);
            continue;
        }
        MR(b->x0, b->z0, b->x1, b->z1, k, c);
    }
    #undef MR
    return n;
}

// ------------------------------------------------------------------ generation context
typedef struct {
    MeshB* mb;            // NULL = collision only
    Box* box;
    int nb, maxb;
    float ox, oz;
    int cx, cz, d;
} Gen;

static void add_col(Gen* g, float x0, float z0, float x1, float z1, float y1)
{
    if (!g->box || g->nb >= g->maxb) return;
    Box* b = &g->box[g->nb++];
    b->x0 = g->ox + minf(x0, x1);
    b->x1 = g->ox + maxf(x0, x1);
    b->z0 = g->oz + minf(z0, z1);
    b->z1 = g->oz + maxf(z0, z1);
    b->y1 = y1;
}

static void solid(Gen* g, float x0, float y0, float z0, float x1, float y1, float z1, u32 c, int faces, bool col)
{
    if (g->mb) mb_box(g->mb, x0, y0, z0, x1, y1, z1, c, A_SOLID, faces);
    if (col) add_col(g, x0, z0, x1, z1, y1);
}

static void glow(Gen* g, float x0, float y0, float z0, float x1, float y1, float z1, u32 c, int faces)
{
    if (g->mb) mb_box(g->mb, x0, y0, z0, x1, y1, z1, c, A_GLOW, faces);
}

static void flat(Gen* g, float x0, float z0, float x1, float z1, float y, u32 c)
{
    if (g->mb) mb_flat(g->mb, x0, z0, x1, z1, y, c, A_SOLID);
}

// window strips on the 4 faces of a box
static void win_strips(Gen* g, const Bld* b, Rng* r, float litChance)
{
    if (!g->mb) return;
    float w = b->x1 - b->x0, dpt = b->z1 - b->z0;
    int segs = (int)ceilf(b->h / 22.0f);
    if (segs > 4) segs = 4;
    if (segs < 1) segs = 1;
    float y0 = 3.0f, y1 = b->h - 1.5f;
    if (y1 <= y0 + 1) return;
    float segH = (y1 - y0) / segs;
    for (int f = 0; f < 4; f++) {
        float len = (f < 2) ? w : dpt;
        int n = len > 15 ? 3 : 2;
        for (int k = 0; k < n; k++) {
            float t = (k + 0.5f) / n;
            for (int s = 0; s < segs; s++) {
                float ya = y0 + s * segH + 0.4f, yb = y0 + (s + 1) * segH - 0.4f;
                bool lit = rng_f(r) < litChance;
                u32 c = lit ? C_WIN_LIT : C_WIN_DARK;
                u8 a = lit ? A_GLOW : A_SOLID;
                float sw = 1.6f;
                V3 p0, p1;
                switch (f) {
                    case 0: { float x = b->x0 + w * t; p0 = v3(x - sw / 2, 0, b->z0 - 0.06f); p1 = v3(x + sw / 2, 0, b->z0 - 0.06f);
                              if (!lit) c = rgb_mul(c, mb_shade(v3(0, 0, -1))); } break;
                    case 1: { float x = b->x0 + w * t; p0 = v3(x - sw / 2, 0, b->z1 + 0.06f); p1 = v3(x + sw / 2, 0, b->z1 + 0.06f);
                              if (!lit) c = rgb_mul(c, mb_shade(v3(0, 0, 1))); } break;
                    case 2: { float z = b->z0 + dpt * t; p0 = v3(b->x0 - 0.06f, 0, z - sw / 2); p1 = v3(b->x0 - 0.06f, 0, z + sw / 2);
                              if (!lit) c = rgb_mul(c, mb_shade(v3(-1, 0, 0))); } break;
                    default: { float z = b->z0 + dpt * t; p0 = v3(b->x1 + 0.06f, 0, z - sw / 2); p1 = v3(b->x1 + 0.06f, 0, z + sw / 2);
                              if (!lit) c = rgb_mul(c, mb_shade(v3(1, 0, 0))); } break;
                }
                mb_quad(g->mb, v3(p0.x, ya, p0.z), v3(p1.x, ya, p1.z), v3(p1.x, yb, p1.z), v3(p0.x, yb, p0.z), c, a);
            }
        }
    }
}

static void win_bands(Gen* g, const Bld* b, Rng* r, float litChance)
{
    if (!g->mb) return;
    int bands = 0;
    for (float y = 3.0f; y + 1.4f < b->h - 0.8f && bands < 6; y += 4.0f, bands++) {
        for (int f = 0; f < 4; f++) {
            bool lit = rng_f(r) < litChance;
            u8 a = lit ? A_GLOW : A_SOLID;
            u32 c = lit ? C_WIN_LIT : C_WIN_DARK;
            float ya = y, yb = y + 1.3f;
            switch (f) {
                case 0: mb_quad(g->mb, v3(b->x0 + 0.8f, ya, b->z0 - 0.06f), v3(b->x1 - 0.8f, ya, b->z0 - 0.06f),
                                v3(b->x1 - 0.8f, yb, b->z0 - 0.06f), v3(b->x0 + 0.8f, yb, b->z0 - 0.06f),
                                lit ? c : rgb_mul(c, mb_shade(v3(0, 0, -1))), a); break;
                case 1: mb_quad(g->mb, v3(b->x0 + 0.8f, ya, b->z1 + 0.06f), v3(b->x1 - 0.8f, ya, b->z1 + 0.06f),
                                v3(b->x1 - 0.8f, yb, b->z1 + 0.06f), v3(b->x0 + 0.8f, yb, b->z1 + 0.06f),
                                lit ? c : rgb_mul(c, mb_shade(v3(0, 0, 1))), a); break;
                case 2: mb_quad(g->mb, v3(b->x0 - 0.06f, ya, b->z0 + 0.8f), v3(b->x0 - 0.06f, ya, b->z1 - 0.8f),
                                v3(b->x0 - 0.06f, yb, b->z1 - 0.8f), v3(b->x0 - 0.06f, yb, b->z0 + 0.8f),
                                lit ? c : rgb_mul(c, mb_shade(v3(-1, 0, 0))), a); break;
                default: mb_quad(g->mb, v3(b->x1 + 0.06f, ya, b->z0 + 0.8f), v3(b->x1 + 0.06f, ya, b->z1 - 0.8f),
                                 v3(b->x1 + 0.06f, yb, b->z1 - 0.8f), v3(b->x1 + 0.06f, yb, b->z0 + 0.8f),
                                 lit ? c : rgb_mul(c, mb_shade(v3(1, 0, 0))), a); break;
            }
        }
    }
}

// ------------------------------------------------------------------ props (pass 1)
static void tree(Gen* g, float x, float z, Rng* r)
{
    float h = rng_range(r, 2.0f, 2.8f);
    solid(g, x - 0.22f, 0, z - 0.22f, x + 0.22f, h, z + 0.22f, C_TRUNK, BF_SIDES, true);
    u32 leaf = PICK(kLeaf, r);
    if (rng_f(r) < 0.35f) {
        if (g->mb) mb_cone(g->mb, x, z, 1.8f, h - 0.4f, h + 4.2f, 6, rgb_mul(leaf, 0.85f));
    } else {
        float s = rng_range(r, 1.2f, 1.7f);
        solid(g, x - s, h - 0.3f, z - s, x + s, h + 2.2f, z + s, leaf, BF_ALL, false);
    }
}

static void palm(Gen* g, float x, float z, Rng* r)
{
    if (g->mb) mb_cyl(g->mb, x, z, 0.22f, 0, 6.2f, 5, 0xA08050, A_SOLID, false);
    add_col(g, x - 0.3f, z - 0.3f, x + 0.3f, z + 0.3f, 6.2f);
    u32 leaf = PICK(kLeaf, r);
    solid(g, x - 2.8f, 5.9f, z - 0.35f, x + 2.8f, 6.25f, z + 0.35f, leaf, BF_TOP | BF_SIDES, false);
    solid(g, x - 0.35f, 5.95f, z - 2.8f, x + 0.35f, 6.3f, z + 2.8f, rgb_mul(leaf, 0.9f), BF_TOP | BF_SIDES, false);
    solid(g, x - 0.6f, 6.0f, z - 0.6f, x + 0.6f, 6.7f, z + 0.6f, rgb_mul(leaf, 1.1f), BF_ALL, false);
}

static void lamp(Gen* g, float x, float z, float ax, float az)
{
    solid(g, x - 0.11f, 0, z - 0.11f, x + 0.11f, 6.0f, z + 0.11f, C_POLE, BF_SIDES, false);
    add_col(g, x - 0.25f, z - 0.25f, x + 0.25f, z + 0.25f, 6.0f);
    float hx = x + ax * 1.2f, hz = z + az * 1.2f;
    solid(g, minf(x, hx) - 0.08f, 5.8f, minf(z, hz) - 0.08f, maxf(x, hx) + 0.08f, 5.95f, maxf(z, hz) + 0.08f, C_POLE, BF_TOP | BF_SIDES, false);
    glow(g, hx - 0.4f, 5.55f, hz - 0.3f, hx + 0.4f, 5.85f, hz + 0.3f, C_LAMP, BF_ALL);
}

static void markings(Gen* g)
{
    if (!g->mb) return;
    // dashed center lines
    for (float z = 17.0f; z < 58.0f; z += 8.0f) flat(g, 5.85f, z, 6.15f, z + 3.5f, 0.02f, C_MARK_Y);
    for (float x = 17.0f; x < 58.0f; x += 8.0f) flat(g, x, 5.85f, x + 3.5f, 6.15f, 0.02f, C_MARK_Y);
    // crosswalks: around the SW intersection (north + east of it) and before the next ones
    for (int k = 0; k < 5; k++) {
        float a = 0.9f + k * 2.2f;
        flat(g, a, 12.6f, a + 1.2f, 15.4f, 0.02f, C_MARK_W);
        flat(g, a, 60.6f, a + 1.2f, 63.4f, 0.02f, C_MARK_W);
        flat(g, 12.6f, a, 15.4f, a + 1.2f, 0.02f, C_MARK_W);
        flat(g, 60.6f, a, 63.4f, a + 1.2f, 0.02f, C_MARK_W);
    }
}

// ------------------------------------------------------------------ building meshes (pass 0)
static void draw_bld(Gen* g, const Bld* b, Rng* r, bool night)
{
    (void)night;
    switch (b->kind) {
        case K_TOWER:
        case K_MID: {
            solid(g, b->x0, 0, b->z0, b->x1, b->h, b->z1, b->c1, BF_NOBOTTOM, true);
            float lit = b->kind == K_TOWER ? 0.55f : 0.45f;
            if (b->style == 0) win_strips(g, b, r, lit); else win_bands(g, b, r, lit);
            // roof cap
            solid(g, b->x0 + 1.5f, b->h, b->z0 + 1.5f, b->x1 - 1.5f, b->h + 0.8f, b->z1 - 1.5f, rgb_mul(b->c1, 0.75f), BF_NOBOTTOM, false);
            if (b->kind == K_TOWER && b->h > 60.0f) {
                float mx = (b->x0 + b->x1) * 0.5f, mz = (b->z0 + b->z1) * 0.5f;
                solid(g, mx - 0.15f, b->h + 0.8f, mz - 0.15f, mx + 0.15f, b->h + 9.0f, mz + 0.15f, C_POLE, BF_SIDES, false);
                glow(g, mx - 0.3f, b->h + 9.0f, mz - 0.3f, mx + 0.3f, b->h + 9.6f, mz + 0.3f, 0xFF4040, BF_ALL);
            }
        } break;

        case K_WAREHOUSE: {
            solid(g, b->x0, 0, b->z0, b->x1, b->h, b->z1, b->c1, BF_SIDES, true);
            solid(g, b->x0 - 0.3f, b->h, b->z0 - 0.3f, b->x1 + 0.3f, b->h + 0.5f, b->z1 + 0.3f, b->c2, BF_NOBOTTOM, false);
            if (g->mb) {
                // big loading doors on the west face
                for (int i = 0; i < 2; i++) {
                    float z = b->z0 + (b->z1 - b->z0) * (0.3f + 0.4f * i);
                    mb_quad(g->mb, v3(b->x0 - 0.05f, 0.1f, z - 2.2f), v3(b->x0 - 0.05f, 0.1f, z + 2.2f),
                            v3(b->x0 - 0.05f, 4.6f, z + 2.2f), v3(b->x0 - 0.05f, 4.6f, z - 2.2f), 0x4A4E54, A_SOLID);
                }
                // skylight strip
                mb_flat(g->mb, b->x0 + 3, (b->z0 + b->z1) * 0.5f - 1.0f, b->x1 - 3, (b->z0 + b->z1) * 0.5f + 1.0f, b->h + 0.52f,
                        C_WIN_LIT, A_GLOW);
            }
        } break;

        case K_HOUSE: {
            solid(g, b->x0, 0, b->z0, b->x1, b->h, b->z1, b->c1, BF_SIDES, true);
            if (g->mb) {
                bool alongX = (b->x1 - b->x0) > (b->z1 - b->z0);
                mb_roof(g->mb, b->x0 - 0.4f, b->z0 - 0.4f, b->x1 + 0.4f, b->z1 + 0.4f, b->h, b->h + 2.6f, alongX, b->c2, b->c1);
                // door + windows on the face toward the nearer x edge of the block
                float fx = b->door == 0 ? b->x0 - 0.05f : b->x1 + 0.05f;
                float mz = (b->z0 + b->z1) * 0.5f;
                mb_quad(g->mb, v3(fx, 0.1f, mz - 0.6f), v3(fx, 0.1f, mz + 0.6f), v3(fx, 2.2f, mz + 0.6f), v3(fx, 2.2f, mz - 0.6f), 0x6A4630, A_SOLID);
                bool lit = rng_f(r) < 0.5f;
                for (int s = -1; s <= 1; s += 2) {
                    float wz = mz + s * 2.2f;
                    mb_quad(g->mb, v3(fx, 1.2f, wz - 0.6f), v3(fx, 1.2f, wz + 0.6f), v3(fx, 2.2f, wz + 0.6f), v3(fx, 2.2f, wz - 0.6f),
                            lit ? C_WIN_LIT : C_WIN_DARK, lit ? A_GLOW : A_SOLID);
                }
                if (b->h > 5) {
                    for (int s = -1; s <= 1; s++) {
                        float wz = mz + s * 2.0f;
                        bool l2 = rng_f(r) < 0.4f;
                        mb_quad(g->mb, v3(fx, 4.0f, wz - 0.5f), v3(fx, 4.0f, wz + 0.5f), v3(fx, 5.2f, wz + 0.5f), v3(fx, 5.2f, wz - 0.5f),
                                l2 ? C_WIN_LIT : C_WIN_DARK, l2 ? A_GLOW : A_SOLID);
                    }
                }
            }
            if (b->style == 1) solid(g, b->x1 - 1.6f, b->h, b->z0 + 1.0f, b->x1 - 0.8f, b->h + 3.2f, b->z0 + 1.8f, 0x8C5A46, BF_NOBOTTOM, false);
        } break;

        case K_KIOSK: {
            solid(g, b->x0 + 0.3f, 0, b->z0 + 0.3f, b->x1 - 0.3f, 2.2f, b->z1 - 0.3f, b->c2, BF_SIDES, true);
            solid(g, b->x0 - 0.4f, 2.2f, b->z0 - 0.4f, b->x1 + 0.4f, 2.6f, b->z1 + 0.4f, b->c1, BF_ALL, false);
            glow(g, b->x0 + 0.5f, 2.6f, b->z0 - 0.42f, b->x1 - 0.5f, 3.0f, b->z0 - 0.38f, b->c1, BF_NZ);
        } break;

        case K_TANK: {
            float cxl = (b->x0 + b->x1) * 0.5f, czl = (b->z0 + b->z1) * 0.5f, rr = (b->x1 - b->x0) * 0.5f;
            if (g->mb) mb_cyl(g->mb, cxl, czl, rr, 0, b->h, 10, b->c1, A_SOLID, true);
            add_col(g, b->x0 + 0.4f, b->z0 + 0.4f, b->x1 - 0.4f, b->z1 - 0.4f, b->h);
            solid(g, cxl + rr - 0.1f, 0, czl - 0.3f, cxl + rr + 0.1f, b->h, czl + 0.3f, C_POLE, BF_SIDES, false);
        } break;

        case K_CHIMNEY: {
            float cxl = (b->x0 + b->x1) * 0.5f, czl = (b->z0 + b->z1) * 0.5f;
            if (g->mb) {
                mb_cyl(g->mb, cxl, czl, 1.2f, 0, b->h * 0.5f, 8, b->c1, A_SOLID, false);
                mb_cyl(g->mb, cxl, czl, 1.1f, b->h * 0.5f, b->h * 0.75f, 8, b->c2, A_SOLID, false);
                mb_cyl(g->mb, cxl, czl, 1.0f, b->h * 0.75f, b->h, 8, b->c1, A_SOLID, true);
            }
            add_col(g, b->x0, b->z0, b->x1, b->z1, b->h);
        } break;

        case K_CONTAINERS: {
            float x = b->x0;
            while (x + 6.1f <= b->x1 + 0.01f) {
                int stack = 1 + rng_int(r, 3);
                for (int s = 0; s < stack; s++)
                    solid(g, x, s * 2.6f, b->z0, x + 6.0f, (s + 1) * 2.6f, b->z1, PICK(kContainer, r), BF_NOBOTTOM, false);
                add_col(g, x, b->z0, x + 6.0f, b->z1, stack * 2.6f);
                x += 6.6f;
            }
        } break;

        case K_CRANE: {
            u32 c = b->c1;
            solid(g, b->x0, 0, b->z0, b->x0 + 1.5f, b->h, b->z1, c, BF_SIDES, true);
            solid(g, b->x1 - 1.5f, 0, b->z0, b->x1, b->h, b->z1, c, BF_SIDES, true);
            solid(g, b->x0 - 4, b->h, b->z0, b->x1 + 4, b->h + 2.5f, b->z1, c, BF_ALL, false);
            solid(g, (b->x0 + b->x1) * 0.5f - 2, b->h - 3, b->z0 - 0.5f, (b->x0 + b->x1) * 0.5f + 2, b->h, b->z1 + 0.5f, b->c2, BF_ALL, false);
            glow(g, b->x1 + 3.4f, b->h + 2.5f, b->z0 + 1.2f, b->x1 + 4.0f, b->h + 3.1f, b->z1 - 1.2f, 0xFF3030, BF_ALL);
        } break;

        case K_LIFEGUARD: {
            for (int i = 0; i < 4; i++) {
                float x = (i & 1) ? b->x1 - 0.3f : b->x0, z = (i & 2) ? b->z1 - 0.3f : b->z0;
                solid(g, x, 0, z, x + 0.3f, 2.6f, z + 0.3f, 0xE8E8E8, BF_SIDES, false);
            }
            add_col(g, b->x0, b->z0, b->x1, b->z1, 2.6f);
            solid(g, b->x0 - 0.3f, 2.6f, b->z0 - 0.3f, b->x1 + 0.3f, 4.2f, b->z1 + 0.3f, b->c1, BF_ALL, false);
            solid(g, b->x0 - 0.6f, 4.2f, b->z0 - 0.6f, b->x1 + 0.6f, 4.5f, b->z1 + 0.6f, b->c2, BF_ALL, false);
        } break;

        case K_POND: {
            float cxl = (b->x0 + b->x1) * 0.5f, czl = (b->z0 + b->z1) * 0.5f, rr = (b->x1 - b->x0) * 0.45f;
            if (g->mb) {
                mb_cyl(g->mb, cxl, czl, rr + 0.6f, SW_Y, 0.3f, 10, b->c2, A_SOLID, false);
                for (int i = 0; i < 10; i++) {
                    float a0 = TAU_F * i / 10, a1 = TAU_F * (i + 1) / 10;
                    mb_tri(g->mb, v3(cxl, 0.14f, czl), v3(cxl + cosf(a0) * rr, 0.14f, czl + sinf(a0) * rr),
                           v3(cxl + cosf(a1) * rr, 0.14f, czl + sinf(a1) * rr), C_WATER, A_SOLID);
                }
            }
        } break;

        case K_GAZEBO: {
            float cxl = (b->x0 + b->x1) * 0.5f, czl = (b->z0 + b->z1) * 0.5f;
            for (int i = 0; i < 6; i++) {
                float a = TAU_F * i / 6;
                float px = cxl + cosf(a) * 4.0f, pz = czl + sinf(a) * 4.0f;
                solid(g, px - 0.2f, 0, pz - 0.2f, px + 0.2f, 3.2f, pz + 0.2f, b->c1, BF_SIDES, true);
            }
            if (g->mb) {
                mb_cyl(g->mb, cxl, czl, 4.6f, 0.0f, 0.35f, 6, b->c1, A_SOLID, true);
                mb_cone(g->mb, cxl, czl, 5.0f, 3.2f, b->h + 1.6f, 6, b->c2);
            }
        } break;

        case K_ROCK:
            solid(g, b->x0, 0, b->z0, b->x1, b->h, b->z1, b->c1, BF_NOBOTTOM, true);
            break;

        case K_PARKING:
            if (g->mb) {
                mb_flat(g->mb, b->x0 + 0.5f, b->z0 + 0.5f, b->x1 - 0.5f, b->z1 - 0.5f, SW_Y + 0.01f, 0x45474C, A_SOLID);
                for (float x = b->x0 + 2.0f; x < b->x1 - 1.0f; x += 3.0f)
                    mb_flat(g->mb, x, b->z0 + 2.0f, x + 0.15f, b->z0 + 7.0f, SW_Y + 0.03f, C_MARK_W, A_SOLID);
            }
            break;

        case K_SCRAPWALL: {
            float t = 0.5f;
            solid(g, b->x0, 0, b->z0, b->x1, b->h, b->z0 + t, b->c1, BF_NOBOTTOM, true);
            solid(g, b->x0, 0, b->z1 - t, b->x1, b->h, b->z1, b->c1, BF_NOBOTTOM, true);
            solid(g, b->x1 - t, 0, b->z0, b->x1, b->h, b->z1, b->c1, BF_NOBOTTOM, true);
            // west wall has a gate gap at z 32..40
            solid(g, b->x0, 0, b->z0, b->x0 + t, b->h, 32, b->c1, BF_NOBOTTOM, true);
            solid(g, b->x0, 0, 40, b->x0 + t, b->h, b->z1, b->c1, BF_NOBOTTOM, true);
        } break;

        case K_SCRAP:
            solid(g, b->x0, 0, b->z0, b->x1, b->h, b->z1, rgb_mul(b->c1, 0.6f), BF_NOBOTTOM, true);
            solid(g, b->x0 + 0.5f, b->h, b->z0 + 0.3f, b->x1 - 0.8f, b->h + 0.9f, b->z1 - 0.4f, rgb_mul(b->c2, 1.2f), BF_NOBOTTOM, false);
            break;

        case K_POI: {
            int id = -1;
            for (int i = 0; i < POI_COUNT; i++) if (kPoi[i].cx == g->cx && kPoi[i].cz == g->cz) id = i;
            solid(g, b->x0, 0, b->z0, b->x1, b->h, b->z1, b->c1, BF_NOBOTTOM, true);
            Bld wb = *b;
            if (id != POI_PEARL && id != POI_SCRAPYARD) win_bands(g, &wb, r, 0.7f);
            if (g->mb) {
                float mz = (b->z0 + b->z1) * 0.5f;
                if (id == POI_SCRAPYARD) mz = b->z0 + 4.0f;
                // door
                mb_quad(g->mb, v3(b->x0 - 0.08f, 0.1f, mz - 1.4f), v3(b->x0 - 0.08f, 0.1f, mz + 1.4f),
                        v3(b->x0 - 0.08f, 3.0f, mz + 1.4f), v3(b->x0 - 0.08f, 3.0f, mz - 1.4f), 0x3A2E28, A_SOLID);
                // neon sign band
                float sy = minf(b->h - 0.6f, 4.2f);
                mb_quad(g->mb, v3(b->x0 - 0.12f, sy - 0.9f, b->z0 + 1.0f), v3(b->x0 - 0.12f, sy - 0.9f, b->z1 - 1.0f),
                        v3(b->x0 - 0.12f, sy, b->z1 - 1.0f), v3(b->x0 - 0.12f, sy, b->z0 + 1.0f), b->c2, A_GLOW);
            }
            if (id == POI_CASINO && g->mb) {
                for (float y = 6.0f; y < b->h - 1; y += 4.0f)
                    glow(g, b->x0 - 0.2f, y, b->z0 - 0.2f, b->x1 + 0.2f, y + 0.35f, b->z1 + 0.2f, ((int)y / 4) % 2 ? 0xFFD040 : 0xFF4060, BF_SIDES);
            } else if (id == POI_BANK) {
                for (int i = 0; i < 4; i++) {
                    float z = b->z0 + 4 + i * ((b->z1 - b->z0 - 8) / 3.0f);
                    solid(g, b->x0 - 2.2f, 0, z - 0.45f, b->x0 - 1.3f, 7.0f, z + 0.45f, 0xF0EEE6, BF_SIDES, true);
                }
                solid(g, b->x0 - 2.6f, 7.0f, b->z0 + 2, b->x0 + 0.5f, 7.8f, b->z1 - 2, 0xE8E4D8, BF_ALL, false);
            } else if (id == POI_CLINIC) {
                float mz = (b->z0 + b->z1) * 0.5f;
                glow(g, b->x0 - 0.3f, 6.0f, mz - 0.4f, b->x0 - 0.1f, 8.4f, mz + 0.4f, 0x40E070, BF_NX);
                glow(g, b->x0 - 0.3f, 6.8f, mz - 1.2f, b->x0 - 0.1f, 7.6f, mz + 1.2f, 0x40E070, BF_NX);
            } else if (id == POI_PRECINCT) {
                glow(g, b->x0 - 0.2f, b->h - 1.2f, b->z0 - 0.2f, b->x1 + 0.2f, b->h - 0.8f, b->z1 + 0.2f, 0x6090FF, BF_SIDES);
            } else if (id == POI_PEARL) {
                // striped awning + a giant noodle bowl on the roof
                for (int i = 0; i < 6; i++) {
                    float z0 = b->z0 + i * (b->z1 - b->z0) / 6.0f, z1 = z0 + (b->z1 - b->z0) / 6.0f;
                    solid(g, b->x0 - 2.0f, 2.8f, z0, b->x0, 3.1f, z1, (i & 1) ? 0xF8F8F0 : 0xE04848, BF_ALL, false);
                }
                if (g->mb) {
                    float mx = (b->x0 + b->x1) * 0.5f, mz = (b->z0 + b->z1) * 0.5f;
                    mb_cyl(g->mb, mx, mz, 2.6f, b->h, b->h + 1.6f, 10, 0xF4F0E0, A_SOLID, false);
                    mb_cyl(g->mb, mx, mz, 2.4f, b->h + 1.2f, b->h + 1.5f, 10, 0xF0C860, A_GLOW, true);
                    solid(g, mx - 0.1f, b->h + 1.4f, mz - 0.1f, mx + 0.1f, b->h + 4.0f, mz + 0.1f, 0x8A5A30, BF_SIDES, false);
                    solid(g, mx + 0.4f, b->h + 1.4f, mz - 0.1f, mx + 0.6f, b->h + 4.0f, mz + 0.1f, 0x8A5A30, BF_SIDES, false);
                }
            } else if (id == POI_SAFEHOUSE) {
                // garage door on the west face
                if (g->mb)
                    mb_quad(g->mb, v3(b->x0 - 0.07f, 0.1f, b->z0 + 2.5f), v3(b->x0 - 0.07f, 0.1f, b->z0 + 8.5f),
                            v3(b->x0 - 0.07f, 3.6f, b->z0 + 8.5f), v3(b->x0 - 0.07f, 3.6f, b->z0 + 2.5f), 0xC8C8D0, A_SOLID);
            }
        } break;
    }
}

// ------------------------------------------------------------------ cell passes
static void cell_pass0(Gen* g, const Layout* L)
{
    int d = g->d;
    Rng r = rng_seeded(hash3(g->cx, g->cz, SEED + 1));
    // roads (the EW road over the canal is a bridge)
    flat(g, 0, 0, ROADW, CELL, 0.0f, C_ROAD);
    flat(g, ROADW, 0, CELL, ROADW, 0.0f, C_ROAD);

    if (d == D_CANAL) {
        flat(g, ROADW, ROADW, CELL, CELL, -0.9f, C_CANAL);
        if (g->mb) {
            mb_quad(g->mb, v3(ROADW, 0, ROADW), v3(ROADW, -0.9f, ROADW), v3(ROADW, -0.9f, CELL), v3(ROADW, 0, CELL), C_WALL, A_SOLID);
            mb_quad(g->mb, v3(CELL, 0, ROADW), v3(CELL, -0.9f, ROADW), v3(CELL, -0.9f, CELL), v3(CELL, 0, CELL), rgb_mul(C_WALL, 0.8f), A_SOLID);
            mb_quad(g->mb, v3(ROADW, 0, ROADW), v3(ROADW, -0.9f, ROADW), v3(CELL, -0.9f, ROADW), v3(CELL, 0, ROADW), rgb_mul(C_WALL, 0.9f), A_SOLID);
            mb_quad(g->mb, v3(ROADW, 0, CELL), v3(ROADW, -0.9f, CELL), v3(CELL, -0.9f, CELL), v3(CELL, 0, CELL), rgb_mul(C_WALL, 0.7f), A_SOLID);
        }
        // railings: west bank, bridge edges
        solid(g, 11.7f, 0, ROADW, 12.0f, 1.1f, CELL, C_RAIL, BF_NOBOTTOM, true);
        solid(g, ROADW, 0, 0, CELL, 1.1f, 0.3f, C_RAIL, BF_NOBOTTOM, true);
        solid(g, ROADW, 0, 11.7f, CELL, 1.1f, 12.0f, C_RAIL, BF_NOBOTTOM, true);
        return;
    }

    // sidewalk ring + block ground
    u32 ground;
    switch (d) {
        case D_DOWNTOWN: ground = 0x9C9890; break;
        case D_INDUSTRY: ground = 0x5E5C58; break;
        case D_HARBOR:   ground = 0x8C8C86; break;
        case D_BEACH:    ground = 0xE2CC94; break;
        case D_SUBURBS:  ground = 0x6EAA5A; break;
        case D_PARK:     ground = 0x5AA050; break;
        default:         ground = 0x8C8A84; break;
    }
    u32 sw = (d == D_BEACH) ? 0xB08A5C : C_SIDEWALK;
    flat(g, ROADW, ROADW, CELL, 15, SW_Y, sw);
    flat(g, ROADW, 61, CELL, CELL, SW_Y, sw);
    flat(g, ROADW, 15, 15, 61, SW_Y, sw);
    flat(g, 61, 15, CELL, 61, SW_Y, sw);
    flat(g, 15, 15, 61, 61, SW_Y, ground);
    if (d == D_SUBURBS && g->mb) {
        // driveways / paths
        for (int i = 0; i < 4; i++) {
            float lz = (i & 2) ? 50.0f : 26.0f;
            float x0 = (i & 1) ? 54.0f : 15.0f;
            mb_flat(g->mb, x0, lz - 1.0f, x0 + 7.0f, lz + 1.0f, SW_Y + 0.01f, 0xB4B0A8, A_SOLID);
        }
    }
    if (d == D_PARK && g->mb) {
        mb_flat(g->mb, 37.0f, 15, 39.0f, 61, SW_Y + 0.01f, 0xC8B48C, A_SOLID);
        mb_flat(g->mb, 15, 37.0f, 61, 39.0f, SW_Y + 0.01f, 0xC8B48C, A_SOLID);
    }

    // sea walls at the island edges
    if (g->cz == LAND_Z0) {
        bool pier = (g->cx == 6);
        if (g->mb) mb_quad(g->mb, v3(0, 0, 0), v3(CELL, 0, 0), v3(CELL, -0.9f, 0), v3(0, -0.9f, 0), C_WALL, A_SOLID);
        if (pier) {
            solid(g, 0, 0, -0.3f, 20.0f, 1.1f, 0, C_RAIL, BF_NOBOTTOM, true);
            solid(g, 28.0f, 0, -0.3f, CELL, 1.1f, 0, C_RAIL, BF_NOBOTTOM, true);
            // pier deck, posts and side railings
            flat(g, 20.0f, -24.0f, 28.0f, 0, 0.05f, 0x9A7450);
            for (float z = -22.0f; z < 0; z += 6.0f) {
                solid(g, 20.0f, -1.5f, z, 20.4f, 0.05f, z + 0.4f, 0x5A4430, BF_SIDES, false);
                solid(g, 27.6f, -1.5f, z, 28.0f, 0.05f, z + 0.4f, 0x5A4430, BF_SIDES, false);
            }
            solid(g, 19.8f, 0, -24.0f, 20.1f, 1.1f, 0, C_RAIL, BF_NOBOTTOM, true);
            solid(g, 27.9f, 0, -24.0f, 28.2f, 1.1f, 0, C_RAIL, BF_NOBOTTOM, true);
        } else {
            solid(g, 0, 0, -0.3f, CELL, 1.1f, 0, C_RAIL, BF_NOBOTTOM, true);
        }
    }
    if (g->cx == 0) {
        if (g->mb) mb_quad(g->mb, v3(0, 0, 0), v3(0, 0, CELL), v3(0, -0.9f, CELL), v3(0, -0.9f, 0), C_WALL, A_SOLID);
        solid(g, -0.3f, 0, 0, 0, 1.1f, CELL, C_RAIL, BF_NOBOTTOM, true);
    }
    if (g->cx == GRID - 1) {
        if (g->mb) mb_quad(g->mb, v3(CELL, 0, 0), v3(CELL, 0, CELL), v3(CELL, -0.9f, CELL), v3(CELL, -0.9f, 0), C_WALL, A_SOLID);
        solid(g, CELL - 0.3f, 0, 0, CELL, 1.1f, CELL, C_RAIL, BF_NOBOTTOM, true);
    }
    if (g->cz == GRID - 1) {
        if (g->mb) mb_quad(g->mb, v3(0, 0, CELL), v3(CELL, 0, CELL), v3(CELL, -0.9f, CELL), v3(0, -0.9f, CELL), C_WALL, A_SOLID);
        solid(g, 0, 0, CELL - 0.3f, CELL, 1.1f, CELL, C_RAIL, BF_NOBOTTOM, true);
    }
    if (g->cx == 12) solid(g, 0, 0, ROADW, 0.3f, 1.1f, CELL, C_RAIL, BF_NOBOTTOM, true);   // east canal bank

    // each building gets its own RNG so visual-only randomness (window lights)
    // can never shift collision-relevant randomness (container stacks)
    for (int i = 0; i < L->n; i++) {
        Rng br = rng_seeded(hash3(g->cx * 131 + i, g->cz, SEED + 3));
        draw_bld(g, &L->b[i], &br, false);
    }
    (void)r;

    // stunt ramps that start in this cell
    for (int i = 0; i < NUM_RAMPS; i++) {
        if (kRampDef[i].cx != g->cx || kRampDef[i].cz != g->cz) continue;
        const Ramp* rp = &s_ramps[i];
        if (g->mb) mb_wedge(g->mb, rp->x0 - g->ox, rp->z0 - g->oz, rp->x1 - g->ox, rp->z1 - g->oz, rp->h, rp->dir, 0xE0A020);
    }
    // race start gantry
    if (L->poi == POI_RACE) {
        solid(g, 0.2f, 0, 23.8f, 0.6f, 6.5f, 24.2f, C_POLE, BF_SIDES, true);
        solid(g, 11.4f, 0, 23.8f, 11.8f, 6.5f, 24.2f, C_POLE, BF_SIDES, true);
        for (int i = 0; i < 8; i++)
            glow(g, 0.4f + i * 1.4f, 5.2f, 23.7f, 1.8f + i * 1.4f, 6.4f, 24.3f, (i & 1) ? 0x202020 : 0xF0F0F0, BF_ALL);
    }
}

static void cell_pass1(Gen* g, const Layout* L)
{
    int d = g->d;
    Rng r = rng_seeded(hash3(g->cx, g->cz, SEED + 2));
    markings(g);
    if (d == D_CANAL) return;

    // traffic light pole at the SW corner (lamp heads drawn dynamically)
    solid(g, 12.25f, 0, 12.25f, 12.55f, 4.6f, 12.55f, C_POLE, BF_SIDES, false);
    solid(g, 12.1f, 4.4f, 12.1f, 12.7f, 5.6f, 12.7f, 0x26282C, BF_ALL, false);
    add_col(g, 12.1f, 12.1f, 12.7f, 12.7f, 5.6f);
    // street lamps on the other corners
    lamp(g, 63.6f, 12.4f, -1, 0);
    lamp(g, 63.6f, 63.6f, -1, 0);
    lamp(g, 12.4f, 63.6f, 1, 0);

    switch (d) {
        case D_MIDTOWN:
        case D_DOWNTOWN:
            for (int i = 0; i < 4; i++) {
                if (rng_f(&r) < (d == D_DOWNTOWN ? 0.25f : 0.5f)) tree(g, 12.7f, 25.0f + i * 10.0f, &r);
                if (rng_f(&r) < (d == D_DOWNTOWN ? 0.25f : 0.5f)) tree(g, 25.0f + i * 10.0f, 12.7f, &r);
            }
            if (rng_f(&r) < 0.4f) {
                if (g->mb) mb_cyl(g->mb, 12.7f, 46.0f, 0.2f, 0, 0.8f, 6, 0xC83232, A_SOLID, true);
                add_col(g, 12.5f, 45.8f, 12.9f, 46.2f, 0.8f);
            }
            break;
        case D_SUBURBS:
            for (int i = 0; i < 4; i++) {
                float lx = (i & 1) ? 40.0f : 16.0f, lz = (i & 2) ? 40.0f : 16.0f;
                if (rng_f(&r) < 0.8f) tree(g, lx + rng_range(&r, 2, 5), lz + rng_range(&r, 15, 18), &r);
                if (rng_f(&r) < 0.5f) tree(g, lx + rng_range(&r, 15, 18), lz + rng_range(&r, 2, 5), &r);
                // hedge along the back of each lot
                solid(g, lx + 1, 0, lz + 19.2f, lx + 19, 0.9f, lz + 19.8f, 0x3C7A34, BF_NOBOTTOM, false);
            }
            break;
        case D_PARK: {
            bool pond = false;
            for (int i = 0; i < L->n; i++) if (L->b[i].kind == K_POND || L->b[i].kind == K_GAZEBO) pond = true;
            int n = 6 + rng_int(&r, 5);
            for (int i = 0; i < n; i++) {
                float x = rng_range(&r, 17, 59), z = rng_range(&r, 17, 59);
                if (pond && x > 24 && x < 52 && z > 24 && z < 52) continue;
                if (fabsf(x - 38) < 2.5f || fabsf(z - 38) < 2.5f) continue;   // keep paths clear
                tree(g, x, z, &r);
            }
            solid(g, 30.0f, 0, 36.2f, 32.0f, 0.5f, 36.8f, 0x8A5A30, BF_NOBOTTOM, true);   // bench
        } break;
        case D_BEACH:
            for (int i = 0; i < 4; i++) palm(g, 20.0f + i * 12.0f + rng_range(&r, -2, 2), 22.0f + rng_range(&r, 0, 8), &r);
            for (int i = 0; i < 3; i++) {
                float x = 22.0f + i * 13.0f, z = 52.0f + rng_range(&r, -3, 3);
                solid(g, x - 0.05f, 0, z - 0.05f, x + 0.05f, 2.2f, z + 0.05f, 0xE8E8E8, BF_SIDES, false);
                u32 uc = PICK(kKiosk, &r);
                if (g->mb) mb_cone(g->mb, x, z, 1.6f, 1.9f, 2.6f, 6, uc);
            }
            break;
        case D_INDUSTRY:
        case D_HARBOR:
            for (int i = 0; i < 3; i++) {
                float x = rng_range(&r, 18, 56), z = rng_range(&r, 53, 58);
                bool clear = true;
                for (int k = 0; k < L->n; k++)
                    if (x > L->b[k].x0 - 1.5f && x < L->b[k].x1 + 1.5f && z > L->b[k].z0 - 1.5f && z < L->b[k].z1 + 1.5f) clear = false;
                if (clear) solid(g, x, 0, z, x + 1.2f, 1.2f, z + 1.2f, 0x9A7448, BF_NOBOTTOM, true);
            }
            break;
        default: break;
    }
}

static void gen_cell(int cx, int cz, MeshB* mb, Box* boxes, int maxBoxes, int* nBoxes, int* nLow)
{
    Gen g;
    memset(&g, 0, sizeof g);
    g.mb = mb;
    g.box = boxes;
    g.maxb = maxBoxes;
    g.cx = cx;
    g.cz = cz;
    g.ox = cx * CELL;
    g.oz = cz * CELL;
    g.d = city_district(cx, cz);
    Layout L;
    layout_cell(cx, cz, &L);
    cell_pass0(&g, &L);
    if (nLow) *nLow = mb ? mb->n : 0;
    cell_pass1(&g, &L);
    if (nBoxes) *nBoxes = g.nb;
}

// ------------------------------------------------------------------ init / collision build
void city_init(void)
{
    for (int i = 0; i < NUM_RAMPS; i++) {
        float ox = kRampDef[i].cx * CELL, oz = kRampDef[i].cz * CELL;
        Ramp* r = &s_ramps[i];
        r->h = kRampDef[i].h;
        r->dir = kRampDef[i].dir;
        if (kRampDef[i].road == 0) {
            // NS road: lane x depends on direction (+z travels in the west lane)
            float lx0 = (r->dir == 2) ? 0.8f : 6.4f;
            r->x0 = ox + lx0; r->x1 = ox + lx0 + 4.8f;
            r->z0 = oz + kRampDef[i].a; r->z1 = oz + kRampDef[i].b;
        } else {
            float lz0 = (r->dir == 0) ? 6.4f : 0.8f;
            r->z0 = oz + lz0; r->z1 = oz + lz0 + 4.8f;
            r->x0 = ox + kRampDef[i].a; r->x1 = ox + kRampDef[i].b;
        }
    }
    s_boxCap = 8192;
    s_boxes = (Box*)malloc(sizeof(Box) * (size_t)s_boxCap);
    s_boxCount = 0;
    s_buildNext = 0;
    memset(s_cellN, 0, sizeof s_cellN);
    memset(s_cellSlot, -1, sizeof s_cellSlot);
    memset(s_need, 0, sizeof s_need);
    for (int i = 0; i < MAX_SLOTS; i++) {
        s_slot[i].first = i * SLOT_VERTS;
        s_slot[i].ready = false;
        s_slot[i].cx = s_slot[i].cz = -1;
    }
}

int city_build_collision(int budget)
{
    Box tmp[MAX_CELL_BOXES];
    while (budget-- > 0 && s_buildNext < GRID * GRID) {
        int cx = s_buildNext % GRID, cz = s_buildNext / GRID;
        int n = 0;
        if (city_cell_land(cx, cz)) gen_cell(cx, cz, NULL, tmp, MAX_CELL_BOXES, &n, NULL);
        if (s_boxCount + n > s_boxCap) {
            int nc = s_boxCap * 2;
            Box* nb = (Box*)realloc(s_boxes, sizeof(Box) * (size_t)nc);
            if (!nb) { LOGE("city: out of memory for collision"); n = 0; }
            else { s_boxes = nb; s_boxCap = nc; }
        }
        s_cellStart[s_buildNext] = s_boxCount;
        s_cellN[s_buildNext] = (u8)n;
        if (n) memcpy(&s_boxes[s_boxCount], tmp, sizeof(Box) * (size_t)n);
        s_boxCount += n;
        s_buildNext++;
    }
    if (s_buildNext >= GRID * GRID) LOGI("city: %d collision boxes", s_boxCount);
    return GRID * GRID - s_buildNext;
}

const Box* city_cell_boxes(int cx, int cz, int* n)
{
    if (cx < 0 || cz < 0 || cx >= GRID || cz >= GRID || !s_boxes) { *n = 0; return NULL; }
    int i = cz * GRID + cx;
    if (i >= s_buildNext) { *n = 0; return NULL; }
    *n = s_cellN[i];
    return &s_boxes[s_cellStart[i]];
}

// ------------------------------------------------------------------ physics queries
bool city_collide(float* x, float* z, float r, float y, V3* normal)
{
    bool hit = false;
    V3 nsum = v3(0, 0, 0);
    int cx0 = (int)floorf((*x - r - 1.0f) / CELL), cx1 = (int)floorf((*x + r + 1.0f) / CELL);
    int cz0 = (int)floorf((*z - r - 1.0f) / CELL), cz1 = (int)floorf((*z + r + 1.0f) / CELL);
    for (int cz = cz0; cz <= cz1; cz++) {
        for (int cx = cx0; cx <= cx1; cx++) {
            int n;
            const Box* b = city_cell_boxes(cx, cz, &n);
            for (int i = 0; i < n; i++, b++) {
                if (y >= b->y1 - 0.05f) continue;
                float qx = clampf(*x, b->x0, b->x1), qz = clampf(*z, b->z0, b->z1);
                float dx = *x - qx, dz = *z - qz;
                float d2 = dx * dx + dz * dz;
                if (d2 >= r * r) continue;
                float nx, nz, push;
                if (d2 > 1e-8f) {
                    float d = sqrtf(d2);
                    nx = dx / d; nz = dz / d; push = r - d;
                } else {
                    // center inside the box: leave by the shortest side
                    float l = *x - b->x0, rr = b->x1 - *x, f = *z - b->z0, bk = b->z1 - *z;
                    float m = minf(minf(l, rr), minf(f, bk));
                    if (m == l) { nx = -1; nz = 0; push = l + r; }
                    else if (m == rr) { nx = 1; nz = 0; push = rr + r; }
                    else if (m == f) { nx = 0; nz = -1; push = f + r; }
                    else { nx = 0; nz = 1; push = bk + r; }
                }
                *x += nx * push;
                *z += nz * push;
                nsum.x += nx;
                nsum.z += nz;
                hit = true;
            }
        }
    }
    if (normal) *normal = v3_norm(nsum);
    return hit;
}

float city_ray_frac(V3 a, V3 b)
{
    V3 d = v3_sub(b, a);
    float len = v3_len(d);
    if (len < 0.01f) return 1.0f;
    int steps = (int)(len / 1.0f) + 1;
    for (int s = 1; s <= steps; s++) {
        float t = (float)s / steps;
        V3 p = v3_madd(a, d, t);
        int cx = (int)floorf(p.x / CELL), cz = (int)floorf(p.z / CELL), n;
        const Box* bx = city_cell_boxes(cx, cz, &n);
        for (int i = 0; i < n; i++, bx++)
            if (p.x > bx->x0 && p.x < bx->x1 && p.z > bx->z0 && p.z < bx->z1 && p.y < bx->y1)
                return (float)(s - 1) / steps;
    }
    return 1.0f;
}

bool city_in_water(float x, float z)
{
    if (x < 0 || x >= WORLD_MAX || z >= WORLD_MAX) return true;
    if (z < LAND_Z0 * CELL) {
        if (x >= PIER_X0 && x <= PIER_X1 && z >= PIER_Z0) return false;
        return true;
    }
    int cx = (int)(x / CELL);
    if (cx == 11) {
        float lx = x - cx * CELL, lz = z - floorf(z / CELL) * CELL;
        return lx > ROADW && lz > ROADW;
    }
    return false;
}

int city_ramp_count(void) { return NUM_RAMPS; }
const Ramp* city_ramp(int i) { return (i >= 0 && i < NUM_RAMPS) ? &s_ramps[i] : NULL; }

int city_ramp_at(float x, float z)
{
    for (int i = 0; i < NUM_RAMPS; i++) {
        const Ramp* r = &s_ramps[i];
        if (x >= r->x0 && x <= r->x1 && z >= r->z0 && z <= r->z1) return i;
    }
    return -1;
}

float city_ground_y(float x, float z)
{
    int i = city_ramp_at(x, z);
    if (i < 0) return 0.0f;
    const Ramp* r = &s_ramps[i];
    float t;
    switch (r->dir) {
        case 0:  t = (x - r->x0) / (r->x1 - r->x0); break;
        case 1:  t = (r->x1 - x) / (r->x1 - r->x0); break;
        case 2:  t = (z - r->z0) / (r->z1 - r->z0); break;
        default: t = (r->z1 - z) / (r->z1 - r->z0); break;
    }
    return clampf(t, 0, 1) * r->h;
}

bool city_on_road(float x, float z)
{
    if (z < LAND_Z0 * CELL || x < 0 || x >= WORLD_MAX || z >= WORLD_MAX) return false;
    float lx = x - floorf(x / CELL) * CELL, lz = z - floorf(z / CELL) * CELL;
    return lx < ROADW || lz < ROADW;
}

// ------------------------------------------------------------------ roads
bool city_node_ok(int i, int j) { return i >= 0 && i < GRID && j >= LAND_Z0 && j < GRID; }
V3 city_node(int i, int j) { return v3(i * CELL + ROADW * 0.5f, 0, j * CELL + ROADW * 0.5f); }

bool city_light_green(int i, int j, int axis, float time)
{
    float period = 14.0f;
    float ph = fmodf(time + (float)(hash3(i, j, 9) % 140) * 0.1f, period);
    if (axis == 0) return ph < 6.5f;
    return ph >= 7.0f && ph < 13.5f;
}

bool city_nearest_node(V3 p, int* i, int* j)
{
    *i = clampi((int)floorf((p.x - 6.0f) / CELL + 0.5f), 0, GRID - 1);
    *j = clampi((int)floorf((p.z - 6.0f) / CELL + 0.5f), LAND_Z0, GRID - 1);
    return city_node_ok(*i, *j);
}

bool city_random_lane(Rng* r, V3 near, float minD, float maxD, V3* pos, float* yaw,
                      int* ni, int* nj, int* dx, int* dz)
{
    for (int tries = 0; tries < 24; tries++) {
        int i = (int)floorf(near.x / CELL) + rng_int(r, 9) - 4;
        int j = (int)floorf(near.z / CELL) + rng_int(r, 9) - 4;
        if (!city_node_ok(i, j)) continue;
        int dir = rng_int(r, 4);
        int ddx = dir == 0 ? 1 : dir == 1 ? -1 : 0;
        int ddz = dir == 2 ? 1 : dir == 3 ? -1 : 0;
        if (!city_node_ok(i + ddx, j + ddz)) continue;
        V3 a = city_node(i, j);
        float yw = atan2f((float)ddx, (float)ddz);
        V3 right = heading_right(yw);
        float along = rng_range(r, 12.0f, 50.0f);
        V3 p = v3(a.x + ddx * along + right.x * LANE_OFF, 0, a.z + ddz * along + right.z * LANE_OFF);
        float dist = dist2d(p, near);
        if (dist < minD || dist > maxD) continue;
        *pos = p; *yaw = yw; *ni = i + ddx; *nj = j + ddz; *dx = ddx; *dz = ddz;
        return true;
    }
    return false;
}

V3 city_sidewalk_corner(int bx, int bz, int corner)
{
    float ox = bx * CELL, oz = bz * CELL;
    switch (corner & 3) {
        case 0:  return v3(ox + 13.5f, SW_Y, oz + 13.5f);
        case 1:  return v3(ox + 62.5f, SW_Y, oz + 13.5f);
        case 2:  return v3(ox + 62.5f, SW_Y, oz + 62.5f);
        default: return v3(ox + 13.5f, SW_Y, oz + 62.5f);
    }
}

V3 city_random_sidewalk(Rng* r, V3 near, float minD, float maxD, int* bx, int* bz, int* corner)
{
    for (int tries = 0; tries < 24; tries++) {
        int cx = (int)floorf(near.x / CELL) + rng_int(r, 7) - 3;
        int cz = (int)floorf(near.z / CELL) + rng_int(r, 7) - 3;
        int d = city_district(cx, cz);
        if (d == D_SEA || d == D_CANAL) continue;
        int c = rng_int(r, 4);
        V3 a = city_sidewalk_corner(cx, cz, c), b = city_sidewalk_corner(cx, cz, c + 1);
        V3 p = v3_lerp(a, b, rng_f(r));
        float dist = dist2d(p, near);
        if (dist < minD || dist > maxD) continue;
        *bx = cx; *bz = cz; *corner = c;
        return p;
    }
    *bx = -1;
    return near;
}

// ------------------------------------------------------------------ streaming
static int find_slot(void)
{
    int best = -1;
    u32 bestUsed = 0xFFFFFFFFu;
    for (int i = 0; i < MAX_SLOTS; i++) {
        Slot* s = &s_slot[i];
        if (!s->ready) return i;
        if (s_need[s->cz][s->cx] == s_frame) continue;      // still wanted
        if (s->used + 2 >= s_frame) continue;                // GPU may still read it
        if (s->used < bestUsed) { bestUsed = s->used; best = i; }
    }
    return best;
}

static void build_slot(int si, int cx, int cz)
{
    Slot* s = &s_slot[si];
    if (s->ready && s->cx >= 0) s_cellSlot[s->cz][s->cx] = -1;
    MeshB mb;
    mb_init(&mb, gfx3d_pool() + s->first, SLOT_VERTS);
    int nLow = 0;
    gen_cell(cx, cz, &mb, NULL, 0, NULL, &nLow);
    if (mb.overflow) LOGW("chunk %d,%d overflow", cx, cz);
    s->cx = (s16)cx; s->cz = (s16)cz;
    s->nLow = nLow; s->nAll = mb.n;
    s->used = s_frame;
    s->ready = true;
    s_cellSlot[cz][cx] = (s8)si;
    gfx3d_pool_flush(s->first, mb.n);
}

void city_stream(V3 c, float radius, int budget)
{
    s_frame++;
    int ccx = (int)floorf(c.x / CELL), ccz = (int)floorf(c.z / CELL);
    int R = (int)(radius / CELL) + 1;
    // mark needed cells
    for (int dz = -R; dz <= R; dz++) {
        for (int dx = -R; dx <= R; dx++) {
            int cx = ccx + dx, cz = ccz + dz;
            if (!city_cell_land(cx, cz)) continue;
            float qx = clampf(c.x, cx * CELL, (cx + 1) * CELL), qz = clampf(c.z, cz * CELL, (cz + 1) * CELL);
            if (len2d(c.x - qx, c.z - qz) > radius) continue;
            s_need[cz][cx] = s_frame;
        }
    }
    // generate missing ones nearest first (ring order)
    for (int ring = 0; ring <= R && budget > 0; ring++) {
        for (int dz = -ring; dz <= ring && budget > 0; dz++) {
            for (int dx = -ring; dx <= ring && budget > 0; dx++) {
                if (abs(dx) != ring && abs(dz) != ring) continue;
                int cx = ccx + dx, cz = ccz + dz;
                if (!city_cell_land(cx, cz)) continue;
                if (s_need[cz][cx] != s_frame || s_cellSlot[cz][cx] >= 0) continue;
                int si = find_slot();
                if (si < 0) return;
                build_slot(si, cx, cz);
                budget--;
            }
        }
    }
}

int city_slots_used(void)
{
    int n = 0;
    for (int i = 0; i < MAX_SLOTS; i++) if (s_slot[i].ready) n++;
    return n;
}

void city_draw(float drawDist, float lodDist)
{
    const Cam* cam = gfx3d_cam();
    int cx0 = clampi((int)floorf((cam->pos.x - drawDist) / CELL), 0, GRID - 1);
    int cx1 = clampi((int)floorf((cam->pos.x + drawDist) / CELL), 0, GRID - 1);
    int cz0 = clampi((int)floorf((cam->pos.z - drawDist) / CELL), 0, GRID - 1);
    int cz1 = clampi((int)floorf((cam->pos.z + drawDist) / CELL), 0, GRID - 1);
    for (int cz = cz0; cz <= cz1; cz++) {
        for (int cx = cx0; cx <= cx1; cx++) {
            int si = s_cellSlot[cz][cx];
            if (si < 0) continue;
            Slot* s = &s_slot[si];
            float mx = cx * CELL + CELL * 0.5f, mz = cz * CELL + CELL * 0.5f;
            float d = len2d(mx - cam->pos.x, mz - cam->pos.z);
            if (d > drawDist + 46.0f) continue;
            float tall = city_district(cx, cz) == D_DOWNTOWN ? 60.0f : 18.0f;
            if (!gfx3d_sphere_visible(v3(mx, tall * 0.5f, mz - (cz == LAND_Z0 ? 10.0f : 0.0f)), 52.0f + tall * 0.5f)) continue;
            gfx3d_draw_pool(s->first, d > lodDist ? s->nLow : s->nAll, v3(cx * CELL, 0, cz * CELL));
            s->used = s_frame;
        }
    }
}

void city_draw_dynamic(float time)
{
    const Cam* cam = gfx3d_cam();
    const Env* env = gfx3d_env();
    float dd = env->fogEnd + 20.0f;
    int ccx = (int)floorf(cam->pos.x / CELL), ccz = (int)floorf(cam->pos.z / CELL);
    int R = (int)(dd / CELL) + 1;
    // sea tiles
    for (int dz = -R; dz <= R; dz++) {
        for (int dx = -R; dx <= R; dx++) {
            int cx = ccx + dx, cz = ccz + dz;
            if (city_cell_land(cx, cz)) continue;
            float x0 = cx * CELL, z0 = cz * CELL;
            float qx = clampf(cam->pos.x, x0, x0 + CELL), qz = clampf(cam->pos.z, z0, z0 + CELL);
            if (len2d(cam->pos.x - qx, cam->pos.z - qz) > dd) continue;
            float w = 0.5f + 0.5f * sinf(time * 0.8f + (cx * 1.7f + cz * 2.3f));
            u32 c = rgb_lerp(C_WATER, 0x3A7CAE, w * 0.5f);
            dyn_quad(v3(x0, -0.9f, z0), v3(x0 + CELL, -0.9f, z0), v3(x0 + CELL, -0.9f, z0 + CELL), v3(x0, -0.9f, z0 + CELL), c, A_SOLID);
        }
    }
    // traffic light lamps
    int r2 = 2;
    for (int j = ccz - r2; j <= ccz + r2; j++) {
        for (int i = ccx - r2; i <= ccx + r2; i++) {
            if (!city_node_ok(i, j) || city_district(i, j) == D_CANAL) continue;
            V3 p = v3(i * CELL + 12.4f, 4.8f, j * CELL + 12.4f);
            if (dist2d(p, cam->pos) > 110.0f) continue;
            bool gx = city_light_green(i, j, 0, time), gz = city_light_green(i, j, 1, time);
            Mat34 m;
            mat34_trs(&m, v3(p.x - 0.36f, p.y, p.z), 0, 0, 0, v3(0.12f, 0.45f, 0.4f));
            dyn_box(&m, gx ? 0x30FF60 : 0xFF3030, A_GLOW);
            mat34_trs(&m, v3(p.x, p.y, p.z - 0.36f), 0, 0, 0, v3(0.4f, 0.45f, 0.12f));
            dyn_box(&m, gz ? 0x30FF60 : 0xFF3030, A_GLOW);
        }
    }
}
