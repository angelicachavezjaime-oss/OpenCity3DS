// mapscreen.c - see mapscreen.h
#include "ui/mapscreen.h"
#include "ui/mapview.h"
#include "ui/maptiles.h"
#include "ui/ui2d.h"
#include "ui/text.h"
#include "ui/ease.h"
#include "world/places.h"
#include "world/city.h"
#include "gameplay/gps.h"
#include "gameplay/mission.h"
#include "gameplay/side.h"
#include "gameplay/wanted.h"
#include "engine/input.h"
#include "engine/config.h"
#include "audio/audio.h"
#include "game.h"
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define C_BG    UIC(0x141830, 255)
#define C_PANEL UIC(0x1E2444, 255)
#define C_TEXT  UIC(0xF0F0FF, 255)
#define C_DIM   UIC(0x9AA0C8, 255)
#define C_GOLD  UIC(0xFFD040, 255)
#define C_GOOD  UIC(0x70FF90, 255)
#define C_BAD   UIC(0xFF7070, 255)
#define MAX_ORDER 200

static const char* const kTabNames[MS_TABS] = { "INFO", "PLACES", "FILTER", "LEGEND", "PINS" };
static const char* const kSortNames[3] = { "Nearest", "A-Z", "Type" };

static MapView s_mv, s_phone;
static bool  s_inited, s_phoneInit, s_swapped;
static int   s_tab, s_sel = -1, s_hover = -1;
static bool  s_detail, s_travel, s_dirty;
static UiList s_list;
static int   s_order[MAX_ORDER], s_orderN, s_sort;
static char  s_search[24];
static char  s_msg[110];
static float s_msgT;
static int   s_routeFor = -2;
static float s_routeLen;
static float s_drawMs;
static int   s_icons;
static bool  s_padDrag;
static float s_padX0, s_padY0, s_padT;

// ------------------------------------------------------------------ helpers
static void say(const char* fmt, ...) __attribute__((format(printf, 1, 2)));
static void say(const char* fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(s_msg, sizeof s_msg, fmt, ap);
    va_end(ap);
    s_msgT = 3.0f;
}

static int shown(void) { return s_sel >= 0 ? s_sel : s_hover; }
static float pdist(int i) { const Place* p = place_get(i); return p ? dist2d(g.pl.pos, p->pos) : 0; }

static int fare_for(int i)
{
    if (place_owned(i)) return 0;
    return 10 + (int)(pdist(i) / 100.0f) * 2;
}

// why fast travel is unavailable right now (NULL = good to go)
static const char* travel_block(int i)
{
    const Place* p = place_get(i);
    if (!p || !p->active) return "Pick a place first.";
    if (p->cat == PC_MARKER || p->cat == PC_MISSION || p->cat == PC_TAPE || p->cat == PC_JUMP)
        return "Fast travel goes to shops and places you've visited.";
    if (!place_discovered(i)) return "Visit it once to unlock fast travel.";
    if (g.pl.state != PL_FOOT) return "Step out of the vehicle first.";
    if (mission_active()) return "Not during a mission.";
    if (side_active()) return "Finish your side job first.";
    if (wanted_stars() > 0) return "Lose the cops first.";
    if (pdist(i) < 60.0f) return "You're already here.";
    if (g.pl.cash < fare_for(i)) return "Not enough cash for the fare.";
    return NULL;
}

static bool ci_contains(const char* hay, const char* needle)
{
    if (!needle[0]) return true;
    for (const char* h = hay; *h; h++) {
        const char* a = h;
        const char* b = needle;
        while (*a && *b) {
            char ca = (*a >= 'A' && *a <= 'Z') ? (char)(*a + 32) : *a;
            char cb = (*b >= 'A' && *b <= 'Z') ? (char)(*b + 32) : *b;
            if (ca != cb) break;
            a++; b++;
        }
        if (!*b) return true;
    }
    return false;
}

static int ci_cmp(const char* a, const char* b)
{
    for (;; a++, b++) {
        char ca = (*a >= 'A' && *a <= 'Z') ? (char)(*a + 32) : *a;
        char cb = (*b >= 'A' && *b <= 'Z') ? (char)(*b + 32) : *b;
        if (ca != cb || !ca) return (int)(u8)ca - (int)(u8)cb;
    }
}

static int cmp_place(const void* pa, const void* pb)
{
    int a = *(const int*)pa, b = *(const int*)pb;
    if (s_sort == 1) { int c = ci_cmp(place_get(a)->name, place_get(b)->name); if (c) return c; }
    if (s_sort == 2) {
        int c = ci_cmp(place_cat(place_get(a)->cat)->name, place_cat(place_get(b)->cat)->name);
        if (c) return c;
    }
    float da = pdist(a), db = pdist(b);
    return da < db ? -1 : (da > db ? 1 : 0);
}

