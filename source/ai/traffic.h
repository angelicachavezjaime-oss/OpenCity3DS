// traffic.h - ambient traffic: lane following on the road grid, traffic lights,
// car-following, honking, random turns, spawn/despawn around the player with a
// per-district density budget.
#pragma once
#include "game.h"

void traffic_update(float dt, float densityMul);
void traffic_ai(Vehicle* v, float dt);
void traffic_attach(Vehicle* v);   // put a vehicle onto the nearest lane as traffic
int  traffic_count(void);
