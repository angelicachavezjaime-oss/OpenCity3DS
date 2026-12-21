// ui2d.h - citro2d helpers: text (system font), panels (9-slice style boxes),
// buttons, bars, stars, and a list widget driven by D-pad + touch.
#pragma once
#include <3ds.h>
#include <citro2d.h>
#include <stdbool.h>

// 0xRRGGBB + alpha -> citro2d color
#define UIC(rgb, a) ((u32)(((rgb) >> 16) & 255) | ((u32)(((rgb) >> 8) & 255) << 8) | ((u32)((rgb) & 255) << 16) | ((u32)(a) << 24))

enum { AL_LEFT = 0, AL_CENTER = 1, AL_RIGHT = 2 };

void  ui_init(void);
void  ui_exit(void);
void  ui_frame_begin(void);             // once per frame: advances the UI clock and fades
float ui_dt(void);                      // seconds since the previous frame
float ui_time(void);                    // UI clock (seconds)
// screen fades: a black veil that eases away (mask: 1 = top, 2 = bottom)
void  ui_fade_kick(int mask, float seconds);
void  ui_fade_draw(int screen, float w, float h);   // screen 0 = top, 1 = bottom; call last
void  ui_prepare(void);                 // C2D_Prepare + painter's order (no depth test)
float ui_text(float x, float y, float scale, u32 color, int align, const char* fmt, ...) __attribute__((format(printf, 6, 7)));
float ui_text_shadow(float x, float y, float scale, u32 color, int align, const char* fmt, ...) __attribute__((format(printf, 6, 7)));
float ui_text_wrap(float x, float y, float w, float scale, u32 color, const char* text);
float ui_text_width(float scale, const char* text);
void  ui_rect(float x, float y, float w, float h, u32 c);
void  ui_grad(float x, float y, float w, float h, u32 top, u32 bottom);
void  ui_panel(float x, float y, float w, float h, u32 fill, u32 border);
bool  ui_button(float x, float y, float w, float h, const char* label, bool hot);
void  ui_bar(float x, float y, float w, float h, float frac, u32 fg, u32 bg);
void  ui_star(float cx, float cy, float r, u32 c);
void  ui_circle(float cx, float cy, float r, u32 c);
void  ui_line(float x0, float y0, float x1, float y1, float thick, u32 c);
void  ui_tri(float x0, float y0, float x1, float y1, float x2, float y2, u32 c);
void  ui_dim(float w, float h, u8 alpha);

// list widget
typedef struct {
    int sel, top, count, visible;
    float x, y, w, rowH;
    float anim;                 // eased selection (the highlight slides between rows)
} UiList;
// call once per frame before the rows: lays out, eases and draws the row backgrounds
void ui_list_setup(UiList* l, int count, float x, float y, float w, float rowH, int visible);
int  ui_list_input(UiList* l);   // returns item index activated (A or tap), -1 otherwise
void ui_list_row(const UiList* l, int i, const char* label, const char* value);
