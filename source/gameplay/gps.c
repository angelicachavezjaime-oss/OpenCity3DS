// gps.c - see gps.h
#include "gameplay/gps.h"
#include "world/city.h"
#include "render/camera.h"
#include "ui/hud.h"
#include "audio/audio.h"
#include <stdio.h>
#include <string.h>

#define MAXPTS    96
#define NJ        (GRID - LAND_Z0)
#define NSTATE    (GRID * NJ * 4)
#define TURN_COST 45.0f

static bool  s_on;
static V3    s_dest;
static char  s_name[32];
static u32   s_color = 0xFF50C0;
static V3    s_pts[MAXPTS];
static int   s_n, s_next;
static float s_offT, s_rerouteCool, s_etaShown;

// fast travel
static int   s_tState;           // 0 idle, 1 fading out, 2 fading in
static float s_tT;
static V3    s_tDest;
static int   s_tFare;
static char  s_tName[32];

// ------------------------------------------------------------------ routing
// state = ((i * NJ + (j - LAND_Z0)) * 4 + dir); dir: 0 +x, 1 -x, 2 +z, 3 -z
static float s_cost[NSTATE];
static s16   s_prev[NSTATE];
static u8    s_done[NSTATE];
typedef struct { float c; s16 s; } HeapE;
static HeapE s_heap[NSTATE * 4];          // every edge can push once: never drops an entry
static int   s_hn;

static const int kDI[4] = { 1, -1, 0, 0 }, kDJ[4] = { 0, 0, 1, -1 };

static void heap_push(float c, int s)
{
    if (s_hn >= (int)(sizeof s_heap / sizeof s_heap[0])) return;
    int i = s_hn++;
    while (i > 0) {
        int p = (i - 1) >> 1;
        if (s_heap[p].c <= c) break;
        s_heap[i] = s_heap[p];
        i = p;
    }
    s_heap[i].c = c;
    s_heap[i].s = (s16)s;
}

static HeapE heap_pop(void)
{
    HeapE top = s_heap[0], last = s_heap[--s_hn];
    int i = 0;
    for (;;) {
        int l = i * 2 + 1, r = l + 1, m = i;
        float mc = last.c;
        if (l < s_hn && s_heap[l].c < mc) { m = l; mc = s_heap[l].c; }
        if (r < s_hn && s_heap[r].c < mc) m = r;
        if (m == i) break;
        s_heap[i] = s_heap[m];
        i = m;
    }
    if (s_hn > 0) s_heap[i] = last;
    return top;
}

static inline int st_index(int i, int j, int d) { return ((i * NJ + (j - LAND_Z0)) << 2) | d; }

static void cell_corners(V3 p, int* ci, int* cj)
{
    int cx = clampi((int)floorf(p.x / CELL), 0, GRID - 1), cz = clampi((int)floorf(p.z / CELL), LAND_Z0, GRID - 1);
    ci[0] = cx; cj[0] = cz;
    ci[1] = cx + 1; cj[1] = cz;
    ci[2] = cx; cj[2] = cz + 1;
    ci[3] = cx + 1; cj[3] = cz + 1;
}

// Dijkstra from the four corners of `from`'s cell to the four corners of `to`'s cell.
// Fills out[] with intersections (not including from/to); returns the count, or -1.
static int route_nodes(V3 from, V3 to, V3* out, int max, float* lenOut)
{
    for (int s = 0; s < NSTATE; s++) { s_cost[s] = 1e30f; s_prev[s] = -1; s_done[s] = 0; }
    s_hn = 0;
    int si[4], sj[4], ei[4], ej[4];
    cell_corners(from, si, sj);
    cell_corners(to, ei, ej);
    for (int k = 0; k < 4; k++) {
        if (!city_node_ok(si[k], sj[k])) continue;
        float c = dist2d(from, city_node(si[k], sj[k]));
        for (int d = 0; d < 4; d++) {
            int s = st_index(si[k], sj[k], d);
            if (c < s_cost[s]) { s_cost[s] = c; heap_push(c, s); }
        }
    }
    float best = 1e30f;
    int bestS = -1;
    while (s_hn > 0) {
        HeapE e = heap_pop();
        int s = e.s;
        if (s_done[s] || e.c > s_cost[s]) continue;
        s_done[s] = 1;
        if (e.c >= best) break;
        int d = s & 3, node = s >> 2;
        int i = node / NJ, j = node % NJ + LAND_Z0;
        for (int k = 0; k < 4; k++)
            if (ei[k] == i && ej[k] == j) {
                float total = e.c + dist2d(city_node(i, j), to);
                if (total < best) { best = total; bestS = s; }
            }
        for (int nd = 0; nd < 4; nd++) {
            int ni = i + kDI[nd], nj = j + kDJ[nd];
            if (!city_node_ok(ni, nj)) continue;
            if ((nd ^ 1) == d && s_prev[s] >= 0) continue;      // no U-turns mid-route
            float c = e.c + CELL + (nd != d && s_prev[s] >= 0 ? TURN_COST : 0.0f);
            int ns = st_index(ni, nj, nd);
            if (c < s_cost[ns]) { s_cost[ns] = c; s_prev[ns] = (s16)s; heap_push(c, ns); }
        }
    }
    if (bestS < 0) return -1;
    if (lenOut) *lenOut = best;
    // walk back
    int tmp[GRID * 4];
    int n = 0;
    for (int s = bestS; s >= 0 && n < (int)(sizeof tmp / sizeof tmp[0]); s = s_prev[s]) tmp[n++] = s >> 2;
    int m = 0;
    for (int k = n - 1; k >= 0 && m < max; k--) {
        int node = tmp[k];
        V3 p = city_node(node / NJ, node % NJ + LAND_Z0);
        if (m > 0 && dist2d_sq(out[m - 1], p) < 1.0f) continue;
        out[m++] = p;
    }
    return m;
}

