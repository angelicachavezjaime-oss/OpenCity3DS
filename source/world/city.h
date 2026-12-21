// city.h - Port Vesper: procedural city layout, collision, streaming and drawing.
//
// The island is a GRID x GRID array of CELL-metre cells (2 km x 2 km).
// Every land cell has a road strip along its west edge (local x 0..12) and its
// south edge (local z 0..12); the rest is a city block with a 3 m sidewalk ring.
// Intersections sit at cell corners. Rows cz < LAND_Z0 are open sea.
// Everything is deterministic: the same seed always builds the same city.
#pragma once
#include <3ds.h>
#include "engine/mathx.h"

#define CELL      64.0f
#define GRID      32
#define ROADW     12.0f
#define LANE_OFF  3.0f
#define LAND_Z0   3
#define WORLD_MAX (CELL * GRID)

enum {
    D_SEA, D_HARBOR, D_BEACH, D_INDUSTRY, D_DOWNTOWN, D_MIDTOWN, D_SUBURBS, D_PARK, D_CANAL, D_COUNT
};

typedef struct { float x0, z0, x1, z1, y1; } Box;   // world space, from ground up to y1

enum {
    POI_DEPOT, POI_SAFEHOUSE, POI_MART, POI_SPRAY, POI_CLINIC, POI_PRECINCT, POI_CASINO,
    POI_BANK, POI_PEARL, POI_HQ, POI_SCRAPYARD, POI_DOCK, POI_RACE, POI_COUNT
};

typedef struct {
    const char* name;
    const char* blurb;
    int cx, cz;
    float h;          // building height
    u32 color;        // building color
    u32 sign;         // neon sign color
} PoiDef;

typedef struct { float x0, z0, x1, z1, h; int dir; } Ramp;   // dir: 0 +x, 1 -x, 2 +z, 3 -z

// ---- setup (loading screen) ----
void city_init(void);
int  city_build_collision(int budget);   // returns cells still to process (0 = done)

// ---- layout queries ----
int  city_district(int cx, int cz);
int  city_district_at(float x, float z);
const char* city_district_name(int d);
u32  city_district_color(int d);         // map color
bool city_cell_land(int cx, int cz);

// ---- physics ----
const Box* city_cell_boxes(int cx, int cz, int* n);
bool  city_collide(float* x, float* z, float r, float y, V3* normal);
float city_ray_frac(V3 a, V3 b);         // 1.0 = clear line of sight
bool  city_in_water(float x, float z);
float city_ground_y(float x, float z);
bool  city_on_road(float x, float z);
int   city_ramp_at(float x, float z);    // -1 if none
int   city_ramp_count(void);
const Ramp* city_ramp(int i);

// ---- roads / traffic ----
bool city_node_ok(int i, int j);
V3   city_node(int i, int j);
bool city_light_green(int i, int j, int axis, float time);   // axis 0 = traffic moving along x
bool city_nearest_node(V3 p, int* i, int* j);
bool city_random_lane(Rng* r, V3 near, float minD, float maxD, V3* pos, float* yaw,
                      int* ni, int* nj, int* dx, int* dz);
V3   city_random_sidewalk(Rng* r, V3 near, float minD, float maxD, int* bx, int* bz, int* corner);
V3   city_sidewalk_corner(int bx, int bz, int corner);

// ---- points of interest ----
const PoiDef* city_poi(int id);
V3   city_poi_door(int id);
int  city_poi_at(V3 p, float radius);    // -1 if none
V3   city_pier_end(void);

// ---- map data (what the 2D map is baked from) ----
enum { MAPK_BUILDING, MAPK_POI, MAPK_WATER, MAPK_PARKING, MAPK_YARD, MAPK_PATH, MAPK_GREEN, MAPK_STRUCT, MAPK_TANK };
typedef struct { float x0, z0, x1, z1; u8 kind; u32 color; } MapRect;   // world coordinates
int  city_cell_footprints(int cx, int cz, MapRect* out, int max);
void city_pier_box(float* x0, float* z0, float* x1, float* z1);

// ---- streaming / rendering ----
void city_stream(V3 center, float radius, int budget);
void city_draw(float drawDist, float lodDist);
void city_draw_dynamic(float time);      // traffic light lamps + sea (dynamic buffer)
int  city_slots_used(void);