static void build_order(void)
{
    s_orderN = 0;
    for (int i = 0; i < places_count() && s_orderN < MAX_ORDER; i++) {
        const Place* p = place_get(i);
        if (!place_visible(i)) continue;
        if (!ci_contains(p->name, s_search) && !ci_contains(place_cat(p->cat)->name, s_search)) continue;
        s_order[s_orderN++] = i;
    }
    qsort(s_order, (size_t)s_orderN, sizeof(int), cmp_place);
}

static void set_tab(int t)
{
    if (t == s_tab) return;
    s_tab = (t + MS_TABS) % MS_TABS;
    s_detail = false;
    memset(&s_list, 0, sizeof s_list);
    if (s_tab == MS_PLACES) build_order();
    audio_sfx(SFX_SELECT, 0.5f, 0);
    ui_fade_kick(s_swapped ? 1 : 2, 0.12f);
}

static void layout_views(void)
{
    if (s_swapped) mapview_resize(&s_mv, 0, 0, 320, 240);
    else mapview_resize(&s_mv, 0, 0, 400, 240);
}

static bool keyboard(const char* hint, const char* initial, char* out, int outLen)
{
    SwkbdState kb;
    char buf[32];
    swkbdInit(&kb, SWKBD_TYPE_WESTERN, 2, outLen - 1 < 20 ? outLen - 1 : 20);
    swkbdSetHintText(&kb, hint);
    swkbdSetInitialText(&kb, initial);
    SwkbdButton b = swkbdInputText(&kb, buf, sizeof buf);
    if (b != SWKBD_BUTTON_CONFIRM) return false;
    snprintf(out, outLen, "%s", buf);
    return true;
}

static void toggle_waypoint(void)
{
    int i = shown();
    if (i >= 0) {
        const Place* p = place_get(i);
        if (gps_active() && dist2d(gps_dest(), p->pos) < 3.0f) { gps_clear(); say("Waypoint cleared."); return; }
        gps_set(p->pos, p->name, place_color(i));
        say("Route set to %s.", p->name);
    } else {
        V3 w = mapview_to_world(&s_mv, s_mv.x + s_mv.w * 0.5f, s_mv.y + s_mv.h * 0.5f);
        if (gps_active() && dist2d(gps_dest(), w) < 20.0f) { gps_clear(); say("Waypoint cleared."); return; }
        if (!city_cell_land((int)floorf(w.x / CELL), (int)floorf(w.z / CELL))) { say("Pick a spot on land."); return; }
        gps_set(w, "Waypoint", 0xFF50C0);
        say("Route set to the cursor.");
    }
    audio_sfx(SFX_CHECK, 0.6f, 0);
}

static bool try_travel(int i)
{
    const char* why = travel_block(i);
    if (why) { say("%s", why); audio_sfx(SFX_FAIL, 0.5f, 0); return false; }
    const Place* p = place_get(i);
    gps_travel(p->pos, fare_for(i), p->name);
    return true;
}

static void pin_here(void)
{
    V3 w = mapview_to_world(&s_mv, s_mv.x + s_mv.w * 0.5f, s_mv.y + s_mv.h * 0.5f);
    int m = marker_add(w.x, w.z);
    if (m < 0) { say("All 10 pins are used. Delete one in PINS."); return; }
    s_dirty = true;
    s_sel = place_marker_index(m);
    say("Pinned %s.", marker_name(m));
    audio_sfx(SFX_PICKUP, 0.6f, 0);
}

static bool close_map(void)
{
    if (s_dirty) { places_write(); config_save(); s_dirty = false; }
    s_detail = false;
    s_padDrag = false;
    return false;
}

// ------------------------------------------------------------------ open
void mapscreen_open(int tab, bool travelMode)
{
    if (!s_inited) {
        mapview_setup(&s_mv, 0, 0, 400, 240);
        s_inited = true;
    }
    s_swapped = cfg.mapOnBottom != 0;
    layout_views();
    places_refresh();
    s_travel = travelMode;
    s_tab = -1;
    set_tab(tab);
    s_sel = -1;
    s_hover = -1;
    s_routeFor = -2;
    s_msgT = 0;
    if (travelMode) { mapview_set_level(&s_mv, 0); say("Pick a place you've been to, then Fast travel."); }
}

bool mapscreen_covers_top(void) { return true; }

