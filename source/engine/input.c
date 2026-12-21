// input.c - see input.h
#include "engine/input.h"
#include <math.h>
#include <string.h>

InputState in;

#define CP_DEADZONE 15.0f
#define CP_MAX      150.0f

static const u32 kRemappable[] = {
    KEY_A, KEY_B, KEY_X, KEY_Y, KEY_L, KEY_R, KEY_ZL, KEY_ZR,
    KEY_DUP, KEY_DDOWN, KEY_DLEFT, KEY_DRIGHT, KEY_START, KEY_SELECT,
};

static const char* kActionNames[ACT_COUNT] = {
    "Interact / enter", "Jump (tap) / Sprint (hold)", "Attack", "Dodge roll", "Lock-on",
    "Camera recenter / aim", "Camera left", "Camera right", "Next weapon", "Previous weapon",
    "Accelerate", "Brake / reverse", "Handbrake", "Exit vehicle", "Horn / siren", "Look back",
    "Next radio station", "Previous radio station", "Pause / phone", "Map",
};

static void preset(u32* b, int scheme)
{
    // shared defaults
    b[ACT_PAUSE] = KEY_START;
    b[ACT_MAP]   = KEY_SELECT;
    switch (scheme) {
        default:
        case SCHEME_DEFAULT:
        case SCHEME_ARCADE:
            b[ACT_INTERACT] = KEY_A;   b[ACT_JUMP_SPRINT] = KEY_B;
            b[ACT_ATTACK] = KEY_X;     b[ACT_DODGE] = KEY_Y;
            b[ACT_LOCKON] = KEY_L | KEY_ZL; b[ACT_CAMERA] = KEY_R;
            b[ACT_CAM_LEFT] = KEY_DLEFT; b[ACT_CAM_RIGHT] = KEY_DRIGHT;
            b[ACT_WEAPON_NEXT] = KEY_DUP; b[ACT_WEAPON_PREV] = KEY_DDOWN;
            if (scheme == SCHEME_ARCADE) {
                b[ACT_GAS] = KEY_R | KEY_ZR;  b[ACT_BRAKE] = KEY_L | KEY_ZL;
                b[ACT_HANDBRAKE] = KEY_B;     b[ACT_EXIT] = KEY_Y;
                b[ACT_HORN] = KEY_X;          b[ACT_LOOKBACK] = KEY_A;
            } else {
                b[ACT_GAS] = KEY_A | KEY_ZR;  b[ACT_BRAKE] = KEY_B | KEY_ZL;
                b[ACT_HANDBRAKE] = KEY_X;     b[ACT_EXIT] = KEY_Y;
                b[ACT_HORN] = KEY_L;          b[ACT_LOOKBACK] = KEY_R;
            }
            b[ACT_RADIO_NEXT] = KEY_DUP; b[ACT_RADIO_PREV] = KEY_DDOWN;
            break;
        case SCHEME_LEFTY:
            // face buttons <-> D-pad (mirrored positions)
            b[ACT_INTERACT] = KEY_DRIGHT; b[ACT_JUMP_SPRINT] = KEY_DDOWN;
            b[ACT_ATTACK] = KEY_DUP;      b[ACT_DODGE] = KEY_DLEFT;
            b[ACT_LOCKON] = KEY_L | KEY_ZL; b[ACT_CAMERA] = KEY_R;
            b[ACT_CAM_LEFT] = KEY_Y;      b[ACT_CAM_RIGHT] = KEY_A;
            b[ACT_WEAPON_NEXT] = KEY_X;   b[ACT_WEAPON_PREV] = KEY_B;
            b[ACT_GAS] = KEY_DRIGHT | KEY_ZR; b[ACT_BRAKE] = KEY_DDOWN | KEY_ZL;
            b[ACT_HANDBRAKE] = KEY_DUP;   b[ACT_EXIT] = KEY_DLEFT;
            b[ACT_HORN] = KEY_L;          b[ACT_LOOKBACK] = KEY_R;
            b[ACT_RADIO_NEXT] = KEY_X;    b[ACT_RADIO_PREV] = KEY_B;
            break;
    }
}

void input_set_scheme(int scheme)
{
    if (scheme < 0 || scheme >= SCHEME_COUNT) scheme = SCHEME_DEFAULT;
    in.scheme = scheme;
    preset(in.bind, scheme);
}

