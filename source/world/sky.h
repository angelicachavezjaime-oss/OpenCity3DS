// sky.h - day/night cycle and weather. One in-game hour = 30 real seconds.
#pragma once
#include "render/gfx3d.h"

void  sky_update(float dt);
void  sky_env(Env* out, float drawDist);
bool  sky_is_night(void);
float sky_daylight(void);         // 0 night .. 1 noon
const char* sky_weather_name(int w);
void  sky_set_weather(int w);