// ------------------------------------------------------------------ per-tab input
static void info_input(void)
{
    int i = shown();
    if (s_detail) {
        s_list.count = i >= 0 ? place_service_count(i) : 0;
        ui_list_input(&s_list);
        return;
    }
    if (s_swapped) return;
    if (touch_hit(4, 178, 100, 28)) toggle_waypoint();
    if (touch_hit(110, 178, 100, 28) && i >= 0 && try_travel(i)) { s_msgT = 0; }
    if (touch_hit(216, 178, 100, 28) && i >= 0) { s_detail = true; memset(&s_list, 0, sizeof s_list); }
    if (touch_hit(4, 210, 58, 26)) mapview_zoom(&s_mv, -1);
    if (touch_hit(66, 210, 58, 26)) mapview_zoom(&s_mv, 1);
    if (touch_hit(128, 210, 58, 26)) mapview_center(&s_mv, g.pl.pos, false);
    if (touch_hit(190, 210, 60, 26)) { s_swapped = true; cfg.mapOnBottom = 1; s_dirty = true; layout_views(); ui_fade_kick(3, 0.2f); }
    if (touch_hit(254, 210, 62, 26)) pin_here();
    // the panel doubles as a trackpad for the map on the top screen
    bool inPad = in.ty >= 26 && in.ty < 174;
    if (in.touchDown && inPad) { s_padDrag = true; s_padX0 = (float)in.tx; s_padY0 = (float)in.ty; s_padT = 0; }
    if (s_padDrag) {
        s_padT += ui_dt();
        mapview_drag(&s_mv, in.touching, in.touchDown, (float)in.tx, (float)in.ty, ui_dt());
        if (!in.touching) {
            s_padDrag = false;
            float moved = len2d((float)in.tx - s_padX0, (float)in.ty - s_padY0);
            if (moved < 6.0f && s_padT < 0.35f && s_hover >= 0) { s_sel = s_hover; s_mv.vx = s_mv.vy = 0; audio_sfx(SFX_BLIP, 0.5f, 0); }
        }
    }
    if (in.down & KEY_A) {
        if (s_hover >= 0) { s_sel = s_hover; audio_sfx(SFX_BLIP, 0.6f, 0); }
        else if (s_sel >= 0) s_detail = true;
    }
}

static void places_input(void)
{
    if (touch_hit(4, 26, 228, 22)) {
        if (keyboard("Search places", s_search, s_search, sizeof s_search)) { build_order(); memset(&s_list, 0, sizeof s_list); }
    }
    if (touch_hit(236, 26, 80, 22) || (in.down & KEY_Y)) {
        s_sort = (s_sort + 1) % 3;
        build_order();
        audio_sfx(SFX_SELECT, 0.5f, 0);
    }
    if ((in.down & KEY_X) && s_search[0]) { s_search[0] = 0; build_order(); }
    s_list.count = s_orderN;
    int a = ui_list_input(&s_list);
    if (s_orderN > 0) {
        // follow the highlighted row on the map as you scroll
        int i = s_order[clampi(s_list.sel, 0, s_orderN - 1)];
        static int last = -1;
        if (i != last) { mapview_center(&s_mv, place_get(i)->pos, false); if (s_mv.level < 3) mapview_set_level(&s_mv, 3); last = i; }
        s_hover = i;
    }
    if (a >= 0 && a < s_orderN) {
        s_sel = s_order[a];
        if (s_travel) { if (try_travel(s_sel)) return; }
        set_tab(MS_INFO);
    }
}

static void filters_input(void)
{
    s_list.count = PC_COUNT + 3;
    int a = ui_list_input(&s_list);
    if (a >= 0) {
        if (a < PC_COUNT) places_cat_set(a, !places_cat_shown(a));
        else if (a == PC_COUNT) { bool any = false; for (int c = 0; c < PC_COUNT; c++) any |= !places_cat_shown(c); places_cat_all(any); }
        else if (a == PC_COUNT + 1) cfg.fogOfWar ^= 1;
        else cfg.showCollectibles ^= 1;
        s_dirty = true;
        if (s_sel >= 0 && !place_visible(s_sel)) s_sel = -1;
    }
}

static void pins_input(void)
{
    s_list.count = MAX_MARKERS;
    int a = ui_list_input(&s_list);
    int m = clampi(s_list.sel, 0, MAX_MARKERS - 1);
    if (marker_used(m)) {
        static int last = -1;
        if (m != last) { mapview_center(&s_mv, marker_pos(m), false); last = m; }
        s_hover = place_marker_index(m);
    }
    if (a >= 0 && marker_used(a)) { s_sel = place_marker_index(a); set_tab(MS_INFO); return; }
    if (touch_hit(4, 196, 60, 26) || (a >= 0 && !marker_used(a))) pin_here();
    if (touch_hit(68, 196, 60, 26) && marker_used(m)) {
        char nm[16];
        if (keyboard("Pin name", marker_name(m), nm, sizeof nm)) { marker_rename(m, nm); s_dirty = true; }
    }
    if (touch_hit(132, 196, 60, 26) && marker_used(m)) { marker_cycle_color(m); s_dirty = true; }
    if (touch_hit(196, 196, 60, 26) && marker_used(m)) { gps_set(marker_pos(m), marker_name(m), marker_color(m)); say("Route set to %s.", marker_name(m)); }
    if (touch_hit(260, 196, 56, 26) && marker_used(m)) {
        marker_remove(m);
        s_dirty = true;
        if (s_sel == place_marker_index(m)) s_sel = -1;
        say("Pin deleted.");
    }
}

