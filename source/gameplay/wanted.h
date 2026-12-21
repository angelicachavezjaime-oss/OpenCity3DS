// wanted.h - heat (0-5 stars): crimes raise it; it decays when no officer has
// seen you for a while (and drops a star instantly when you switch cars
// unseen). Escalation: foot cops -> patrol cars -> roadblocks -> helicopter ->
// riot van. Officers arrest you if they catch you standing still.
#pragma once
#include "game.h"

void  wanted_crime(float amount, V3 where);
void  wanted_update(float dt);
void  wanted_clear(void);
void  wanted_set(int stars);
void  wanted_vehicle_swap(void);     // call when the player changes vehicle
bool  wanted_seen(void);
float wanted_arrest_progress(void);  // 0..1
void  police_car_ai(Vehicle* v, float dt);
void  heli_ai(Vehicle* v, float dt);