static void build(void)
{
    s_n = 0;
    s_next = 1;
    V3 nodes[MAXPTS - 2];
    s_pts[s_n++] = g.pl.pos;
    if (dist2d(g.pl.pos, s_dest) > 70.0f) {
        int m = route_nodes(g.pl.pos, s_dest, nodes, MAXPTS - 2, NULL);
        for (int k = 0; k < m && s_n < MAXPTS - 1; k++) s_pts[s_n++] = nodes[k];
    }
    s_pts[s_n++] = s_dest;
}

float gps_route_length(V3 from, V3 to)
{
    if (dist2d(from, to) <= 70.0f) return dist2d(from, to);
    float len = 0;
    V3 tmp[MAXPTS];
    // shares the search arrays with build(), but never touches the live route points
    if (route_nodes(from, to, tmp, MAXPTS, &len) < 0) len = dist2d(from, to) * 1.3f;
    return len;
}

void gps_set(V3 dest, const char* name, u32 color)
{
    s_dest = v3(clampf(dest.x, 2, WORLD_MAX - 2), 0, clampf(dest.z, 2, WORLD_MAX - 2));
    snprintf(s_name, sizeof s_name, "%s", name ? name : "Waypoint");
    s_color = color ? color : 0xFF50C0;
    s_on = true;
    s_offT = 0;
    s_rerouteCool = 0;
    s_etaShown = 0;
    build();
}

void gps_clear(void) { s_on = false; s_n = 0; }
bool gps_active(void) { return s_on; }
V3   gps_dest(void) { return s_dest; }
const char* gps_dest_name(void) { return s_name; }
u32  gps_color(void) { return s_color; }

static float seg_dist(V3 p, V3 a, V3 b)
{
    float abx = b.x - a.x, abz = b.z - a.z;
    float l2 = abx * abx + abz * abz;
    float t = l2 > 1e-4f ? clampf(((p.x - a.x) * abx + (p.z - a.z) * abz) / l2, 0, 1) : 0;
    return len2d(p.x - (a.x + abx * t), p.z - (a.z + abz * t));
}

void gps_update(float dt)
{
    if (!s_on || s_n < 2) return;
    V3 p = g.pl.pos;
    if (dist2d(p, s_dest) < 12.0f) {
        hud_msg(s_color, "Arrived: %s", s_name);
        audio_sfx(SFX_CHECK, 0.8f, 0);
        gps_clear();
        return;
    }
    bool driving = g.pl.state == PL_DRIVE;
    float reach = driving ? 14.0f : 6.0f;
    while (s_next < s_n - 1) {
        V3 a = s_pts[s_next], b = s_pts[s_next + 1];
        bool passed = dist2d(p, b) < dist2d(a, b) - 2.0f;
        if (dist2d(p, a) < reach || passed) s_next++;
        else break;
    }
    // off the route for a moment: plan again from here
    float off = seg_dist(p, s_pts[s_next - 1], s_pts[s_next]);
    if (s_next > 1) off = minf(off, seg_dist(p, s_pts[s_next - 2], s_pts[s_next - 1]));
    if (off > 28.0f) s_offT += dt; else s_offT = 0;
    if (s_rerouteCool > 0) s_rerouteCool -= dt;
    if (s_offT > 1.2f && s_rerouteCool <= 0) { build(); s_offT = 0; s_rerouteCool = 1.5f; }
    float eta = gps_remaining() / maxf(driving && g.pl.veh >= 0 ? fabsf(g.veh[g.pl.veh].speed) : (g.pl.sprinting ? 7.0f : 4.5f),
                                       driving ? 9.0f : 4.0f);
    s_etaShown = s_etaShown <= 0 ? eta : lerpf(s_etaShown, eta, smooth_k(1.5f, dt));
}

