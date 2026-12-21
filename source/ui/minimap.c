// minimap.c - see minimap.h
#include "ui/minimap.h"
#include "ui/ui2d.h"
#include "game.h"
#include "world/city.h"
#include "gameplay/mission.h"
#include "gameplay/side.h"
#include "render/camera.h"
#include "engine/config.h"
#include "world/places.h"
#include "gameplay/gps.h"
#include "ui/mapview.h"

typedef struct {
    float sx, sy;          // screen center
    float x0, y0, x1, y1;  // clip rect
    float s;               // meters per pixel
    V3 c;                  // world center
    bool rot;
    float fx, fz, rx, rz;  // camera forward/right (heading-up)
} Xf;

static void xf(const Xf* m, float wx, float wz, float* ox, float* oy)
{
    float dx = wx - m->c.x, dz = wz - m->c.z;
    if (m->rot) {
        *ox = m->sx + (dx * m->rx + dz * m->rz) / m->s;
        *oy = m->sy - (dx * m->fx + dz * m->fz) / m->s;
    } else {
        *ox = m->sx - dx / m->s;     // +x is west in this right-handed world
        *oy = m->sy - dz / m->s;
    }
}

// Sutherland-Hodgman clip of a convex polygon against the rect, then fan-fill.
static void fill_clipped(const Xf* m, const float* px, const float* py, int n, u32 c)
{
    float ax[12], ay[12], bx[12], by[12];
    int na = n;
    for (int i = 0; i < n; i++) { ax[i] = px[i]; ay[i] = py[i]; }
    for (int edge = 0; edge < 4; edge++) {
        int nb = 0;
        for (int i = 0; i < na; i++) {
            int j = (i + 1) % na;
            float x0 = ax[i], y0 = ay[i], x1 = ax[j], y1 = ay[j];
            float d0, d1;
            switch (edge) {
                case 0:  d0 = x0 - m->x0; d1 = x1 - m->x0; break;
                case 1:  d0 = m->x1 - x0; d1 = m->x1 - x1; break;
                case 2:  d0 = y0 - m->y0; d1 = y1 - m->y0; break;
                default: d0 = m->y1 - y0; d1 = m->y1 - y1; break;
            }
            if (d0 >= 0 && nb < 12) { bx[nb] = x0; by[nb] = y0; nb++; }
            if ((d0 >= 0) != (d1 >= 0) && nb < 12) {
                float t = d0 / (d0 - d1);
                bx[nb] = x0 + (x1 - x0) * t;
                by[nb] = y0 + (y1 - y0) * t;
                nb++;
            }
        }
        na = nb;
        for (int i = 0; i < na; i++) { ax[i] = bx[i]; ay[i] = by[i]; }
        if (na < 3) return;
    }
    for (int i = 1; i + 1 < na; i++) ui_tri(ax[0], ay[0], ax[i], ay[i], ax[i + 1], ay[i + 1], c);
}

static void rect_world(const Xf* m, float x0, float z0, float x1, float z1, u32 c)
{
    float px[4], py[4];
    xf(m, x0, z0, &px[0], &py[0]);
    xf(m, x1, z0, &px[1], &py[1]);
    xf(m, x1, z1, &px[2], &py[2]);
    xf(m, x0, z1, &px[3], &py[3]);
    fill_clipped(m, px, py, 4, c);
}

static bool in_rect(const Xf* m, float x, float y) { return x >= m->x0 && x <= m->x1 && y >= m->y0 && y <= m->y1; }

static void clamp_edge(const Xf* m, float* x, float* y)
{
    float cx = (m->x0 + m->x1) * 0.5f, cy = (m->y0 + m->y1) * 0.5f;
    float dx = *x - cx, dy = *y - cy;
    float hx = (m->x1 - m->x0) * 0.5f - 5, hy = (m->y1 - m->y0) * 0.5f - 5;
    float k = 1.0f;
    if (fabsf(dx) > hx) k = minf(k, hx / fabsf(dx));
    if (fabsf(dy) > hy) k = minf(k, hy / fabsf(dy));
    *x = cx + dx * k;
    *y = cy + dy * k;
}