// ------------------------------------------------------------------ update
bool mapscreen_update(float dt)
{
    if (!s_inited) mapscreen_open(MS_INFO, false);
    if (s_msgT > 0) s_msgT -= dt;
    maptiles_pump(4.0f);

    if (in.down & (KEY_START | KEY_SELECT)) return close_map();
    if (in.down & KEY_B) {
        if (s_detail) { s_detail = false; return true; }
        if (s_tab != MS_INFO) { set_tab(MS_INFO); return true; }
        if (s_sel >= 0) { s_sel = -1; return true; }
        return close_map();
    }
    if (in.down & (KEY_L | KEY_ZL)) { mapview_zoom(&s_mv, -1); audio_sfx(SFX_SELECT, 0.35f, 0); }
    if (in.down & (KEY_R | KEY_ZR)) { mapview_zoom(&s_mv, 1); audio_sfx(SFX_SELECT, 0.35f, 0); }
    if (s_tab == MS_INFO && (in.down & KEY_X)) mapview_center(&s_mv, g.pl.pos, false);
    if (s_tab == MS_INFO && !s_detail && (in.down & KEY_Y)) toggle_waypoint();

    // panning: circle pad always, d-pad on the map tab (the lists use it to move)
    float px = in.sx, py = in.sy;
    if (s_tab == MS_INFO && !s_detail) {
        if (in.held & KEY_DLEFT) px -= 1.0f;
        if (in.held & KEY_DRIGHT) px += 1.0f;
        if (in.held & KEY_DUP) py += 1.0f;
        if (in.held & KEY_DDOWN) py -= 1.0f;
    } else if (!s_swapped) {
        if (in.down & KEY_DLEFT) set_tab(s_tab - 1);
        if (in.down & KEY_DRIGHT) set_tab(s_tab + 1);
    }
    mapview_pan(&s_mv, clampf(px, -1, 1), clampf(py, -1, 1), dt);

    if (s_swapped) {
        // the map is on the touch screen: small overlay buttons, then drag / tap
        if (touch_hit(272, 4, 44, 24)) { s_swapped = false; cfg.mapOnBottom = 0; s_dirty = true; layout_views(); ui_fade_kick(3, 0.2f); }
        else if (touch_hit(272, 32, 44, 24)) mapview_zoom(&s_mv, 1);
        else if (touch_hit(272, 60, 44, 24)) mapview_zoom(&s_mv, -1);
        else if (touch_hit(272, 88, 44, 24)) mapview_center(&s_mv, g.pl.pos, false);
        else {
            if (in.touchDown) { s_padDrag = true; s_padX0 = (float)in.tx; s_padY0 = (float)in.ty; s_padT = 0; }
            if (s_padDrag) {
                s_padT += dt;
                mapview_drag(&s_mv, in.touching, in.touchDown, (float)in.tx, (float)in.ty, dt);
                if (!in.touching) {
                    s_padDrag = false;
                    if (len2d((float)in.tx - s_padX0, (float)in.ty - s_padY0) < 6.0f && s_padT < 0.35f) {
                        int hit = mapview_pick(&s_mv, (float)in.tx, (float)in.ty, 16.0f);
                        s_sel = hit;
                        s_mv.vx = s_mv.vy = 0;
                        if (hit >= 0) audio_sfx(SFX_BLIP, 0.6f, 0);
                    }
                }
            }
        }
        if (in.down & KEY_A) {
            int i = shown();
            if (s_hover >= 0) s_sel = s_hover;
            else if (i >= 0) toggle_waypoint();
        }
        if (in.down & KEY_X) mapview_center(&s_mv, g.pl.pos, false);
        if (in.down & KEY_Y) toggle_waypoint();
    } else {
        for (int t = 0; t < MS_TABS; t++) if (touch_hit(2 + t * 64, 1, 60, 22)) set_tab(t);
        switch (s_tab) {
            case MS_INFO:    info_input(); break;
            case MS_PLACES:  places_input(); break;
            case MS_FILTERS: filters_input(); break;
            case MS_LEGEND:  s_list.count = PC_COUNT; ui_list_input(&s_list); break;
            case MS_PINS:    pins_input(); break;
        }
    }
    mapview_update(&s_mv, dt);
    // hover: whatever icon sits under the map's cursor (lists set it while browsing)
    if (s_tab == MS_INFO || s_swapped) s_hover = mapview_pick(&s_mv, s_mv.x + s_mv.w * 0.5f, s_mv.y + s_mv.h * 0.5f, 13.0f);
    if (gps_traveling()) return close_map();
    return true;
}

// ------------------------------------------------------------------ drawing: details
static void status_line(int i, char* out, int n, u32* col)
{
    const Place* p = place_get(i);
    char h[24];
    place_hours_text(p, h, sizeof h);
    bool open = place_open_now(p);
    *col = open ? C_GOOD : C_BAD;
    const char* flag = "";
    if (place_mission_flag(i)) flag = "  - next mission here";
    else if (place_owned(i)) flag = "  - yours";
    else if (place_locked(i)) flag = "  - locked";
    else if (place_done(i)) flag = "  - done";
    else if (!place_discovered(i) && place_has_menu(i)) flag = "  - not visited yet";
    if (p->cat == PC_TAPE || p->cat == PC_JUMP || p->cat == PC_MARKER || p->cat == PC_MISSION) { *col = C_DIM; snprintf(out, n, "%s%s", place_cat(p->cat)->name, flag); return; }
    snprintf(out, n, "%s  %s%s", open ? "Open now" : "Closed", h, flag);
}

