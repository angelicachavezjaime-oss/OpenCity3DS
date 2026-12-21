// ui2d.c - see ui2d.h
#include "ui/ui2d.h"
#include "engine/input.h"
#include "audio/audio.h"
#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

static C2D_TextBuf s_tb;

void ui_init(void) { s_tb = C2D_TextBufNew(8192); }
void ui_exit(void) { if (s_tb) C2D_TextBufDelete(s_tb); s_tb = NULL; }
void ui_frame_begin(void) { C2D_TextBufClear(s_tb); }

void ui_prepare(void)
{
    C2D_Prepare();
    C3D_DepthTest(false, GPU_ALWAYS, GPU_WRITE_COLOR);
}

static float draw_str(float x, float y, float scale, u32 color, int align, const char* s, float wrapW)
{
    C2D_Text t;
    if (!s || !s[0]) return 0;
    C2D_TextParse(&t, s_tb, s);
    C2D_TextOptimize(&t);
    float w = 0, h = 0;
    C2D_TextGetDimensions(&t, scale, scale, &w, &h);
    u32 flags = C2D_WithColor;
    if (align == AL_CENTER) flags |= C2D_AlignCenter;
    else if (align == AL_RIGHT) flags |= C2D_AlignRight;
    if (wrapW > 0) {
        flags |= C2D_WordWrap;
        C2D_DrawText(&t, flags, x, y, 0.5f, scale, scale, color, wrapW);
    } else C2D_DrawText(&t, flags, x, y, 0.5f, scale, scale, color);
    return w;
}

float ui_text(float x, float y, float scale, u32 color, int align, const char* fmt, ...)
{
    char buf[256];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(buf, sizeof buf, fmt, ap);
    va_end(ap);
    return draw_str(x, y, scale, color, align, buf, 0);
}

float ui_text_shadow(float x, float y, float scale, u32 color, int align, const char* fmt, ...)
{
    char buf[256];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(buf, sizeof buf, fmt, ap);
    va_end(ap);
    draw_str(x + 1.5f, y + 1.5f, scale, UIC(0x000000, 200), align, buf, 0);
    return draw_str(x, y, scale, color, align, buf, 0);
}

float ui_text_wrap(float x, float y, float w, float scale, u32 color, const char* text)
{
    return draw_str(x, y, scale, color, AL_LEFT, text, w);
}

float ui_text_width(float scale, const char* text)
{
    C2D_Text t;
    if (!text || !text[0]) return 0;
    C2D_TextParse(&t, s_tb, text);
    float w = 0, h = 0;
    C2D_TextGetDimensions(&t, scale, scale, &w, &h);
    return w;
}

void ui_rect(float x, float y, float w, float h, u32 c) { C2D_DrawRectSolid(x, y, 0.5f, w, h, c); }
void ui_grad(float x, float y, float w, float h, u32 a, u32 b) { C2D_DrawRectangle(x, y, 0.5f, w, h, a, a, b, b); }
void ui_circle(float cx, float cy, float r, u32 c) { C2D_DrawCircleSolid(cx, cy, 0.5f, r, c); }
void ui_line(float x0, float y0, float x1, float y1, float th, u32 c) { C2D_DrawLine(x0, y0, c, x1, y1, c, th, 0.5f); }
void ui_tri(float x0, float y0, float x1, float y1, float x2, float y2, u32 c) { C2D_DrawTriangle(x0, y0, c, x1, y1, c, x2, y2, c, 0.5f); }
void ui_dim(float w, float h, u8 a) { ui_rect(0, 0, w, h, UIC(0x000000, a)); }

void ui_panel(float x, float y, float w, float h, u32 fill, u32 border)
{
    // "9-slice" look: body + 2px border with notched corners
    ui_rect(x + 2, y, w - 4, 2, border);
    ui_rect(x + 2, y + h - 2, w - 4, 2, border);
    ui_rect(x, y + 2, 2, h - 4, border);
    ui_rect(x + w - 2, y + 2, 2, h - 4, border);
    ui_rect(x + 2, y + 2, w - 4, h - 4, fill);
}