const char* input_scheme_name(int s)
{
    static const char* n[] = { "Default", "Arcade (R gas / L brake)", "Left-handed" };
    return (s >= 0 && s < SCHEME_COUNT) ? n[s] : "?";
}

const char* input_action_name(int a) { return (a >= 0 && a < ACT_COUNT) ? kActionNames[a] : "?"; }

const char* input_key_name(u32 key)
{
    static char buf[48];
    static const struct { u32 k; const char* n; } names[] = {
        { KEY_A, "A" }, { KEY_B, "B" }, { KEY_X, "X" }, { KEY_Y, "Y" }, { KEY_L, "L" }, { KEY_R, "R" },
        { KEY_ZL, "ZL" }, { KEY_ZR, "ZR" }, { KEY_DUP, "Up" }, { KEY_DDOWN, "Down" },
        { KEY_DLEFT, "Left" }, { KEY_DRIGHT, "Right" }, { KEY_START, "START" }, { KEY_SELECT, "SELECT" },
    };
    buf[0] = 0;
    for (unsigned i = 0; i < sizeof names / sizeof names[0]; i++) {
        if (key & names[i].k) {
            if (buf[0]) strncat(buf, "/", sizeof buf - strlen(buf) - 1);
            strncat(buf, names[i].n, sizeof buf - strlen(buf) - 1);
        }
    }
    if (!buf[0]) strcpy(buf, "-");
    return buf;
}

u32 input_any_key_down(void)
{
    for (unsigned i = 0; i < sizeof kRemappable / sizeof kRemappable[0]; i++)
        if (in.down & kRemappable[i]) return kRemappable[i];
    return 0;
}

void input_init(void)
{
    memset(&in, 0, sizeof in);
    input_set_scheme(SCHEME_DEFAULT);
    HIDUSER_EnableGyroscope();
    HIDUSER_EnableAccelerometer();
}

void input_exit(void)
{
    HIDUSER_DisableAccelerometer();
    HIDUSER_DisableGyroscope();
}

static void stick_norm(const circlePosition* p, float* ox, float* oy, float* omag)
{
    float x = p->dx, y = p->dy;
    float m = sqrtf(x * x + y * y);
    if (m < CP_DEADZONE) { *ox = *oy = 0; if (omag) *omag = 0; return; }
    float n = (m - CP_DEADZONE) / (CP_MAX - CP_DEADZONE);
    if (n > 1.0f) n = 1.0f;
    *ox = x / m * n;
    *oy = y / m * n;
    if (omag) *omag = n;
}

void input_poll(void)
{
    hidScanInput();
    in.down = hidKeysDown();
    in.held = hidKeysHeld();
    in.up   = hidKeysUp();

    circlePosition cp, cs;
    hidCircleRead(&cp);
    stick_norm(&cp, &in.sx, &in.sy, &in.smag);
    hidCstickRead(&cs);
    stick_norm(&cs, &in.cx, &in.cy, NULL);

    bool wasTouching = in.touching;
    in.touching = (in.held & KEY_TOUCH) != 0;
    in.touchDown = in.touching && !wasTouching;
    in.touchUp = !in.touching && wasTouching;
    if (in.touching) {
        touchPosition t;
        hidTouchRead(&t);
        in.tx = t.px;
        in.ty = t.py;
    }

    angularRate gr;
    hidGyroRead(&gr);
    // raw units are roughly 14.3 per degree/second; axes depend on hold orientation
    in.gyroYaw = gr.y / 14.3f;
    in.gyroPitch = gr.x / 14.3f;
}

bool act_down(Action a) { return (in.down & in.bind[a]) != 0; }
bool act_held(Action a) { return (in.held & in.bind[a]) != 0; }
bool act_up(Action a)   { return (in.up & in.bind[a]) != 0; }

bool touch_hit(int x, int y, int w, int h)
{
    return in.touchDown && in.tx >= x && in.tx < x + w && in.ty >= y && in.ty < y + h;
}

bool touch_inside(int x, int y, int w, int h)
{
    return in.touching && in.tx >= x && in.tx < x + w && in.ty >= y && in.ty < y + h;
}