static void travel_text(int i, char* out, int n)
{
    if (s_routeFor != i) { s_routeFor = i; s_routeLen = gps_route_length(g.pl.pos, place_get(i)->pos); }
    float d = s_routeLen;
    int walk = (int)(d / 4.5f / 60.0f + 0.5f), drive = (int)(d / 11.0f / 60.0f + 0.5f);
    if (d < 1000.0f) snprintf(out, n, "%.0f m away  -  %d min walk, %d min drive", d, walk < 1 ? 1 : walk, drive < 1 ? 1 : drive);
    else snprintf(out, n, "%.1f km away  -  %d min walk, %d min drive", d / 1000.0f, walk, drive < 1 ? 1 : drive);
}

static float draw_place_header(int i, float x, float y, float w)
{
    const Place* p = place_get(i);
    const CategoryDef* c = place_cat(p->cat);
    mapview_icon(x + 10, y + 10, 8.0f, c->shape, place_color(i), place_glyph(i));
    TextStyle t = text_style(FONT_UI, 17, C_TEXT);
    t.flags = TX_ELLIPSIS | TX_SHADOW;
    t.maxW = w - 30;
    text_draw(x + 24, y - 1, &t, p->name);
    TextStyle cs = text_style(FONT_SMALL, 12, UIC(c->color, 255));
    text_draw(x + 24, y + 16, &cs, c->name);
    char st[80];
    u32 col;
    status_line(i, st, sizeof st, &col);
    TextStyle ss = text_style(FONT_SMALL, 12, col);
    ss.flags = TX_ELLIPSIS;
    ss.maxW = w - 4;
    text_draw(x + 2, y + 31, &ss, st);
    return y + 46;
}

static void draw_info(float x, float y, float w, float h)
{
    int i = shown();
    if (i < 0) {
        V3 c = mapview_to_world(&s_mv, s_mv.x + s_mv.w * 0.5f, s_mv.y + s_mv.h * 0.5f);
        int d = city_district_at(c.x, c.z);
        TextStyle t = text_style(FONT_DISPLAY, 26, C_GOLD);
        t.flags = TX_NOSCALE | TX_SHADOW;
        text_draw(x + 4, y + 2, &t, city_district_name(d));
        TextStyle b = text_style(FONT_UI, 14, C_DIM);
        b.flags = TX_WRAP;
        b.maxW = w - 8;
        text_draw(x + 4, y + 34, &b, "Move the cursor onto an icon (Circle Pad, D-pad or drag here), "
                                     "or browse PLACES. Y sets a waypoint, L/R zoom, X centers on you.");
        if (gps_active()) {
            TextStyle r = text_style(FONT_UI, 14, UIC(gps_color(), 255));
            int eta = (int)gps_eta();
            char buf[80];
            snprintf(buf, sizeof buf, "Route: %s, %.1f km, ETA %d:%02d", gps_dest_name(), gps_remaining() / 1000.0f, eta / 60, eta % 60);
            text_draw(x + 4, y + h - 20, &r, buf);
        }
        return;
    }
    const Place* p = place_get(i);
    float yy = draw_place_header(i, x, y, w);
    TextStyle ds = text_style(FONT_SMALL, 12, C_TEXT);
    ds.flags = TX_WRAP;
    ds.maxW = w - 8;
    ds.lineGap = -1;
    float tw, th;
    text_measure(&ds, p->desc, &tw, &th);
    text_draw(x + 2, yy, &ds, p->desc);
    yy += minf(th, 30.0f) + 3;
    int n = place_service_count(i);
    int rows = (int)((y + h - 16 - yy) / 13.0f);
    for (int k = 0; k < n && k < rows; k++) {
        Service s;
        char nb[48];
        place_service_get(i, k, &s, nb, sizeof nb);
        bool last = k == rows - 1 && n > rows;
        TextStyle ls = text_style(FONT_SMALL, 12, last ? C_DIM : UIC(0xD8DCF4, 255));
        ls.flags = TX_ELLIPSIS;
        ls.maxW = w - 60;
        if (last) { char more[32]; snprintf(more, sizeof more, "+%d more: Details", n - k); text_draw(x + 8, yy, &ls, more); break; }
        text_draw(x + 8, yy, &ls, nb);
        if (s.price > 0) {
            TextStyle pr = text_style(FONT_SMALL, 12, C_GOLD);
            pr.align = TA_RIGHT;
            text_drawf(x + w - 6, yy, &pr, s.fx == FX_CLEARHEAT ? "$%d/star" : "$%d", s.price);
        }
        yy += 13;
    }
    char tt[80];
    travel_text(i, tt, sizeof tt);
    TextStyle ts = text_style(FONT_SMALL, 12, UIC(0x90D8FF, 255));
    ts.flags = TX_ELLIPSIS;
    ts.maxW = w - 4;
    text_draw(x + 2, y + h - 14, &ts, tt);
}

