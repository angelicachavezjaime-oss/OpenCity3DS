// mapview.c - see mapview.h
#include "ui/mapview.h"
#include "ui/maptiles.h"
#include "ui/ui2d.h"
#include "ui/text.h"
#include "ui/ease.h"
#include "world/places.h"
#include "world/city.h"
#include "world/sky.h"
#include "gameplay/gps.h"
#include "engine/config.h"
#include <string.h>

#define MARGIN 40.0f

static float s_lab[D_COUNT][2];   // district label positions (map space)
static bool  s_labInit;

static void labels_init(void)
{
    float sx[D_COUNT] = { 0 }, sz[D_COUNT] = { 0 };
    int n[D_COUNT] = { 0 };
    for (int cz = 0; cz < GRID; cz++)
        for (int cx = 0; cx < GRID; cx++) {
            int d = city_district(cx, cz);
            sx[d] += cx * CELL + CELL * 0.5f;
            sz[d] += cz * CELL + CELL * 0.5f;
            n[d]++;
        }
    for (int d = 0; d < D_COUNT; d++) {
        float x = n[d] ? sx[d] / n[d] : 0, z = n[d] ? sz[d] / n[d] : 0;
        if (d == D_CANAL) z += 260.0f;      // keep the long thin canal label off downtown
        s_lab[d][0] = WORLD_MAX - x;
        s_lab[d][1] = WORLD_MAX - z;
    }
    s_labInit = true;
}

// ------------------------------------------------------------------ view math
float mapview_level_mpp(const MapView* v, int level)
{
    float fit = maxf(WORLD_MAX * 1.08f / v->w, WORLD_MAX * 1.08f / v->h);
    float m = fit;
    for (int i = 0; i < clampi(level, 0, MV_LEVELS - 1); i++) m *= 0.6f;
    return m;
}

void mapview_setup(MapView* v, float x, float y, float w, float h)
{
    memset(v, 0, sizeof *v);
    v->x = x; v->y = y; v->w = w; v->h = h;
    v->level = 0;
    v->mpp = v->mppTarget = mapview_level_mpp(v, 0);
    v->cx = v->cy = WORLD_MAX * 0.5f;
}

void mapview_resize(MapView* v, float x, float y, float w, float h)
{
    v->x = x; v->y = y; v->w = w; v->h = h;
    v->mppTarget = mapview_level_mpp(v, v->level);
}

void mapview_set_level(MapView* v, int level)
{
    v->level = clampi(level, 0, MV_LEVELS - 1);
    v->mppTarget = mapview_level_mpp(v, v->level);
}

void mapview_zoom(MapView* v, int dir) { mapview_set_level(v, v->level + dir); }

void mapview_center(MapView* v, V3 w, bool instant)
{
    float mx = WORLD_MAX - w.x, my = WORLD_MAX - w.z;
    if (instant) { v->cx = mx; v->cy = my; v->vx = v->vy = 0; return; }
    // a short glide: with the update's friction (e^-5t) this velocity covers exactly the gap
    v->vx = (mx - v->cx) * 5.0f;
    v->vy = (my - v->cy) * 5.0f;
}

V3 mapview_to_world(const MapView* v, float sx, float sy)
{
    float mx = v->cx + (sx - (v->x + v->w * 0.5f)) * v->mpp;
    float my = v->cy + (sy - (v->y + v->h * 0.5f)) * v->mpp;
    return v3(WORLD_MAX - mx, 0, WORLD_MAX - my);
}

void mapview_to_screen(const MapView* v, V3 w, float* sx, float* sy)
{
    *sx = v->x + v->w * 0.5f + ((WORLD_MAX - w.x) - v->cx) / v->mpp;
    *sy = v->y + v->h * 0.5f + ((WORLD_MAX - w.z) - v->cy) / v->mpp;
}

static void bounds(const MapView* v, float* lox, float* hix, float* loy, float* hiy)
{
    float hw = v->w * 0.5f * v->mpp, hh = v->h * 0.5f * v->mpp;
    if (hw * 2 >= WORLD_MAX + MARGIN * 2) { *lox = *hix = WORLD_MAX * 0.5f; }
    else { *lox = hw - MARGIN; *hix = WORLD_MAX - hw + MARGIN; }
    if (hh * 2 >= WORLD_MAX + MARGIN * 2) { *loy = *hiy = WORLD_MAX * 0.5f; }
    else { *loy = hh - MARGIN; *hiy = WORLD_MAX - hh + MARGIN; }
}

