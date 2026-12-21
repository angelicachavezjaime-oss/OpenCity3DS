// models.h - procedural vehicle meshes and box-built characters/props.
// Meshes live in normal RAM and are transformed on the CPU into the dynamic
// vertex buffer each frame (see gfx3d.h).
#pragma once
#include "render/gfx3d.h"
#include "game.h"

typedef struct { Vtx* v; int n; int paintStart, paintCount; } Model;

typedef struct {
    V3    pos;
    float yaw, scale;
    u32   jacket, pants, skin, hair;
    float walk;       // walk cycle phase (radians)
    float walkAmt;    // 0..1 swing amplitude
    float punch;      // 0..1 right arm forward (punch / aim)
    float lean;       // forward lean (radians)
    float lie;        // 0 standing .. 1 lying on its back
    float sit;        // 0..1 seated (drivers)
    float armsUp;     // 0..1 cowering
    int   hat;        // 0 hair, 1 cop cap, 2 beanie, 3 captain hat, 4 helmet
    u32   hatColor;
    bool  flash;      // white hit flash
    bool  lod;        // distant: fewer boxes
    bool  shadow;
    int   held;       // weapon in hand (W_*), W_FISTS = nothing
    // motion detail (all optional: zero = neutral)
    float roll;       // side lean into turns (radians, + = toward the right hand)
    float run;        // 0 walk .. 1 sprint: longer stride, bent elbows
    float air;        // 0..1 airborne tuck
    float land;       // 0..1 landing squash
    float spin;       // tumble around the hips (dodge roll), radians
    float idle;       // clock for breathing / weight shift
    int   punchArm;   // 0 right arm punches, 1 left
    bool  hi;         // near the camera: knees, elbows, hands and feet
} PersonPose;

void models_init(void);
const Model* model_vehicle(int type);

void draw_person(const PersonPose* p);
void draw_vehicle(const Vehicle* v, bool lod);
void draw_marker(V3 pos, u32 color, float t, int shape);   // 0 diamond, 1 cube, 2 house, 3 flag
void draw_crate(V3 pos, float yaw, float size, u32 color);
void draw_tape(V3 pos, float t);
void draw_shadow(V3 pos, float r);
void draw_spotlight(V3 pos, float r);