static void draw_detail_list(float x, float y, float w)
{
    int i = shown();
    if (i < 0) { s_detail = false; return; }
    float yy = draw_place_header(i, x, y, w);
    int n = place_service_count(i);
    ui_list_setup(&s_list, n, x, yy, w, 18, 5);
    for (int k = s_list.top; k < s_list.top + 5 && k < n; k++) {
        Service s;
        char nb[48], pv[16];
        place_service_get(i, k, &s, nb, sizeof nb);
        if (s.fx == FX_CLEARHEAT) snprintf(pv, sizeof pv, "$%d/star", s.price);
        else if (s.price > 0) snprintf(pv, sizeof pv, "$%d", s.price);
        else snprintf(pv, sizeof pv, "-");
        ui_list_row(&s_list, k, nb, pv);
    }
    if (n > 0) {
        TextStyle hs = text_style(FONT_SMALL, 12, C_DIM);
        hs.flags = TX_WRAP;
        hs.maxW = w - 8;
        text_draw(x + 4, yy + 5 * 18 + 2, &hs, place_service_hint(i, clampi(s_list.sel, 0, n - 1)));
    }
}

static void button(float x, float y, float w, float h, const char* label, bool enabled)
{
    ui_button(x, y, w, h, label, false);
    if (!enabled) ui_rect(x, y, w, h, UIC(0x141830, 140));
}

// ------------------------------------------------------------------ drawing: tabs
static void draw_places_tab(void)
{
    ui_panel(4, 26, 228, 22, UIC(0x0E1226, 255), UIC(0x404A78, 255));
    TextStyle s = text_style(FONT_SMALL, 13, s_search[0] ? C_TEXT : C_DIM);
    s.flags = TX_ELLIPSIS;
    s.maxW = 216;
    text_draw(10, 30, &s, s_search[0] ? s_search : "Tap to search...");
    ui_button(236, 26, 80, 22, kSortNames[s_sort], false);
    ui_list_setup(&s_list, s_orderN, 4, 50, 312, 21, 8);
    for (int r = 0; r < 8 && s_list.top + r < s_orderN; r++) {
        int k = s_list.top + r, i = s_order[k];
        const Place* p = place_get(i);
        float y = 50 + r * 21;
        float near = 1.0f - fminf(fabsf(s_list.anim - (float)k), 1.0f);
        mapview_icon(16, y + 10.5f, 6.0f, place_cat(p->cat)->shape, place_color(i), place_glyph(i));
        TextStyle ns = text_style(FONT_UI, 14, k == s_list.sel ? UIC(0xFFFFFF, 255) : UIC(0xC8CCE8, 255));
        ns.flags = TX_ELLIPSIS;
        ns.maxW = 200;
        text_draw(28 + 3 * near, y + 2, &ns, p->name);
        TextStyle vs = text_style(FONT_SMALL, 12, k == s_list.sel ? C_GOLD : C_DIM);
        vs.align = TA_RIGHT;
        float d = pdist(i);
        if (s_sort == 2) text_draw(310, y + 4, &vs, place_cat(p->cat)->name);
        else if (d < 1000.0f) text_drawf(310, y + 4, &vs, "%.0f m", d);
        else text_drawf(310, y + 4, &vs, "%.1f km", d / 1000.0f);
    }
    if (s_orderN == 0) ui_text(160, 110, 0.45f, C_DIM, AL_CENTER, "Nothing matches. X clears the search.");
    ui_text(160, 222, 0.36f, C_DIM, AL_CENTER, "%d places  -  A select  Y sort  X clear  %s", s_orderN, s_travel ? "(taxi: pick to ride)" : "");
}

static void draw_filters_tab(void)
{
    ui_list_setup(&s_list, PC_COUNT + 3, 4, 26, 312, 21, 9);
    for (int r = 0; r < 9 && s_list.top + r < PC_COUNT + 3; r++) {
        int k = s_list.top + r;
        float y = 26 + r * 21;
        bool on;
        const char* label;
        char buf[48];
        if (k < PC_COUNT) {
            const CategoryDef* c = place_cat(k);
            on = places_cat_shown(k);
            mapview_icon(36, y + 10.5f, 6.0f, c->shape, c->color, c->glyph);
            label = c->name;
        } else if (k == PC_COUNT) {
            bool any = false;
            for (int c = 0; c < PC_COUNT; c++) any |= !places_cat_shown(c);
            on = !any;
            label = any ? "Show every category" : "Hide every category";
        } else if (k == PC_COUNT + 1) { on = cfg.fogOfWar; snprintf(buf, sizeof buf, "Fog of war (unvisited areas dark)"); label = buf; }
        else { on = cfg.showCollectibles; snprintf(buf, sizeof buf, "Show hidden tapes before finding them"); label = buf; }
        ui_rect(10, y + 5, 12, 12, UIC(0x0E1226, 255));
        ui_rect(11, y + 6, 10, 10, on ? UIC(0x60E080, 255) : UIC(0x2A3050, 255));
        TextStyle ls = text_style(FONT_UI, 14, k == s_list.sel ? UIC(0xFFFFFF, 255) : UIC(0xC8CCE8, 255));
        ls.flags = TX_ELLIPSIS;
        ls.maxW = 260;
        text_draw(k < PC_COUNT ? 48 : 30, y + 2, &ls, label);
    }
    ui_text(160, 222, 0.36f, C_DIM, AL_CENTER, "A toggles. Filters apply to the map, radar and PLACES.");
}