void mapview_pan(MapView* v, float stickX, float stickY, float dt)
{
    float speed = 270.0f * v->mpp;   // screen px per second, in map meters
    float tx = stickX * speed, ty = -stickY * speed;
    if (fabsf(stickX) > 0.01f || fabsf(stickY) > 0.01f) {
        v->vx = lerpf(v->vx, tx, smooth_k(10.0f, dt));
        v->vy = lerpf(v->vy, ty, smooth_k(10.0f, dt));
    }
}

void mapview_drag(MapView* v, bool touching, bool touchDown, float tx, float ty, float dt)
{
    if (touchDown) {
        v->dragging = true;
        v->lastTx = tx; v->lastTy = ty;
        v->flingVx = v->flingVy = 0;
        v->vx = v->vy = 0;
        return;
    }
    if (!v->dragging) return;
    if (!touching) {
        // let go: keep the fling going
        v->dragging = false;
        v->vx = v->flingVx;
        v->vy = v->flingVy;
        return;
    }
    float dx = (tx - v->lastTx) * v->mpp, dy = (ty - v->lastTy) * v->mpp;
    v->lastTx = tx; v->lastTy = ty;
    float lox, hix, loy, hiy;
    bounds(v, &lox, &hix, &loy, &hiy);
    // rubber band: dragging past the edge only moves a third as far
    float nx = v->cx - dx, ny = v->cy - dy;
    v->cx = (nx < lox || nx > hix) ? v->cx - dx * 0.33f : nx;
    v->cy = (ny < loy || ny > hiy) ? v->cy - dy * 0.33f : ny;
    if (dt > 0.0001f) {
        v->flingVx = lerpf(v->flingVx, -dx / dt, 0.5f);
        v->flingVy = lerpf(v->flingVy, -dy / dt, 0.5f);
    }
}

void mapview_update(MapView* v, float dt)
{
    // zoom eases in log space, around the center (the cursor)
    float lm = logf(v->mpp), lt = logf(v->mppTarget);
    v->mpp = expf(lerpf(lm, lt, smooth_k(9.0f, dt)));
    if (fabsf(v->mpp - v->mppTarget) < v->mppTarget * 0.002f) v->mpp = v->mppTarget;
    if (!v->dragging) {
        v->cx += v->vx * dt;
        v->cy += v->vy * dt;
        float f = expf(-5.0f * dt);
        v->vx *= f;
        v->vy *= f;
        if (fabsf(v->vx) < 0.5f * v->mpp) v->vx = 0;
        if (fabsf(v->vy) < 0.5f * v->mpp) v->vy = 0;
        // springs back inside the island bounds
        float lox, hix, loy, hiy;
        bounds(v, &lox, &hix, &loy, &hiy);
        float k = smooth_k(12.0f, dt);
        if (v->cx < lox) { v->cx += (lox - v->cx) * k; if (v->vx < 0) v->vx = 0; }
        if (v->cx > hix) { v->cx += (hix - v->cx) * k; if (v->vx > 0) v->vx = 0; }
        if (v->cy < loy) { v->cy += (loy - v->cy) * k; if (v->vy < 0) v->vy = 0; }
        if (v->cy > hiy) { v->cy += (hiy - v->cy) * k; if (v->vy > 0) v->vy = 0; }
    }
}

// ------------------------------------------------------------------ icons
static bool minor_hidden(const MapView* v, const Place* p)
{
    return place_cat(p->cat)->minor && v->mpp > 3.6f;
}

int mapview_pick(const MapView* v, float sx, float sy, float radiusPx)
{
    int best = -1;
    float bd = radiusPx * radiusPx;
    for (int i = 0; i < places_count(); i++) {
        const Place* p = place_get(i);
        if (!place_visible(i) || minor_hidden(v, p)) continue;
        float x, y;
        mapview_to_screen(v, p->pos, &x, &y);
        float d2 = (x - sx) * (x - sx) + (y - sy) * (y - sy);
        if (d2 < bd) { bd = d2; best = i; }
    }
    return best;
}

