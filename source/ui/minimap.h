// minimap.h - heading-up radar (bottom screen, optional small copy on top). Shows the
// places database (world/places.h) and the GPS route. The full map is ui/mapscreen.c.
// Map polygons are clipped to their square on the CPU.
#pragma once
#include <stdbool.h>

void minimap_draw_radar(float cx, float cy, float half, float metersPerPx, bool rotate);
