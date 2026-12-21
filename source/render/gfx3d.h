// gfx3d.h - citro3d rendering core.
//
// Two kinds of geometry:
//  * POOL: a big linear-memory vertex buffer holding streamed city chunks.
//    Vertices are chunk-local; each draw supplies the chunk's world origin.
//  * DYNAMIC: rebuilt every frame on the CPU (cars, people, particles, markers),
//    written camera-relative into a double-buffered linear buffer and drawn
//    in a single call per eye.
// Everything is camera-relative on the GPU, so its 24-bit floats never see
// large world coordinates (no jitter far from the origin).
#pragma once
#include <3ds.h>
#include <citro3d.h>
#include "engine/mathx.h"

typedef struct { float x, y, z; u8 r, g, b, a; } Vtx;   // 16 bytes

#define A_SOLID 255   // normal lit surface
#define A_GLOW  0     // emissive: unaffected by night darkening

typedef struct {
    V3 pos, fwd, right, up;
    float fovY;        // vertical field of view (radians) of the 400x240 image
    float nearZ, farZ;
} Cam;

typedef struct {
    u32   sky;          // clear color and fog color, 0xRRGGBB
    float tint[3];      // day/night light multiplier 0..1
    float fogStart, fogEnd;
} Env;

bool gfx3d_init(int poolVerts);
void gfx3d_exit(void);
C3D_RenderTarget* gfx3d_target(int eye);

// static pool
Vtx* gfx3d_pool(void);
int  gfx3d_pool_size(void);
void gfx3d_pool_flush(int first, int count);

// per frame
void gfx3d_frame_prepare(const Cam* cam, const Env* env);   // before writing dynamic geometry
const Cam* gfx3d_cam(void);
const Env* gfx3d_env(void);
void gfx3d_eye_begin(int eye, float iod, float focus);      // inside C3D_FrameBegin/End
void gfx3d_eye_begin_noclear(int eye, float iod, float focus); // keeps whatever is already in the target
void gfx3d_draw_pool(int first, int count, V3 origin);
void gfx3d_draw_dynamic(void);
void gfx3d_eye_end(void);   // restore citro2d's GPU state after the 3D pass (call before any 2D)
bool gfx3d_project(V3 world, float* sx, float* sy, float* depth);
bool gfx3d_sphere_visible(V3 c, float r);
int  gfx3d_stat_draws(void);
int  gfx3d_stat_verts(void);

// dynamic geometry writers (world-space input)
Vtx* dyn_alloc(int n);
int  dyn_used(void);
int  dyn_capacity(void);
void dyn_quad(V3 a, V3 b, V3 c, V3 d, u32 rgb, u8 alpha);
void dyn_mesh(const Vtx* src, int n, const Mat34* m, u32 paint, int paintStart, int paintCount,
              float shade, int alphaOverride);
void dyn_box(const Mat34* m, u32 rgb, u8 alpha);     // unit box: x,z in [-0.5,0.5], y in [0,1]
void dyn_flat_disc(V3 c, float r, u32 rgb, u8 alpha); // ground blob (shadows, markers)