static void blip(const Xf* m, V3 p, u32 c, float r, bool clampToEdge, int shape)
{
    float x, y;
    xf(m, p.x, p.z, &x, &y);
    if (!in_rect(m, x, y)) {
        if (!clampToEdge) return;
        clamp_edge(m, &x, &y);
    }
    switch (shape) {
        case 1: ui_tri(x, y - r * 1.3f, x - r, y + r * 0.6f, x + r, y + r * 0.6f, c); break;   // triangle
        case 2: ui_rect(x - r, y - r, r * 2, r * 2, c); break;                                  // square
        case 3: ui_star(x, y, r * 1.3f, c); break;
        default: ui_circle(x, y, r, c); break;
    }
}

static void draw_world(const Xf* m, float range)
{
    ui_rect(m->x0, m->y0, m->x1 - m->x0, m->y1 - m->y0, UIC(0x1E4A78, 255));   // sea
    rect_world(m, 0, LAND_Z0 * CELL, WORLD_MAX, WORLD_MAX, UIC(0x50545C, 255));  // island = road color
    int cx0 = clampi((int)floorf((m->c.x - range) / CELL), 0, GRID - 1), cx1 = clampi((int)floorf((m->c.x + range) / CELL), 0, GRID - 1);
    int cz0 = clampi((int)floorf((m->c.z - range) / CELL), 0, GRID - 1), cz1 = clampi((int)floorf((m->c.z + range) / CELL), 0, GRID - 1);
    for (int cz = cz0; cz <= cz1; cz++) {
        for (int cx = cx0; cx <= cx1; cx++) {
            int d = city_district(cx, cz);
            if (d == D_SEA) continue;
            float ox = cx * CELL, oz = cz * CELL;
            rect_world(m, ox + ROADW, oz + ROADW, ox + CELL, oz + CELL, UIC(city_district_color(d), 255));
        }
    }
}

static void draw_route(const Xf* m)
{
    V3 pts[96];
    int n = gps_points(pts, 96);
    if (n < 2) return;
    u32 col = gps_color();
    for (int pass = 0; pass < 2; pass++) {
        float th = pass == 0 ? 4.5f : 2.5f;
        u32 c = pass == 0 ? UIC(0x14182A, 200) : UIC(col, 255);
        float px = 0, py = 0;
        for (int i = 0; i < n; i++) {
            float x, y;
            xf(m, pts[i].x, pts[i].z, &x, &y);
            if (i > 0) {
                // clip each segment to the radar square (Liang-Barsky)
                float x0 = px, y0 = py, dx = x - px, dy = y - py, t0 = 0, t1 = 1;
                float pq[4][2] = { { -dx, x0 - m->x0 }, { dx, m->x1 - x0 }, { -dy, y0 - m->y0 }, { dy, m->y1 - y0 } };
                bool vis = true;
                for (int k = 0; k < 4 && vis; k++) {
                    float pp = pq[k][0], q = pq[k][1];
                    if (fabsf(pp) < 1e-6f) { if (q < 0) vis = false; continue; }
                    float t = q / pp;
                    if (pp < 0) { if (t > t1) vis = false; else if (t > t0) t0 = t; }
                    else { if (t < t0) vis = false; else if (t < t1) t1 = t; }
                }
                if (vis) ui_line(x0 + dx * t0, y0 + dy * t0, x0 + dx * t1, y0 + dy * t1, th, c);
            }
            px = x; py = y;
        }
    }
    float dx, dy;
    V3 d = gps_dest();
    xf(m, d.x, d.z, &dx, &dy);
    if (!in_rect(m, dx, dy)) clamp_edge(m, &dx, &dy);
    mapview_icon(dx, dy, 4.0f, SH_FLAG, col, 0);
}

