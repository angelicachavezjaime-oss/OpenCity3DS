// player.h - the protagonist: on-foot controller (camera-relative movement,
// tap-B jump / hold-B sprint, stamina, dodge roll, lock-on, aim mode with
// optional gyro), vehicles (enter / carjack / exit / bail out), health,
// knock-outs and arrests.
#pragma once
#include "game.h"

void player_reset(V3 pos, float yaw);
void player_update(float dt);
void player_draw(void);
void player_enter_vehicle(int vi);
void player_exit_vehicle(bool bail);
void player_hurt(float dmg, V3 from, int flags);
void player_heal(float amount);
void player_give_weapon(int w, int ammo);
void player_nabbed(void);
void player_rescue_from_water(void);
bool player_driving_type(int type);
int  player_vehicle(void);   // index or -1