static void poly(float cx, float cy, float r, int sides, float rot, u32 c)
{
    float px = cx + cosf(rot) * r, py = cy + sinf(rot) * r;
    for (int i = 1; i <= sides; i++) {
        float a = rot + TAU_F * i / sides;
        float nx = cx + cosf(a) * r, ny = cy + sinf(a) * r;
        ui_tri(cx, cy, px, py, nx, ny, c);
        px = nx; py = ny;
    }
}

static void shape(float x, float y, float r, int sh, u32 c)
{
    switch (sh) {
        case SH_SQUARE:   ui_rect(x - r * 0.85f, y - r * 0.85f, r * 1.7f, r * 1.7f, c); break;
        case SH_DIAMOND:  ui_tri(x, y - r * 1.15f, x - r * 1.15f, y, x + r * 1.15f, y, c);
                          ui_tri(x, y + r * 1.15f, x - r * 1.15f, y, x + r * 1.15f, y, c); break;
        case SH_TRIANGLE: ui_tri(x, y - r * 1.2f, x - r * 1.15f, y + r * 0.85f, x + r * 1.15f, y + r * 0.85f, c); break;
        case SH_STAR:     ui_star(x, y, r * 1.25f, c); break;
        case SH_HEX:      poly(x, y, r * 1.05f, 6, 0.0f, c); break;
        case SH_HOUSE:    ui_rect(x - r * 0.8f, y - r * 0.15f, r * 1.6f, r * 0.95f, c);
                          ui_tri(x, y - r * 1.1f, x - r * 1.05f, y - r * 0.1f, x + r * 1.05f, y - r * 0.1f, c); break;
        case SH_CROSS:    ui_rect(x - r * 0.38f, y - r, r * 0.76f, r * 2.0f, c);
                          ui_rect(x - r, y - r * 0.38f, r * 2.0f, r * 0.76f, c); break;
        case SH_SHIELD:   ui_rect(x - r * 0.85f, y - r * 0.9f, r * 1.7f, r * 0.9f, c);
                          ui_tri(x - r * 0.85f, y - 0.01f, x + r * 0.85f, y - 0.01f, x, y + r * 1.05f, c); break;
        case SH_FLAG:     ui_rect(x - r * 0.75f, y - r, r * 0.3f, r * 2.0f, c);
                          ui_tri(x - r * 0.45f, y - r, x - r * 0.45f, y + r * 0.1f, x + r * 1.0f, y - r * 0.45f, c); break;
        case SH_PIN:      ui_circle(x, y - r * 0.45f, r * 0.85f, c);
                          ui_tri(x - r * 0.72f, y - r * 0.1f, x + r * 0.72f, y - r * 0.1f, x, y + r * 1.15f, c); break;
        case SH_DOT:      ui_rect(x - r * 0.7f, y - r * 0.7f, r * 1.4f, r * 1.4f, c); break;
        default:          ui_circle(x, y, r, c); break;
    }
}

void mapview_icon(float x, float y, float r, int sh, u32 color, char glyph)
{
    shape(x + 0.8f, y + 1.0f, r + 1.6f, sh, UIC(0x000000, 110));   // soft drop shadow
    shape(x, y, r + 1.4f, sh, UIC(0x14182A, 255));                 // dark outline
    shape(x, y, r, sh, UIC(color, 255));
    if (glyph && r >= 5.2f) {
        int lum = (rgb_r(color) * 3 + rgb_g(color) * 6 + rgb_b(color)) / 10;
        char s[2] = { glyph, 0 };
        TextStyle st = text_style(FONT_SMALL, r * 1.55f, lum > 150 ? UIC(0x14182A, 255) : UIC(0xFFFFFF, 255));
        st.flags = TX_NOSCALE | TX_VCENTER;
        st.align = TA_CENTER;
        text_draw(x, y + (sh == SH_HOUSE ? r * 0.2f : 0.0f) + (sh == SH_PIN ? -r * 0.45f : 0.0f), &st, s);
    }
}

// ------------------------------------------------------------------ layers
static void tile_tint(C2D_ImageTint* t, bool night)
{
    if (text_mode() == TM_MULT) C2D_PlainImageTint(t, night ? UIC(0x9AA4CC, 255) : UIC(0xFFFFFF, 255), 0.0f);
    else C2D_PlainImageTint(t, night ? UIC(0x1C2A58, 255) : UIC(0xFFFFFF, 255), night ? 0.38f : 0.0f);
}

