// intro.h - boot sequence (studio card, legal/health card, kinetic title
// reveal + PRESS START), the loading screen (real staged progress, 3D model
// showcase, funny lines, tips) and kinetic typography helpers.
#pragma once
#include <stdbool.h>
#include "ui/text.h"
#include "render/gfx3d.h"

// kinetic text: centered at cx, letters animate in one by one
enum { KT_RISE, KT_SLIDE, KT_POP, KT_DROP };
void kinetic_text(float cx, float y, const TextStyle* st, const char* s, float age, float stagger, float dur, int mode, float streakX);
float kinetic_width(const TextStyle* st, const char* s);

// boot
void boot_reset(bool skipIntro);
int  boot_update(float dt);              // 1 = player pressed START
void boot_draw_top(int eye, float slider);
void boot_draw_bottom(void);

// loading
void loading_reset(void);
void loading_set(float progress, int stage, int stageCount, bool done);
void loading_update(float dt);
bool loading_showcase_camera(Cam* cam, Env* env);       // false until 3D is available
void loading_draw_showcase(void);                       // dynamic geometry for the 3D model
void loading_draw_background(int eye, float slider);    // 2D backdrop drawn behind the 3D model
void loading_draw_top(int eye, float slider);           // 2D overlay
void loading_draw_bottom(void);
void loading_set_3d_ready(bool ready);
bool loading_3d_ready(void);

// title logo (title menu)
void title_logo_draw(float age, float t, int eye, float slider);
