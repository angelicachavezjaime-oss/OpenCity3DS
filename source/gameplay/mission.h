// mission.h - table-driven mission scripting. A mission is an array of steps
// (MStep). Non-blocking steps run immediately; blocking steps (GOTO, ENTER,
// DEFEAT, FOLLOW, ...) wait for a condition. Global fail conditions: knocked
// out, nabbed, important vehicle wrecked, timer expired, spotted while sneaking.
// CHECKPOINT steps give retry points.
#pragma once
#include "game.h"

enum {
    M_END, M_TITLE, M_SAY, M_SAYNB, M_OBJ, M_GOTO, M_SPAWN_VEH, M_ENTER, M_SPAWN_PED, M_PATROL,
    M_DEFEAT, M_ROUTE, M_PED_ROUTE, M_FOLLOW, M_CATCH, M_TIMER, M_TIMER_OFF, M_HEAT, M_LOSE_HEAT,
    M_WAIT, M_SURVIVE, M_STEALTH, M_CHECKPOINT, M_WEAPON, M_TIME, M_DESTROY, M_PICKUP, M_HOSTILE,
    M_CAMERA, M_CLEAR, M_CASH, M_DESPAWN,
};

enum { GO_ANY, GO_FOOT, GO_VEHICLE, GO_SLOTVEH };
enum { MF_LOCKED = 1, MF_IMPORTANT = 2, MF_CAPTAIN = 4, MF_LOOP = 8 };
enum { RT_ROUTE, RT_FLEE, RT_RACER };

typedef struct {
    u8 op;
    s8 a, b;
    u8 flags;
    float x, z, r, v;
    const char* s1;
    const char* s2;
    const float* path;
    int pathLen;
} MStep;

typedef struct {
    const char* name;
    const char* giver;
    const char* blurb;
    int poi;           // where the mission starts
    u32 color;
    int reward;
    const MStep* steps;
    int nSteps;
} MissionDef;

extern const MissionDef g_missions[];
extern const int g_missionCount;

enum { MS_IDLE, MS_RUNNING, MS_FAILED, MS_PASSED };

void  mission_reset(void);
void  mission_update(float dt);
void  mission_draw(void);
int   mission_state(void);
bool  mission_active(void);
int   mission_current(void);
const char* mission_objective(void);
const char* mission_fail_reason(void);
float mission_timer(void);           // seconds left, < 0 = no timer
float mission_progress_timer(void);  // SURVIVE countdown, < 0 = none
int   mission_last_reward(void);
void  mission_start(int idx);
void  mission_retry(void);
void  mission_quit(void);
void  mission_fail(const char* reason);
void  mission_ack(void);             // close the passed/failed screen
bool  mission_marker(V3* pos, u32* color);
V3    mission_start_pos(int idx);
int   mission_next(void);            // next story mission index, -1 when finished
int   mission_targets(int* out, int max);   // ped indices to highlight
bool  mission_stealth(void);