static void draw_level(const MapView* v, int level, const C2D_ImageTint* tint, bool onlyReady)
{
    int px = maptiles_px(level), dim = maptiles_dim(level);
    float tm = px * maptiles_mpp(level);
    float mx0 = v->cx - v->w * 0.5f * v->mpp, mx1 = v->cx + v->w * 0.5f * v->mpp;
    float my0 = v->cy - v->h * 0.5f * v->mpp, my1 = v->cy + v->h * 0.5f * v->mpp;
    int tx0 = clampi((int)floorf(mx0 / tm), 0, dim - 1), tx1 = clampi((int)floorf(mx1 / tm), 0, dim - 1);
    int ty0 = clampi((int)floorf(my0 / tm), 0, dim - 1), ty1 = clampi((int)floorf(my1 / tm), 0, dim - 1);
    Tex3DS_SubTexture sub = { (u16)px, (u16)px, 0.0f, 1.0f, 1.0f, 0.0f };
    float sc = maptiles_mpp(level) / v->mpp;
    for (int ty = ty0; ty <= ty1; ty++)
        for (int tx = tx0; tx <= tx1; tx++) {
            const C3D_Tex* t = maptiles_tile(level, tx, ty);
            if (!t) continue;
            float sx = v->x + v->w * 0.5f + (tx * tm - v->cx) / v->mpp;
            float sy = v->y + v->h * 0.5f + (ty * tm - v->cy) / v->mpp;
            C2D_Image img = { (C3D_Tex*)t, &sub };
            C2D_DrawImageAt(img, sx, sy, 0.5f, tint, sc, sc);
        }
    (void)onlyReady;
}

static void vrect(const MapView* v, float mx0, float my0, float mx1, float my1, u32 c)
{
    float sx0 = v->x + v->w * 0.5f + (mx0 - v->cx) / v->mpp, sx1 = v->x + v->w * 0.5f + (mx1 - v->cx) / v->mpp;
    float sy0 = v->y + v->h * 0.5f + (my0 - v->cy) / v->mpp, sy1 = v->y + v->h * 0.5f + (my1 - v->cy) / v->mpp;
    if (sx0 < v->x) sx0 = v->x;
    if (sy0 < v->y) sy0 = v->y;
    if (sx1 > v->x + v->w) sx1 = v->x + v->w;
    if (sy1 > v->y + v->h) sy1 = v->y + v->h;
    if (sx1 - sx0 < 0.6f || sy1 - sy0 < 0.6f) return;
    ui_rect(sx0, sy0, sx1 - sx0, sy1 - sy0, c);
}

static void wrect(const MapView* v, float x0, float z0, float x1, float z1, u32 c)
{
    vrect(v, WORLD_MAX - x1, WORLD_MAX - z1, WORLD_MAX - x0, WORLD_MAX - z0, c);
}

// no usable textures on this console: draw the city with rectangles instead
static void draw_vector(const MapView* v, bool night)
{
    u32 dim = night ? 0x9AA0C0 : 0xFFFFFF;
    for (int cz = LAND_Z0; cz < GRID; cz++) {
        int start = 0;
        for (int cx = 1; cx <= GRID; cx++) {
            if (cx < GRID && city_district(cx, cz) == city_district(start, cz)) continue;
            int d = city_district(start, cz);
            u32 c = d == D_CANAL ? 0x7DB8E0 : city_district_color(d);
            wrect(v, start * CELL, cz * CELL, cx * CELL, (cz + 1) * CELL, UIC(rgb_lerp(c, 0x000000, night ? 0.35f : 0.0f), 255));
            start = cx;
        }
    }
    float g = v->mpp > 4.0f ? v->mpp * 0.7f : 0.0f;
    u32 road = UIC(rgb_lerp(0xF4F2EC, 0x000000, night ? 0.3f : 0.0f), 255);
    for (int cx = 0; cx < GRID; cx++) wrect(v, cx * CELL - g, LAND_Z0 * CELL, cx * CELL + ROADW + g, WORLD_MAX, road);
    for (int cz = LAND_Z0; cz < GRID; cz++) wrect(v, 0, cz * CELL - g, WORLD_MAX, cz * CELL + ROADW + g, road);
    if (v->mpp <= 2.2f) {
        V3 a = mapview_to_world(v, v->x, v->y), b = mapview_to_world(v, v->x + v->w, v->y + v->h);
        int cx0 = clampi((int)floorf(b.x / CELL), 0, GRID - 1), cx1 = clampi((int)floorf(a.x / CELL), 0, GRID - 1);
        int cz0 = clampi((int)floorf(b.z / CELL), 0, GRID - 1), cz1 = clampi((int)floorf(a.z / CELL), 0, GRID - 1);
        MapRect fp[24];
        for (int cz = cz0; cz <= cz1; cz++)
            for (int cx = cx0; cx <= cx1; cx++) {
                int n = city_cell_footprints(cx, cz, fp, 24);
                for (int i = 0; i < n; i++)
                    wrect(v, fp[i].x0, fp[i].z0, fp[i].x1, fp[i].z1,
                          UIC(rgb_lerp(fp[i].kind == MAPK_POI ? fp[i].color : 0xB9B4AC, 0x000000, night ? 0.35f : 0.0f), 255));
            }
    }
    (void)dim;
}

