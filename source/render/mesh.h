// mesh.h - CPU mesh builder used for city chunks and procedural models.
// Faces get fake directional lighting baked into their vertex colors.
#pragma once
#include "render/gfx3d.h"

typedef struct {
    Vtx* v;
    int  n, cap;
    bool overflow;
    float ox, oy, oz;     // subtracted from every position (chunk-local output)
} MeshB;

enum {
    BF_TOP = 1, BF_BOTTOM = 2, BF_PX = 4, BF_NX = 8, BF_PZ = 16, BF_NZ = 32,
    BF_SIDES = BF_PX | BF_NX | BF_PZ | BF_NZ,
    BF_NOBOTTOM = BF_TOP | BF_SIDES,
    BF_ALL = 63,
};

void  mb_init(MeshB* b, Vtx* buf, int cap);
float mb_shade(V3 normal);                       // 0.5 .. 1.0
void  mb_tri(MeshB* b, V3 a, V3 c, V3 d, u32 rgb, u8 alpha);
void  mb_quad(MeshB* b, V3 a, V3 c, V3 d, V3 e, u32 rgb, u8 alpha);         // flat colored
void  mb_quad_lit(MeshB* b, V3 a, V3 c, V3 d, V3 e, u32 rgb, u8 alpha);     // shaded by normal
void  mb_box(MeshB* b, float x0, float y0, float z0, float x1, float y1, float z1,
             u32 rgb, u8 alpha, int faces);
void  mb_flat(MeshB* b, float x0, float z0, float x1, float z1, float y, u32 rgb, u8 alpha);
void  mb_cyl(MeshB* b, float cx, float cz, float r, float y0, float y1, int sides,
             u32 rgb, u8 alpha, bool cap);
void  mb_roof(MeshB* b, float x0, float z0, float x1, float z1, float y0, float y1,
              bool ridgeAlongX, u32 roofRgb, u32 gableRgb);
void  mb_wedge(MeshB* b, float x0, float z0, float x1, float z1, float h, int dir, u32 rgb);
void  mb_cone(MeshB* b, float cx, float cz, float r, float y0, float y1, int sides, u32 rgb);
