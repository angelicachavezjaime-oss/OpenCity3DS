// text.h - the text renderer. See docs/TEXT_SYSTEM.md for usage examples.
//
// Fonts: four anti-aliased bitmap fonts generated from SIL OFL fonts
// (tools/gen_fonts.py) plus the 3DS system font as a guaranteed fallback.
// Glyphs are drawn as citro2d images, so every character can carry its own
// color gradient, offset, rotation and alpha (wave, shake, typewriter, glow).
//
// All colors are citro2d colors (use UIC(0xRRGGBB, alpha) from ui2d.h).
// Coordinates: (x, y) is the top-left of the first line box unless TX_VCENTER.
#pragma once
#include <3ds.h>
#include <citro2d.h>
#include <stdbool.h>

enum { FONT_SYSTEM, FONT_DISPLAY, FONT_UI, FONT_SMALL, FONT_HUD, FONT_COUNT };
enum { TA_LEFT = 0, TA_CENTER = 1, TA_RIGHT = 2 };

enum {
    TX_SHADOW   = 1 << 0,   // soft drop shadow (shadow color)
    TX_OUTLINE  = 1 << 1,   // 8-direction outline (outline color)
    TX_GRADIENT = 1 << 2,   // vertical gradient color -> color2
    TX_GLOW     = 1 << 3,   // blurred halo (display font has a real glow atlas)
    TX_WRAP     = 1 << 4,   // word-wrap at maxW
    TX_VCENTER  = 1 << 5,   // y is the vertical center of the whole block
    TX_ELLIPSIS = 1 << 6,   // single line, cut with "..." at maxW
    TX_RICH     = 1 << 7,   // parse [color=#RRGGBB] [/color] [wave] [shake] and [A] [B] ... icons
    TX_WAVE     = 1 << 8,   // every glyph bobs on a sine wave
    TX_SHAKE    = 1 << 9,   // every glyph jitters
    TX_NOSCALE  = 1 << 10,  // ignore the Small/Normal/Large text-size option
};

typedef struct {
    int   font;
    float px;          // line height in pixels
    u32   color;       // main color (top color when TX_GRADIENT)
    u32   color2;      // gradient bottom color
    u32   shadow;
    u32   outline;
    u32   glow;
    int   align;       // TA_*
    u32   flags;       // TX_*
    float maxW;        // wrap / ellipsis / marquee width (0 = none)
    float spacing;     // extra pixels between letters
    float lineGap;     // extra pixels between lines
    float reveal;      // typewriter: characters shown (fractional fades the last one), < 0 = all
    float t;           // animation clock for wave / shake
    float alpha;       // 0..1 multiplies all colors
    float depth;
} TextStyle;

void  text_init(void);
void  text_exit(void);
void  text_frame_begin(void);
void  text_log_stats(void);

TextStyle text_style(int font, float px, u32 color);
float text_draw(float x, float y, const TextStyle* st, const char* str);
float text_drawf(float x, float y, const TextStyle* st, const char* fmt, ...) __attribute__((format(printf, 4, 5)));
void  text_measure(const TextStyle* st, const char* str, float* w, float* h);
float text_number(float x, float y, const TextStyle* st, const char* prefix, long value, bool thousands);
float text_marquee(float x, float y, float w, const TextStyle* st, const char* str, float t);
int   text_visible_chars(const char* str, bool rich);
void  text_icon(float x, float y, float px, const char* name, float alpha);

bool  text_font_ok(int font);
const char* text_font_name(int font);
void  text_set_size_option(int opt);   // 0 small, 1 normal, 2 large
float text_size_mul(void);
void  text_stats(int* glyphs, int* peak, int* sysPeak, int* fallbacks);
// Start-up self-test: picks the glyph drawing path that really shows pixels on this console.
enum { TM_SOLID, TM_MULT, TM_A8, TM_SYSTEM, TM_COUNT };
int   text_mode(void);
const char* text_mode_name(int mode);
int   text_tint_mode(void);            // C2D_TintMode the 2D layer should use
void  text_probe_prepare(void);        // outside frames: allocates the test targets
void  text_probe_draw(void);           // inside a frame, after ui_prepare()
void  text_probe_collect(void);        // after C3D_FrameEnd() of that frame
bool  text_probe_wanted(void);         // true until the after-3D probe has run
bool  text_probe_tex_ok(int gpuTexColor); // a plain GPU_RGB565 / GPU_RGBA8 texture really draws (map tiles)
void  text_diag_draw(void);            // diagnostic strip (only when no path works, or L+R+Y)

// debug text test screen
void  text_test_reset(void);
bool  text_test_update(void);          // false when the user exits (B)
void  text_test_draw_top(int eye, float slider, float t);
void  text_test_draw_bottom(float t);
