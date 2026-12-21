// minimap.h - heading-up radar (bottom screen, optional small copy on top) and
// the north-up full map. Map polygons are clipped to their square on the CPU.
#pragma once
#include <stdbool.h>

void minimap_draw_radar(float cx, float cy, float half, float metersPerPx, bool rotate);
void minimap_draw_full(float x, float y, float w, float h, float zoom, float panX, float panZ);
void minimap_draw_legend(float x, float y);
