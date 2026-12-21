// particles.h - pooled camera-facing particles (hard cap, no allocation).
#pragma once
#include "engine/mathx.h"

enum { P_SMOKE, P_SPARK, P_STAR, P_CONFETTI, P_SPLASH, P_DUST, P_EXHAUST, P_WAKE, P_NET, P_COUNT };

void particles_clear(void);
void particles_spawn(int type, V3 pos, int count);
void particles_burst(int type, V3 pos, V3 vel, int count, float spread);
void particles_update(float dt);
void particles_draw(void);
int  particles_alive(void);
