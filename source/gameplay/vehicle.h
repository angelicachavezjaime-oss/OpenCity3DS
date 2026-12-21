// vehicle.h - arcade vehicle model: acceleration curve, slip/drift via lateral
// grip, handbrake, suspension bounce, ramps/airtime, damage, smoke, wrecks,
// collisions (2-circle approximation vs. city boxes, cars, pedestrians).
#pragma once
#include "game.h"

int  vehicle_spawn(int type, V3 pos, float yaw, int ai);
void vehicle_free(int i);
void vehicles_clear(bool keepPlayers);
void vehicles_update(float dt);
void vehicles_draw(void);
void vehicle_drive(Vehicle* v, float throttle, float brake, float steer, bool handbrake, float dt);
void vehicle_steer_to(Vehicle* v, V3 target, float desired, float dt);
void vehicle_damage(int i, float amount, int byPlayer);
void vehicle_set_route(int i, const float* xz, int n, float speed, int ai, bool loop);
int  vehicle_nearest(V3 p, float maxDist);
int  vehicle_count_ai(int ai);
V3   vehicle_door(const Vehicle* v);
float vehicle_top_speed(const Vehicle* v);
