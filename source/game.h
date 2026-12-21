// game.h - shared game state: entities (player, vehicles, pedestrians,
// projectiles), world clock, heat, progression. One global instance `g`.
// Entities live in fixed arrays (no allocation in the game loop); each slot has
// a generation counter so handles (index | gen << 8) go stale when reused.
#pragma once
#include <3ds.h>
#include "engine/mathx.h"

#define MAX_VEH    26
#define MAX_PEDS   34
#define MAX_PROJ   24
#define MAX_EVENTS 8

// ------------------------------------------------------------------ weapons
enum { W_FISTS, W_BAT, W_BATON, W_BLASTER, W_NETGUN, W_CONFETTI, W_COUNT };

typedef struct {
    const char* name;
    const char* desc;
    float damage, range, cooldown;
    bool  ranged;
    float projSpeed;
    int   ammoPack, price;
    u32   color;
} WeaponDef;

// ------------------------------------------------------------------ vehicles
enum { VT_COMPACT, VT_SEDAN, VT_SPORTS, VT_VAN, VT_PICKUP, VT_BUS, VT_TAXI, VT_POLICE,
       VT_MOTO, VT_BOAT, VT_SWAT, VT_HELI, VT_COUNT };

typedef struct {
    const char* brand;
    const char* model;
    float length, width, height;
    float topSpeed, accel, brake, turn, grip, mass, health;
    u32   paint;
    bool  twoWheel, water, air, fixedPaint;
} VehDef;

enum { AI_NONE, AI_PARKED, AI_TRAFFIC, AI_POLICE, AI_ROUTE, AI_RACER, AI_FLEE, AI_HELI, AI_BLOCK };

typedef struct {
    bool  active;
    u8    gen;
    u8    type, ai;
    bool  hasDriver, playerIn, wrecked, siren, mission, locked;
    V3    pos;
    float yaw;
    float speed;        // forward speed (m/s, signed)
    float lateral;      // sideways slip (m/s)
    float vy;           // vertical speed
    float steer;        // smoothed steering -1..1 (positive = right)
    float pitch, roll;  // visual tilt
    float bounce, bounceVel;
    float health;
    u32   paint;
    float t, stuck, honk, smoke, wreckT, sirenT, skid, airT, groundY;
    // traffic navigation
    s16   ni, nj;       // node we are driving toward
    s8    dx, dz;       // travel direction on the grid
    V3    target;
    float desired;
    // scripted route (missions, races, chases)
    const float* route; // pairs of x,z
    int   routeLen, routeIdx;
    float routeSpeed;
    bool  routeLoop;
    int   lap, checkpoint;
    int   lastHitBy;    // 1 = player
    float rampAir;      // stunt tracking
    float unstick;      // AI: reversing out of a jam
    bool  important;    // mission vehicle: wrecking it fails the mission
    bool  copsOut;      // police: officers already got out
    float rollVel, pitchVel, prevSpeed;   // body springs (visual)
    u8    tuned;        // street tune from a mod shop: +8% top speed
} Vehicle;

// ------------------------------------------------------------------ pedestrians
enum { PK_CIV, PK_COP, PK_THUG, PK_BOSS, PK_GUARD, PK_RUNNER, PK_CONTACT, PK_SWAT };
enum { PS_WALK, PS_IDLE, PS_FLEE, PS_KNOCK, PS_DOWN, PS_GETUP, PS_CHASE, PS_ATTACK, PS_PATROL,
       PS_RUN_ROUTE, PS_KO, PS_COWER };

typedef struct {
    bool  active;
    u8    gen;
    u8    kind, state;
    V3    pos, vel;
    float yaw;
    float hp, maxHp;
    float t, anim, cd, stun, net, flash, hitT, fade, windup, dash, charge;
    u32   hatColorTag;  // non-zero: boss wears a captain hat of this color
    u32   jacket, pants, skin, hair;
    float scale, speedMul;
    s16   bx, bz;       // sidewalk block
    u8    corner;
    s8    dir;
    V3    goal, patrolA, patrolB;
    u8    leg;
    float alert;        // guards: 0..1 suspicion
    const float* route;
    int   routeLen, routeIdx;
    int   weapon;
    bool  mission, hostile;
    int   car;          // police car this cop arrived in (-1)
    const char* name;   // bosses / contacts
    // smoothed animation inputs (see ped_anim in peds.c)
    float aWalk, aRun, aLie, aPunch, aRoll, aLean, aYaw, aArms, aIdle;
} Ped;

