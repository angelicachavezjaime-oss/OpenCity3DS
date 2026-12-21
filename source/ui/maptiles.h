// maptiles.h - baked map textures for the full map and the phone map.
//
// The map is rasterized on the console from the same city layout the 3D world is built
// from (roads, sidewalks, district ground, building footprints, parks, ponds, the canal,
// the pier, the sea), so it always matches the streets you drive.
//
// Four levels, all within the PICA200's 1024 px texture limit:
//   L0  8 m/px  one 256x256 texture: the whole island        (baked while loading)
//   L1  4 m/px  4x4 tiles of 128x128                          (baked while loading)
//   L2  2 m/px  8x8 tiles, baked on demand into an LRU cache
//   L3  1 m/px  16x16 tiles, baked on demand into the same cache
// Map space: mx = WORLD_MAX - x (east is right), my = WORLD_MAX - z (north is up).
#pragma once
#include <3ds.h>
#include <citro3d.h>
#include <stdbool.h>

enum { MT_L0, MT_L1, MT_L2, MT_L3, MT_LEVELS };

bool  maptiles_init(void);               // after the text self-test (picks the texture format)
void  maptiles_bake_base(void);          // L0 + L1 (loading screen, ~50 ms)
bool  maptiles_ok(void);                 // false: draw the vector fallback instead
float maptiles_mpp(int level);           // meters per texel
int   maptiles_dim(int level);           // tiles per side
int   maptiles_px(int level);            // texels per tile side
const C3D_Tex* maptiles_tile(int level, int tx, int ty);   // ready texture, or NULL (and queued)
void  maptiles_pump(float budgetMs);     // bake queued tiles within a time budget
void  maptiles_stats(int* cached, int* cacheMax, int* kb, int* pending);
void  maptiles_exit(void);