bool ui_button(float x, float y, float w, float h, const char* label, bool hot)
{
    bool pressed = touch_inside((int)x, (int)y, (int)w, (int)h);
    u32 fill = pressed ? UIC(0xFFD040, 255) : hot ? UIC(0x4A5C9A, 255) : UIC(0x2C3354, 235);
    u32 border = hot ? UIC(0xFFD040, 255) : UIC(0x6A78B0, 255);
    ui_panel(x, y, w, h, fill, border);
    float sc = h >= 40 ? 0.55f : 0.48f;
    ui_text(x + w * 0.5f, y + h * 0.5f - 8.0f * (sc / 0.5f), sc, pressed ? UIC(0x1B1430, 255) : UIC(0xF0F0FF, 255), AL_CENTER, "%s", label);
    if (touch_hit((int)x, (int)y, (int)w, (int)h)) { audio_sfx(SFX_SELECT, 0.7f, 0); return true; }
    return false;
}

void ui_bar(float x, float y, float w, float h, float f, u32 fg, u32 bg)
{
    if (f < 0) f = 0;
    if (f > 1) f = 1;
    ui_rect(x - 1, y - 1, w + 2, h + 2, UIC(0x000000, 170));
    ui_rect(x, y, w, h, bg);
    ui_rect(x, y, w * f, h, fg);
}

void ui_star(float cx, float cy, float r, u32 c)
{
    float ri = r * 0.45f;
    float px[10], py[10];
    for (int i = 0; i < 10; i++) {
        float a = -1.5708f + i * 0.6283185f;
        float rr = (i & 1) ? ri : r;
        px[i] = cx + cosf(a) * rr;
        py[i] = cy + sinf(a) * rr;
    }
    for (int i = 0; i < 10; i++) {
        int j = (i + 1) % 10;
        ui_tri(cx, cy, px[i], py[i], px[j], py[j], c);
    }
}

// ------------------------------------------------------------------ list widget
void ui_list_setup(UiList* l, int count, float x, float y, float w, float rowH, int visible)
{
    l->count = count;
    l->x = x; l->y = y; l->w = w; l->rowH = rowH;
    l->visible = visible;
    if (l->sel >= count) l->sel = count - 1;
    if (l->sel < 0) l->sel = 0;
    if (l->top > l->sel) l->top = l->sel;
    if (l->sel >= l->top + visible) l->top = l->sel - visible + 1;
    if (l->top < 0) l->top = 0;
}

int ui_list_input(UiList* l)
{
    if (l->count <= 0) return -1;
    if (in.down & KEY_DUP) { l->sel = (l->sel + l->count - 1) % l->count; audio_sfx(SFX_SELECT, 0.5f, 0); }
    if (in.down & KEY_DDOWN) { l->sel = (l->sel + 1) % l->count; audio_sfx(SFX_SELECT, 0.5f, 0); }
    if (in.down & KEY_A) { audio_sfx(SFX_BLIP, 0.6f, 0); return l->sel; }
    if (in.touchDown) {
        for (int r = 0; r < l->visible && l->top + r < l->count; r++) {
            float ry = l->y + r * l->rowH;
            if (in.tx >= l->x && in.tx < l->x + l->w && in.ty >= ry && in.ty < ry + l->rowH) {
                l->sel = l->top + r;
                audio_sfx(SFX_BLIP, 0.6f, 0);
                return l->sel;
            }
        }
    }
    if (l->top > l->sel) l->top = l->sel;
    if (l->sel >= l->top + l->visible) l->top = l->sel - l->visible + 1;
    return -1;
}

void ui_list_row(const UiList* l, int i, const char* label, const char* value)
{
    int r = i - l->top;
    if (r < 0 || r >= l->visible) return;
    float y = l->y + r * l->rowH;
    bool hot = i == l->sel;
    ui_rect(l->x, y + 1, l->w, l->rowH - 2, hot ? UIC(0x4A5C9A, 255) : UIC(0x232A44, 230));
    if (hot) ui_rect(l->x, y + 1, 3, l->rowH - 2, UIC(0xFFD040, 255));
    float ty = y + l->rowH * 0.5f - 8.0f;
    ui_text(l->x + 8, ty, 0.5f, hot ? UIC(0xFFFFFF, 255) : UIC(0xC8CCE8, 255), AL_LEFT, "%s", label);
    if (value && value[0]) ui_text(l->x + l->w - 8, ty, 0.5f, hot ? UIC(0xFFD040, 255) : UIC(0x9AA0C8, 255), AL_RIGHT, "%s", value);
}