static void draw_legend_tab(void)
{
    ui_list_setup(&s_list, PC_COUNT, 4, 26, 312, 24, 8);
    for (int r = 0; r < 8 && s_list.top + r < PC_COUNT; r++) {
        int k = s_list.top + r;
        const CategoryDef* c = place_cat(k);
        float y = 26 + r * 24;
        mapview_icon(18, y + 12, 7.0f, c->shape, c->color, c->glyph);
        TextStyle ns = text_style(FONT_UI, 14, UIC(c->color, 255));
        text_draw(34, y, &ns, c->name);
        TextStyle bs = text_style(FONT_SMALL, 11, C_DIM);
        bs.flags = TX_ELLIPSIS;
        bs.maxW = 274;
        text_draw(34, y + 13, &bs, c->blurb);
    }
    ui_text(160, 222, 0.36f, C_DIM, AL_CENTER, "Gold dot: next mission  -  Green dot: yours  -  Gray: locked/done");
}

static void draw_pins_tab(void)
{
    ui_list_setup(&s_list, MAX_MARKERS, 4, 26, 312, 17, 10);
    for (int r = 0; r < 10 && s_list.top + r < MAX_MARKERS; r++) {
        int m = s_list.top + r;
        float y = 26 + r * 17;
        bool used = marker_used(m);
        if (used) mapview_icon(16, y + 9, 5.0f, SH_PIN, marker_color(m), (char)(m < 9 ? '1' + m : '0'));
        TextStyle ns = text_style(FONT_SMALL, 13, used ? (m == s_list.sel ? UIC(0xFFFFFF, 255) : UIC(0xC8CCE8, 255)) : C_DIM);
        char buf[40];
        if (used) snprintf(buf, sizeof buf, "%s", marker_name(m)); else snprintf(buf, sizeof buf, "%d. (empty: A pins the cursor)", m + 1);
        text_draw(28, y + 2, &ns, buf);
        if (used) {
            TextStyle vs = text_style(FONT_SMALL, 12, C_DIM);
            vs.align = TA_RIGHT;
            float d = dist2d(g.pl.pos, marker_pos(m));
            if (d < 1000.0f) text_drawf(310, y + 2, &vs, "%.0f m", d); else text_drawf(310, y + 2, &vs, "%.1f km", d / 1000.0f);
        }
    }
    bool used = marker_used(clampi(s_list.sel, 0, MAX_MARKERS - 1));
    button(4, 196, 60, 26, "Pin", true);
    button(68, 196, 60, 26, "Name", used);
    button(132, 196, 60, 26, "Color", used);
    button(196, 196, 60, 26, "Route", used);
    button(260, 196, 56, 26, "Delete", used);
    ui_text(160, 225, 0.34f, C_DIM, AL_CENTER, "Pins are placed at the map's cursor and saved.");
}

static void draw_tabs(void)
{
    for (int t = 0; t < MS_TABS; t++) {
        bool on = t == s_tab;
        ui_panel(2 + t * 64, 1, 60, 22, on ? UIC(0x4A5C9A, 255) : UIC(0x232A44, 255), on ? C_GOLD : UIC(0x404A78, 255));
        ui_text(32 + t * 64, 5, 0.38f, on ? C_GOLD : C_TEXT, AL_CENTER, "%s", kTabNames[t]);
    }
}

static void draw_msg(float cx, float y)
{
    if (s_msgT <= 0) return;
    float a = clampf(s_msgT / 0.4f, 0, 1);
    TextStyle m = text_style(FONT_UI, 14, UIC(0xFFFFFF, 255));
    m.flags = TX_ELLIPSIS;
    m.maxW = 300;
    m.align = TA_CENTER;
    m.alpha = a;
    float tw, th;
    text_measure(&m, s_msg, &tw, &th);
    ui_rect(cx - tw * 0.5f - 6, y - 2, tw + 12, th + 4, UIC(0x0A0C18, (u8)(220 * a)));
    text_draw(cx, y, &m, s_msg);
}