static void draw_route(const MapView* v)
{
    V3 pts[96];
    int n = gps_points(pts, 96);
    if (n < 2) return;
    u32 col = gps_color();
    float px = 0, py = 0;
    for (int pass = 0; pass < 2; pass++) {
        float th = pass == 0 ? 6.0f : 3.4f;
        u32 c = pass == 0 ? UIC(0x14182A, 200) : UIC(col, 255);
        for (int i = 0; i < n; i++) {
            float x, y;
            mapview_to_screen(v, pts[i], &x, &y);
            if (i > 0) ui_line(px, py, x, y, th, c);
            ui_circle(x, y, th * 0.5f, c);       // round joints: corners stay smooth
            px = x; py = y;
        }
    }
    mapview_icon(px, py, 6.5f, SH_FLAG, col, 0);
}

static void draw_player(const MapView* v)
{
    float px, py;
    mapview_to_screen(v, g.pl.pos, &px, &py);
    float yaw = g.pl.state == PL_DRIVE && g.pl.veh >= 0 ? g.veh[g.pl.veh].yaw : g.pl.yaw;
    // map space flips both axes: forward (sin yaw, cos yaw) points (-sin, -cos) on screen
    float dx = -sinf(yaw), dy = -cosf(yaw), bx = -dy, by = dx;
    float pulse = 0.5f + 0.5f * sinf(ui_time() * 4.0f);
    ui_circle(px, py, 9.0f + 2.0f * pulse, UIC(0xFF4060, (u8)(50 + 40 * pulse)));
    ui_tri(px + dx * 9, py + dy * 9, px - dx * 5 + bx * 6.5f, py - dy * 5 + by * 6.5f, px - dx * 5 - bx * 6.5f, py - dy * 5 - by * 6.5f, UIC(0x14182A, 255));
    ui_tri(px + dx * 7, py + dy * 7, px - dx * 3.5f + bx * 4.8f, py - dy * 3.5f + by * 4.8f, px - dx * 3.5f - bx * 4.8f, py - dy * 3.5f - by * 4.8f, UIC(0xFF4060, 255));
}

static void draw_fog(const MapView* v)
{
    for (int cz = 0; cz < GRID; cz++) {
        int start = -1;
        for (int cx = 0; cx <= GRID; cx++) {
            bool hide = cx < GRID && city_district(cx, cz) != D_SEA && !places_cell_explored(cx, cz);
            if (hide && start < 0) start = cx;
            if (!hide && start >= 0) {
                wrect(v, start * CELL, cz * CELL, cx * CELL, (cz + 1) * CELL, UIC(0x1A1E2C, 215));
                start = -1;
            }
        }
    }
}

