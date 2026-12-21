// mapview.h - one map renderer for the full map and the phone map: baked tiles (or a
// vector fallback), district labels that fade with zoom, the GPS route, category
// icons with shapes + letters, the player arrow and a cursor. A MapView is just view
// state, so each screen keeps its own.
#pragma once
#include "game.h"

#define MV_LEVELS 7

typedef struct {
    float x, y, w, h;            // viewport on its screen
    float cx, cy;                // map-space center (mx = WORLD_MAX - x, my = WORLD_MAX - z)
    float mpp, mppTarget;        // meters per pixel, eased toward the target
    int   level;                 // zoom step, 0 = the whole island
    float vx, vy;                // pan velocity in map m/s (stick and fling momentum)
    bool  dragging;
    float lastTx, lastTy, flingVx, flingVy;
} MapView;

void  mapview_setup(MapView* v, float x, float y, float w, float h);
void  mapview_resize(MapView* v, float x, float y, float w, float h);
float mapview_level_mpp(const MapView* v, int level);
void  mapview_set_level(MapView* v, int level);      // eased; keeps the center
void  mapview_zoom(MapView* v, int dir);             // +1 in, -1 out
void  mapview_center(MapView* v, V3 world, bool instant);
void  mapview_pan(MapView* v, float stickX, float stickY, float dt);
void  mapview_drag(MapView* v, bool touching, bool touchDown, float tx, float ty, float dt);
void  mapview_update(MapView* v, float dt);          // zoom easing, momentum, edge spring
V3    mapview_to_world(const MapView* v, float sx, float sy);
void  mapview_to_screen(const MapView* v, V3 world, float* sx, float* sy);
int   mapview_pick(const MapView* v, float sx, float sy, float radiusPx);   // place index or -1
int   mapview_draw(const MapView* v, int hover, int sel, bool cursor);      // icons drawn
void  mapview_icon(float x, float y, float r, int shape, u32 color, char glyph);