static void draw_blips(const Xf* m, bool full)
{
    float r = full ? 3.0f : 3.5f;
    draw_route(m);
    // places from the shared database (same filters as the full map; street furniture only close up)
    for (int i = 0; i < places_count(); i++) {
        const Place* p = place_get(i);
        if (!place_visible(i)) continue;
        const CategoryDef* c = place_cat(p->cat);
        if (c->minor && m->s > 1.6f) continue;
        if (p->cat == PC_MISSION) continue;     // drawn below as the mission marker
        float x, y;
        xf(m, p->pos.x, p->pos.z, &x, &y);
        bool pinned = p->cat == PC_MARKER;
        if (!in_rect(m, x, y)) {
            if (!pinned) continue;
            clamp_edge(m, &x, &y);
        }
        mapview_icon(x, y, c->minor ? 2.6f : 3.4f, c->shape, place_color(i), 0);
    }
    // police
    bool ph = fmodf(g.time, 0.5f) < 0.25f;
    for (int i = 0; i < MAX_VEH; i++) {
        Vehicle* v = &g.veh[i];
        if (!v->active || v->wrecked) continue;
        if (v->ai == AI_POLICE || v->ai == AI_BLOCK || v->ai == AI_HELI)
            blip(m, v->pos, ph ? UIC(0xFF3030, 255) : UIC(0x3050FF, 255), v->ai == AI_HELI ? 4.5f : 3.0f, false, 0);
    }
    for (int i = 0; i < MAX_PEDS; i++) {
        Ped* p = &g.ped[i];
        if (!p->active || p->state == PS_KO) continue;
        if (p->kind == PK_COP || p->kind == PK_SWAT) blip(m, p->pos, ph ? UIC(0xFF3030, 255) : UIC(0x3050FF, 255), 2.0f, false, 0);
        else if (p->hostile || p->kind == PK_GUARD) blip(m, p->pos, UIC(0xFF8040, 255), 2.2f, false, 0);
    }
    // markers (colorblind mode: distinct shapes)
    V3 mp; u32 mc;
    if (mission_marker(&mp, &mc)) blip(m, mp, UIC(mc, 255), r + 1.5f, true, cfg.colorblind ? 3 : 0);
    if (side_marker(&mp, &mc)) blip(m, mp, UIC(mc, 255), r + 1.0f, true, cfg.colorblind ? 2 : 0);
    // player arrow
    float px, py;
    xf(m, g.pl.pos.x, g.pl.pos.z, &px, &py);
    if (in_rect(m, px, py)) {
        float yaw = g.pl.state == PL_DRIVE && g.pl.veh >= 0 ? g.veh[g.pl.veh].yaw : g.pl.yaw;
        V3 f = heading_fwd(yaw);
        float ax, ay, bx, by;
        xf(m, g.pl.pos.x + f.x * 8 * m->s, g.pl.pos.z + f.z * 8 * m->s, &ax, &ay);
        float dx = ax - px, dy = ay - py;
        float l = sqrtf(dx * dx + dy * dy);
        if (l < 0.01f) l = 1;
        dx /= l; dy /= l;
        bx = -dy; by = dx;
        ui_tri(px + dx * 7, py + dy * 7, px - dx * 4 + bx * 5, py - dy * 4 + by * 5, px - dx * 4 - bx * 5, py - dy * 4 - by * 5, UIC(0xFFFFFF, 255));
        ui_tri(px + dx * 5, py + dy * 5, px - dx * 2.5f + bx * 3, py - dy * 2.5f + by * 3, px - dx * 2.5f - bx * 3, py - dy * 2.5f - by * 3, UIC(0xFF4060, 255));
    }
}

void minimap_draw_radar(float cx, float cy, float half, float s, bool rotate)
{
    Xf m;
    m.sx = cx; m.sy = cy;
    m.x0 = cx - half; m.x1 = cx + half; m.y0 = cy - half; m.y1 = cy + half;
    m.s = s;
    m.c = g.pl.pos;
    m.rot = rotate;
    float yaw = camera_yaw();
    V3 f = heading_fwd(yaw), r = heading_right(yaw);
    m.fx = f.x; m.fz = f.z; m.rx = r.x; m.rz = r.z;
    draw_world(&m, half * s * 1.5f);
    draw_blips(&m, false);
    // north indicator
    if (rotate) {
        float nx, ny;
        xf(&m, g.pl.pos.x, g.pl.pos.z + 1000.0f, &nx, &ny);
        clamp_edge(&m, &nx, &ny);
        ui_circle(nx, ny, 6, UIC(0x101428, 230));
        ui_text(nx, ny - 7, 0.38f, UIC(0xFFFFFF, 255), AL_CENTER, "N");
    }
}