int mapview_draw(const MapView* v, int hover, int sel, bool cursor)
{
    if (!s_labInit) labels_init();
    bool night = sky_is_night();
    ui_rect(v->x, v->y, v->w, v->h, UIC(night ? 0x2C4664 : 0x6FA8D6, 255));
    if (maptiles_ok()) {
        C2D_ImageTint tint;
        tile_tint(&tint, night);
        draw_level(v, MT_L0, &tint, false);
        int best = MT_L0;
        for (int l = MT_L1; l < MT_LEVELS; l++) if (maptiles_mpp(l) <= v->mpp * 1.25f) { best = l; break; }
        if (best >= MT_L1) draw_level(v, MT_L1, &tint, false);
        if (best >= MT_L2) draw_level(v, best, &tint, true);
    } else {
        draw_vector(v, night);
    }
    if (cfg.fogOfWar) draw_fog(v);

    // district names: big when zoomed out, fading away as you zoom in
    float la = smooth_step(1.6f, 4.2f, v->mpp);
    if (la > 0.02f) {
        for (int d = 1; d < D_COUNT; d++) {
            float x = v->x + v->w * 0.5f + (s_lab[d][0] - v->cx) / v->mpp;
            float y = v->y + v->h * 0.5f + (s_lab[d][1] - v->cy) / v->mpp;
            if (x < v->x - 60 || x > v->x + v->w + 60 || y < v->y - 20 || y > v->y + v->h + 20) continue;
            TextStyle st = text_style(FONT_HUD, 15, UIC(night ? 0xE8ECFF : 0x2A2E40, 255));
            st.flags = TX_SHADOW | TX_VCENTER;
            st.shadow = night ? UIC(0x000000, 200) : UIC(0xFFFFFF, 190);
            st.align = TA_CENTER;
            st.alpha = la;
            st.spacing = 1.0f;
            text_draw(x, y, &st, city_district_name(d));
        }
    }

    draw_route(v);

    // places: icons with shapes and letters; names up close
    int drawn = 0;
    float base = clampf(8.4f - v->mpp * 0.45f, 4.3f, 7.6f);
    bool names = v->mpp <= 1.25f;
    for (int pass = 0; pass < 2; pass++) {          // selected / hovered last, on top
        for (int i = 0; i < places_count(); i++) {
            bool top = i == sel || i == hover;
            if (top != (pass == 1)) continue;
            const Place* p = place_get(i);
            if (!place_visible(i) || (minor_hidden(v, p) && !top)) continue;
            float x, y;
            mapview_to_screen(v, p->pos, &x, &y);
            if (x < v->x - 12 || x > v->x + v->w + 12 || y < v->y - 12 || y > v->y + v->h + 12) continue;
            const CategoryDef* c = place_cat(p->cat);
            float r = base * (c->minor ? 0.72f : 1.0f);
            if (top) {
                float pulse = 0.5f + 0.5f * sinf(ui_time() * 6.0f);
                r *= 1.3f;
                ui_circle(x, y, r + 4.0f + pulse * 2.0f, UIC(0xFFFFFF, (u8)(70 + 60 * pulse)));
            }
            mapview_icon(x, y, r, c->shape, place_color(i), place_glyph(i));
            if (place_mission_flag(i)) { ui_circle(x + r, y - r, 3.6f, UIC(0x14182A, 255)); ui_circle(x + r, y - r, 2.6f, UIC(0xFFD040, 255)); }
            else if (place_owned(i)) { ui_circle(x + r, y - r, 3.2f, UIC(0x14182A, 255)); ui_circle(x + r, y - r, 2.2f, UIC(0x60FF90, 255)); }
            drawn++;
            if (names || top) {
                TextStyle st = text_style(FONT_SMALL, 12, UIC(0xFFFFFF, 255));
                st.flags = TX_VCENTER;
                float tw, th;
                text_measure(&st, p->name, &tw, &th);
                float lx = x + r + 4;
                if (lx + tw > v->x + v->w - 2) lx = x - r - 4 - tw;
                ui_rect(lx - 2, y - th * 0.5f - 1, tw + 4, th + 2, UIC(0x14182A, 190));
                text_draw(lx, y, &st, p->name);
            }
        }
    }

    draw_player(v);

    if (cursor) {
        float cx = v->x + v->w * 0.5f, cy = v->y + v->h * 0.5f;
        u32 c = UIC(night ? 0xFFFFFF : 0x14182A, 210);
        ui_rect(cx - 10, cy - 0.75f, 6, 1.5f, c);
        ui_rect(cx + 4, cy - 0.75f, 6, 1.5f, c);
        ui_rect(cx - 0.75f, cy - 10, 1.5f, 6, c);
        ui_rect(cx - 0.75f, cy + 4, 1.5f, 6, c);
    }
    return drawn;
}
