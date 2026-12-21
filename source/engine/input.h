// input.h - button/touch/stick polling with logical actions, presets and remapping.
//
// Jump vs sprint rule (documented in docs/CONTROLS.md):
//   B released within 0.20 s of being pressed = JUMP.  B held longer = SPRINT.
#pragma once
#include <3ds.h>
#include <stdbool.h>

typedef enum {
    // on foot
    ACT_INTERACT,     // enter vehicle / talk / pick up / confirm
    ACT_JUMP_SPRINT,  // tap = jump, hold = sprint
    ACT_ATTACK,       // punch / swing / fire
    ACT_DODGE,        // dodge roll
    ACT_LOCKON,       // hold = lock nearest target, tap while locked = next target
    ACT_CAMERA,       // tap = recenter camera, hold = first-person aim
    ACT_CAM_LEFT,
    ACT_CAM_RIGHT,
    ACT_WEAPON_NEXT,
    ACT_WEAPON_PREV,
    // driving
    ACT_GAS,
    ACT_BRAKE,        // brake / reverse
    ACT_HANDBRAKE,
    ACT_EXIT,         // leave vehicle
    ACT_HORN,         // horn / siren
    ACT_LOOKBACK,
    ACT_RADIO_NEXT,
    ACT_RADIO_PREV,
    // global
    ACT_PAUSE,
    ACT_MAP,
    ACT_COUNT
} Action;

typedef enum { SCHEME_DEFAULT = 0, SCHEME_ARCADE, SCHEME_LEFTY, SCHEME_COUNT } ControlScheme;

typedef struct {
    u32 down, held, up;          // raw keys this frame
    float sx, sy, smag;          // circle pad: deadzoned, radially normalized (-1..1)
    float cx, cy;                // C-stick (New 3DS), 0 when absent
    bool touching, touchDown, touchUp;
    int tx, ty;                  // current (or last) touch point
    float gyroYaw, gyroPitch;    // degrees per second (approx.)
    u32 bind[ACT_COUNT];         // key mask bound to each action
    int scheme;
} InputState;

extern InputState in;

void input_init(void);
void input_exit(void);
void input_poll(void);
void input_set_scheme(int scheme);
const char* input_scheme_name(int scheme);
const char* input_action_name(int a);
const char* input_key_name(u32 key);
u32  input_any_key_down(void);   // first single remappable key pressed this frame, 0 if none

bool act_down(Action a);
bool act_held(Action a);
bool act_up(Action a);
bool touch_hit(int x, int y, int w, int h);   // touch started inside rect this frame
bool touch_inside(int x, int y, int w, int h); // currently touching inside rect