// ------------------------------------------------------------------ screens
static void draw_map_overlays(void)
{
    // header: what's under the cursor and the zoom step
    V3 c = mapview_to_world(&s_mv, s_mv.x + s_mv.w * 0.5f, s_mv.y + s_mv.h * 0.5f);
    ui_rect(s_mv.x, s_mv.y, s_mv.w, 18, UIC(0x0E1226, 170));
    TextStyle hs = text_style(FONT_SMALL, 12, UIC(0xE8ECFF, 255));
    text_draw(s_mv.x + 6, s_mv.y + 2, &hs, city_district_name(city_district_at(c.x, c.z)));
    for (int l = 0; l < MV_LEVELS; l++) {
        float x = s_mv.x + s_mv.w - 12 - (MV_LEVELS - 1 - l) * 9;
        ui_circle(x, s_mv.y + 9, l == s_mv.level ? 3.5f : 2.2f, l <= s_mv.level ? C_GOLD : UIC(0x6A70A0, 255));
    }
    if (!s_swapped) {
        TextStyle fs = text_style(FONT_SMALL, 11, UIC(0xE8ECFF, 255));
        fs.flags = TX_SHADOW;
        text_draw(6, 226, &fs, "L/R zoom   Pad pans   A select   Y waypoint   X me   B back");
    }
    if (cfg.showFps) {
        int cached, cmax, kb, pend;
        maptiles_stats(&cached, &cmax, &kb, &pend);
        ui_rect(s_mv.x + 4, s_mv.y + 22, 250, 14, UIC(0x000000, 160));
        ui_text(s_mv.x + 8, s_mv.y + 22, 0.34f, UIC(0x80FF80, 255), AL_LEFT, "icons %d  tiles %d/%d +%d  tex %dKB  map %.1fms %s",
                s_icons, cached, cmax, pend, kb, s_drawMs, maptiles_ok() ? "" : "VECTOR");
    }
}

void mapscreen_draw_top(void)
{
    if (!s_inited) return;
    if (s_swapped) {
        // the details go up top when the map lives on the touch screen
        ui_grad(0, 0, 400, 240, UIC(0x141830, 255), UIC(0x1E1840, 255));
        draw_info(16, 14, 368, 196);
        ui_text(200, 222, 0.38f, C_DIM, AL_CENTER, "Tap icons  -  drag to pan  -  A select  Y waypoint  X me  B back");
        draw_msg(200, 198);
        return;
    }
    u64 t0 = svcGetSystemTick();
    s_icons = mapview_draw(&s_mv, s_hover, s_sel, true);
    s_drawMs = (svcGetSystemTick() - t0) / (float)SYSCLOCK_ARM11 * 1000.0f;
    draw_map_overlays();
    draw_msg(200, 204);
}

void mapscreen_draw_bottom(void)
{
    if (!s_inited) return;
    if (s_swapped) {
        u64 t0 = svcGetSystemTick();
        s_icons = mapview_draw(&s_mv, s_hover, s_sel, true);
        s_drawMs = (svcGetSystemTick() - t0) / (float)SYSCLOCK_ARM11 * 1000.0f;
        draw_map_overlays();
        ui_button(272, 4, 44, 24, "Swap", false);
        ui_button(272, 32, 44, 24, "+", false);
        ui_button(272, 60, 44, 24, "-", false);
        ui_button(272, 88, 44, 24, "Me", false);
        return;
    }
    ui_rect(0, 0, 320, 240, C_BG);
    draw_tabs();
    switch (s_tab) {
        case MS_INFO: {
            int i = shown();
            if (s_detail) draw_detail_list(6, 28, 308);
            else {
                ui_rect(2, 26, 316, 148, C_PANEL);
                draw_info(6, 28, 308, 144);
                bool way = gps_active() && i >= 0 && dist2d(gps_dest(), place_get(i)->pos) < 3.0f;
                button(4, 178, 100, 28, way ? "Clear route" : "Waypoint", true);
                char tb[24];
                if (i >= 0 && !travel_block(i)) snprintf(tb, sizeof tb, fare_for(i) ? "Travel $%d" : "Travel", fare_for(i));
                else snprintf(tb, sizeof tb, "Fast travel");
                button(110, 178, 100, 28, tb, i >= 0 && !travel_block(i));
                button(216, 178, 100, 28, "Details", i >= 0);
                button(4, 210, 58, 26, "-", true);
                button(66, 210, 58, 26, "+", true);
                button(128, 210, 58, 26, "Me", true);
                button(190, 210, 60, 26, "Swap", true);
                button(254, 210, 62, 26, "Pin", true);
            }
        } break;
        case MS_PLACES:  draw_places_tab(); break;
        case MS_FILTERS: draw_filters_tab(); break;
        case MS_LEGEND:  draw_legend_tab(); break;
        case MS_PINS:    draw_pins_tab(); break;
    }
    draw_msg(160, 154);
}

// ------------------------------------------------------------------ phone preview
void mapscreen_phone_update(float dt)
{
    if (!s_phoneInit) return;
    if (in.down & KEY_X) mapview_zoom(&s_phone, 1);
    if (in.down & KEY_Y) mapview_zoom(&s_phone, -1);
    mapview_update(&s_phone, dt);
    maptiles_pump(3.0f);
}

void mapscreen_phone_draw(float x, float y, float w, float h)
{
    if (!s_phoneInit) {
        mapview_setup(&s_phone, x, y, w, h);
        mapview_set_level(&s_phone, 3);
        s_phone.mpp = s_phone.mppTarget;
        s_phoneInit = true;
    }
    mapview_resize(&s_phone, x, y, w, h);
    mapview_center(&s_phone, g.pl.pos, true);
    mapview_draw(&s_phone, -1, -1, false);
}