// ------------------------------------------------------------------ player
enum { PL_FOOT, PL_DRIVE, PL_KO, PL_NABBED };
enum { SK_DRIVE, SK_STAMINA, SK_STRENGTH, SK_SHOOT, SK_COUNT };
enum { STAT_DIST_DRIVEN, STAT_DIST_WALKED, STAT_KOS, STAT_CRIMES, STAT_MAX_STARS,
       STAT_CARS_TAKEN, STAT_JUMPS, STAT_NABBED, STAT_COUNT };

typedef struct {
    V3    pos, vel;
    float yaw;
    bool  onGround;
    u8    state;
    int   veh;                 // vehicle index while driving
    float hp, maxHp, stamina, maxStamina;
    float anim, attackT, attackCD, attackBuf, rollT, bHeld, invuln, flash, stun, net, regenT, staminaT;
    bool  sprinting, aiming, sprintLatched;
    int   weapon;
    s16   ammo[W_COUNT];
    u8    owned;               // weapon bitmask
    int   lock;                // locked ped index or -1
    u32   jacket, pants, skin, hair;
    char  name[20];
    s32   cash;
    float skills[SK_COUNT];
    float koT;
    float aimYaw, aimPitch;    // first-person aim
    float jumpAir;             // stunt jump air time
    V3    jumpFrom;
    int   jumpRamp;
    bool  interact;            // A pressed this frame with nothing else to do (POIs use it)
    float rHeld;               // camera button hold time
    V3    lastSafe;            // last dry position (water rescue)
    V3    rollDir;
} Player;

typedef struct {
    bool  active;
    u8    type, owner;         // owner 0 = player, 1 = enemy
    V3    pos, vel;
    float life;
} Projectile;

typedef struct { V3 pos; float radius, t; } ChaosEvent;

enum { WX_CLEAR, WX_RAIN, WX_FOG, WX_COUNT };

typedef struct {
    Player     pl;
    Vehicle    veh[MAX_VEH];
    Ped        ped[MAX_PEDS];
    Projectile proj[MAX_PROJ];
    ChaosEvent ev[MAX_EVENTS];
    int        evHead;

    float time;                // session seconds (pauses with the game)
    float timeOfDay;           // hours 0..24
    int   weather;
    float weatherT, rain;      // rain 0..1
    float heat;                // wanted level 0..5 (stars = ceil-ish)
    float unseen;              // seconds unseen by police
    float copSpawnT;

    u8    storyDone;
    u32   tapes, jumps;
    u16   racesWon, gigsDone;
    u8    garageVeh;
    u32   stats[STAT_COUNT];
    u32   playSeconds;
    float playAccum;
    u8    difficulty;
    int   radio;               // station, -1 = off
    bool  god, freeCam, noPolice;
    Rng   rng;
} Game;

extern Game g;

// ------------------------------------------------------------------ helpers (game.c)
const WeaponDef* weapon_def(int w);
const VehDef*    veh_def(int type);
int   wanted_stars(void);
float diff_enemy_damage(void);
float diff_heat_mul(void);
void  game_chaos(V3 pos, float radius);
bool  game_chaos_near(V3 pos, float since, V3* where);
void  game_add_cash(int amount, bool showMsg);
void  game_new(const char* name, u32 jacket, u32 pants, u32 skin, u32 hair);
void  game_respawn_at(V3 pos, float yaw);
bool  game_save(void);
bool  game_load(void);
const char* game_time_string(void);
u32   veh_handle(int i);
int   veh_from_handle(u32 h);
u32   ped_handle(int i);
int   ped_from_handle(u32 h);
