// screens.h - loading screen, title menu, character creator, credits.
#pragma once
#include <3ds.h>
#include <stdbool.h>

// loading
void loading_draw_top(int eye, float slider, float progress, float t);
void loading_draw_bottom(float progress, const char* step, float t, bool done);

// title
enum { TITLE_NONE, TITLE_CONTINUE, TITLE_NEW, TITLE_OPTIONS, TITLE_CREDITS };
int  title_update(bool hasSave);
void title_draw_top(float t);
void title_draw_bottom(bool hasSave, float t);

// character creator
typedef struct { char name[20]; u32 jacket, pants, skin, hair; int difficulty; } CreatorResult;
void creator_reset(void);
int  creator_update(void);         // 1 start, -1 back, 0 nothing
void creator_draw_bottom(void);
void creator_draw_top(void);
const CreatorResult* creator_result(void);

// credits
void credits_reset(bool ending);
bool credits_update(float dt);     // true when finished
void credits_draw_top(float t);
void credits_draw_bottom(float t);