int gps_points(V3* out, int max)
{
    if (!s_on || s_n < 2) return 0;
    int m = 0;
    out[m++] = g.pl.pos;
    for (int k = s_next; k < s_n && m < max; k++) out[m++] = s_pts[k];
    return m;
}

float gps_remaining(void)
{
    if (!s_on || s_n < 2) return 0;
    float len = dist2d(g.pl.pos, s_pts[s_next]);
    for (int k = s_next; k + 1 < s_n; k++) len += dist2d(s_pts[k], s_pts[k + 1]);
    return len;
}

float gps_eta(void) { return s_on ? s_etaShown : 0; }

int gps_turn(float* distToTurn)
{
    if (!s_on || s_n < 2) return TURN_NONE;
    float d = dist2d(g.pl.pos, s_pts[s_next]);
    for (int k = s_next; k + 1 < s_n; k++) {
        V3 a = k == s_next ? g.pl.pos : s_pts[k - 1], b = s_pts[k], c = s_pts[k + 1];
        if (k + 1 == s_n - 1 && dist2d(b, c) < 1.0f) break;
        float ax = b.x - a.x, az = b.z - a.z, bx = c.x - b.x, bz = c.z - b.z;
        float la = len2d(ax, az), lb = len2d(bx, bz);
        if (la > 1.0f && lb > 1.0f) {
            float cross = (ax * bz - az * bx) / (la * lb);
            // +x is west in this world, so a positive cross product is a right turn
            if (cross > 0.5f) { if (distToTurn) *distToTurn = d; return TURN_RIGHT; }
            if (cross < -0.5f) { if (distToTurn) *distToTurn = d; return TURN_LEFT; }
        }
        d += dist2d(b, c);
    }
    if (distToTurn) *distToTurn = gps_remaining();
    return TURN_ARRIVE;
}

// ------------------------------------------------------------------ fast travel
bool gps_travel(V3 dest, int fare, const char* name)
{
    if (s_tState != 0) return false;
    s_tState = 1;
    s_tT = 0;
    s_tDest = dest;
    s_tFare = fare;
    snprintf(s_tName, sizeof s_tName, "%s", name ? name : "your stop");
    audio_sfx(SFX_WHOOSH, 0.7f, 0);
    return true;
}

bool gps_traveling(void) { return s_tState == 1; }

float gps_travel_veil(void)
{
    if (s_tState == 1) { float t = clampf(s_tT / 0.4f, 0, 1); return t * t * (3 - 2 * t); }
    if (s_tState == 2) { float t = clampf(1.0f - s_tT / 0.7f, 0, 1); return t * t * (3 - 2 * t); }
    return 0;
}

bool gps_travel_update(float dt)
{
    if (s_tState == 1) {
        s_tT += dt;
        if (s_tT >= 0.45f) { s_tState = 2; s_tT = 0; return true; }
    } else if (s_tState == 2) {
        s_tT += dt;
        if (s_tT >= 0.7f) s_tState = 0;
    }
    return false;
}

void gps_travel_arrive(float streamRadius)
{
    Player* p = &g.pl;
    V3 d = s_tDest;
    // step onto the sidewalk side of the spot if it's inside a wall
    float x = d.x, z = d.z;
    city_collide(&x, &z, 0.4f, 0.0f, NULL);
    p->pos = v3(x, city_ground_y(x, z), z);
    p->vel = v3(0, 0, 0);
    p->onGround = true;
    p->lastSafe = p->pos;
    camera_reset();
    city_stream(p->pos, streamRadius, 64);
    if (s_tFare > 0) game_add_cash(-s_tFare, false);
    if (s_tFare > 0) hud_msg(0xFFD060, "Arrived at %s. Fare $%d.", s_tName, s_tFare);
    else hud_msg(0xFFD060, "Arrived at %s.", s_tName);
    if (s_on && dist2d(p->pos, s_dest) < 40.0f) gps_clear();
    else if (s_on) build();
}
