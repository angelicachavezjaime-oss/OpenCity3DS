// peds.h - pedestrians and all on-foot NPCs (civilians, cops, thugs, bosses,
// guards with vision cones, runners, contacts). Non-graphic: hits make cartoon
// stars, knocked-out characters fade away.
#pragma once
#include "game.h"

#define HIT_KNOCK    1
#define HIT_BIG      2
#define HIT_STUN     4
#define HIT_NET      8
#define HIT_BYPLAYER 16
#define HIT_SPLASH   32

int  ped_spawn(int kind, V3 pos, float yaw);
void ped_free(int i);
void peds_clear(bool keepMission);
void peds_update(float dt, float densityMul);
void peds_draw(void);
void ped_hit(int i, float dmg, V3 from, int flags, V3 fly);
int  ped_find_target(V3 p, float yaw, float range, float cone);
void ped_eject_driver(const Vehicle* v);
bool ped_is_down(int i);      // knocked, down, KO or getting up
bool ped_is_ko(int i);
int  peds_count(int kind);
bool peds_guard_spotted(void);  // a guard reached full alert since last call
void ped_set_patrol(int i, V3 a, V3 b);
void ped_set_route(int i, const float* xz, int n, float speedMul);
