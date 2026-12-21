// text.c - see text.h
#include "ui/text.h"
#include "ui/font_data.h"
#include "ui/ui2d.h"
#include "engine/input.h"
#include "engine/log.h"
#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define SYS_LINE  30.0f     // system font line height at scale 1.0
#define MAX_LINES 32
#define TAB_PX    4

typedef struct {
    bool ok;
    const FontData* d;
    C3D_Tex tex, glow;
    bool hasGlow;
    Tex3DS_SubTexture* sub;
    s16 ascii[128];
    int qmark, dot;
} FontRt;

static FontRt s_font[FONT_COUNT];
static C2D_TextBuf s_sysBuf;
static int   s_textMode = TM_SOLID;   // glyph path chosen by the start-up self-test
static bool  s_forceSys;              // draw everything with the system font
static GPU_TEXCOLOR s_atlasFmt = GPU_RGBA8;
static int   s_glyphs, s_peak, s_sysPeak, s_fallbacks, s_sysOverflow;
static int   s_sizeOpt = 1;
static float s_clip0 = -1e9f, s_clip1 = 1e9f;

static const char* const kIconNames[] = { "A", "B", "X", "Y", "L", "R", "ZL", "ZR", "START", "SELECT", "DPAD", "CPAD", "CSTICK", "TOUCH" };
#define NUM_ICONS ((int)(sizeof kIconNames / sizeof kIconNames[0]))

// ------------------------------------------------------------------ helpers
static inline float clamp01(float v) { return v < 0 ? 0 : (v > 1 ? 1 : v); }

static inline u32 mul_alpha(u32 c, float a)
{
    u32 al = (u32)((float)(c >> 24) * clamp01(a) + 0.5f);
    return (c & 0x00FFFFFFu) | (al << 24);
}

static inline u32 morton8(u32 x, u32 y)
{
    return (x & 1) | ((y & 1) << 1) | ((x & 2) << 1) | ((y & 2) << 2) | ((x & 4) << 2) | ((y & 4) << 3);
}

// UTF-8 decoder; invalid sequences become '?'
static u32 utf8_next(const char** ps)
{
    const u8* s = (const u8*)*ps;
    u32 c = s[0];
    if (c < 0x80) { *ps += 1; return c; }
    if ((c & 0xE0) == 0xC0 && (s[1] & 0xC0) == 0x80) { *ps += 2; return ((c & 0x1F) << 6) | (s[1] & 0x3F); }
    if ((c & 0xF0) == 0xE0 && (s[1] & 0xC0) == 0x80 && (s[2] & 0xC0) == 0x80) {
        *ps += 3;
        return ((c & 0x0F) << 12) | ((u32)(s[1] & 0x3F) << 6) | (s[2] & 0x3F);
    }
    if ((c & 0xF8) == 0xF0 && (s[1] & 0xC0) == 0x80 && (s[2] & 0xC0) == 0x80 && (s[3] & 0xC0) == 0x80) {
        *ps += 4;
        return ((c & 0x07) << 18) | ((u32)(s[1] & 0x3F) << 12) | ((u32)(s[2] & 0x3F) << 6) | (s[3] & 0x3F);
    }
    *ps += 1;
    return '?';
}

// ------------------------------------------------------------------ font loading
// swizzle a top-down 8-bit coverage image into the PICA layout (8x8 tiles, Morton order
// inside, rows bottom-up) and upload it as RGBA8 (all channels = coverage) or A8
static bool upload_raw(C3D_Tex* t, const u8* lin, int w, int h, GPU_TEXCOLOR fmt)
{
    if (!C3D_TexInit(t, (u16)w, (u16)h, fmt)) return false;
    for (int y = 0; y < h; y++) {
        u32 my = (u32)(h - 1 - y);
        u32 rowBase = (my >> 3) * (u32)(w >> 3) * 64u;
        u32 iy = my & 7;
        const u8* src = lin + (size_t)y * (size_t)w;
        if (fmt == GPU_A8) {
            u8* dst = (u8*)t->data;
            for (int x = 0; x < w; x++) dst[rowBase + ((u32)x >> 3) * 64u + morton8((u32)x & 7, iy)] = src[x];
        } else {
            u32* dst = (u32*)t->data;
            for (int x = 0; x < w; x++) dst[rowBase + ((u32)x >> 3) * 64u + morton8((u32)x & 7, iy)] = (u32)src[x] * 0x01010101u;
        }
    }
    C3D_TexFlush(t);
    C3D_TexSetFilter(t, GPU_LINEAR, GPU_LINEAR);
    C3D_TexSetWrap(t, GPU_CLAMP_TO_EDGE, GPU_CLAMP_TO_EDGE);
    return true;
}

// RLE: c < 128 -> c+1 literal bytes; c >= 128 -> next byte repeated c-125 times
static u8* rle_decode(const u8* rle, u32 len, int w, int h)
{
    u8* lin = (u8*)malloc((size_t)w * (size_t)h);
    if (!lin) return NULL;
    u32 i = 0, o = 0, total = (u32)w * (u32)h;
    while (i < len && o < total) {
        u32 c = rle[i++];
        if (c < 128) {
            u32 n = c + 1;
            if (i + n > len || o + n > total) break;
            memcpy(lin + o, rle + i, n);
            i += n; o += n;
        } else {
            u32 n = c - 125;
            if (i >= len || o + n > total) break;
            memset(lin + o, rle[i++], n);
            o += n;
        }
    }
    if (o != total) { free(lin); return NULL; }
    return lin;
}

static bool upload(C3D_Tex* t, const u8* rle, u32 len, int w, int h)
{
    u8* lin = rle_decode(rle, len, w, h);
    if (!lin) return false;
    bool ok = upload_raw(t, lin, w, h, s_atlasFmt);
    free(lin);
    return ok;
}

static bool load_font(FontRt* f, const FontData* d)
{
    memset(f, 0, sizeof *f);
    f->d = d;
    if (!upload(&f->tex, d->rle, d->rleLen, d->atlasW, d->atlasH)) {
        LOGE("font %s: texture upload failed (linear free %lu KB)", d->id, (unsigned long)(linearSpaceFree() / 1024));
        return false;
    }
    if (d->glowRle) f->hasGlow = upload(&f->glow, d->glowRle, d->glowRleLen, d->atlasW, d->atlasH);
    f->sub = (Tex3DS_SubTexture*)malloc(sizeof(Tex3DS_SubTexture) * d->nGlyphs);
    if (!f->sub) { C3D_TexDelete(&f->tex); if (f->hasGlow) C3D_TexDelete(&f->glow); return false; }
    for (int i = 0; i < 128; i++) f->ascii[i] = -1;
    float W = d->atlasW, H = d->atlasH;
    for (int i = 0; i < d->nGlyphs; i++) {
        const FontGlyph* g = &d->glyphs[i];
        Tex3DS_SubTexture* s = &f->sub[i];
        s->width = g->w;
        s->height = g->h;
        s->left = g->x / W;
        s->right = (g->x + g->w) / W;
        s->top = 1.0f - g->y / H;
        s->bottom = 1.0f - (g->y + g->h) / H;
        if (g->code < 128) f->ascii[g->code] = (s16)i;
    }
    f->qmark = f->ascii['?'] >= 0 ? f->ascii['?'] : 0;
    f->dot = f->ascii['.'] >= 0 ? f->ascii['.'] : f->qmark;
    f->ok = true;
    return true;
}

void text_init(void)
{
    s_sysBuf = C2D_TextBufNew(4096);
    if (!s_sysBuf) LOGE("text: system text buffer allocation failed");
    for (int f = FONT_DISPLAY; f < FONT_COUNT; f++) {
        const FontData* d = &g_fontData[f - FONT_DISPLAY];
        if (load_font(&s_font[f], d))
            LOGI("font %-7s %s %dpx: %d glyphs, %d kern, atlas %dx%d%s", d->id, d->family, d->size, d->nGlyphs, d->nKern,
                 d->atlasW, d->atlasH, s_font[f].hasGlow ? " +glow" : "");
        else {
            s_fallbacks++;
            LOGW("font fallback: %s -> system font", d->id);
        }
    }
    LOGI("text: init done, linear free %lu KB", (unsigned long)(linearSpaceFree() / 1024));
}

void text_exit(void)
{
    text_log_stats();
    for (int f = FONT_DISPLAY; f < FONT_COUNT; f++) {
        FontRt* r = &s_font[f];
        if (!r->ok) continue;
        C3D_TexDelete(&r->tex);
        if (r->hasGlow) C3D_TexDelete(&r->glow);
        free(r->sub);
        r->ok = false;
    }
    if (s_sysBuf) C2D_TextBufDelete(s_sysBuf);
    s_sysBuf = NULL;
}

void text_frame_begin(void)
{
    if (s_glyphs > s_peak) s_peak = s_glyphs;
    if (s_sysBuf) {
        int n = (int)C2D_TextBufGetNumGlyphs(s_sysBuf);
        if (n > s_sysPeak) s_sysPeak = n;
        C2D_TextBufClear(s_sysBuf);
    }
    s_glyphs = 0;
}

void text_log_stats(void)
{
    LOGI("text stats: peak %d glyphs/frame, system buffer peak %d/4096, overflows %d, font fallbacks %d",
         s_peak, s_sysPeak, s_sysOverflow, s_fallbacks);
}

void text_stats(int* glyphs, int* peak, int* sysPeak, int* fallbacks)
{
    if (glyphs) *glyphs = s_glyphs;
    if (peak) *peak = s_peak;
    if (sysPeak) *sysPeak = s_sysPeak;
    if (fallbacks) *fallbacks = s_fallbacks;
}

bool text_font_ok(int f) { return f == FONT_SYSTEM ? s_sysBuf != NULL : (f > 0 && f < FONT_COUNT && s_font[f].ok); }

const char* text_font_name(int f)
{
    if (f <= FONT_SYSTEM || f >= FONT_COUNT) return "System";
    return g_fontData[f - FONT_DISPLAY].family;
}

void text_set_size_option(int opt) { s_sizeOpt = opt < 0 ? 0 : (opt > 2 ? 2 : opt); }
float text_size_mul(void) { static const float k[3] = { 0.9f, 1.0f, 1.15f }; return k[s_sizeOpt]; }

TextStyle text_style(int font, float px, u32 color)
{
    TextStyle s;
    memset(&s, 0, sizeof s);
    s.font = font;
    s.px = px;
    s.color = color;
    s.color2 = color;
    s.shadow = UIC(0x000000, 170);
    s.outline = UIC(0x000000, 220);
    s.glow = UIC(0xFFFFFF, 160);
    s.align = TA_LEFT;
    s.reveal = -1.0f;
    s.alpha = 1.0f;
    s.depth = 0.5f;
    return s;
}

// ------------------------------------------------------------------ glyph access
static int glyph_of(const FontRt* f, u32 cp)
{
    if (cp < 128 && f->ascii[cp] >= 0) return f->ascii[cp];
    if (cp >= 128) {
        int lo = 0, hi = f->d->nGlyphs - 1;
        while (lo <= hi) {
            int mid = (lo + hi) >> 1;
            u16 c = f->d->glyphs[mid].code;
            if (c == cp) return mid;
            if (c < cp) lo = mid + 1; else hi = mid - 1;
        }
        // typographic substitutions for fonts without them
        switch (cp) {
            case 0x2018: case 0x2019: cp = '\''; break;
            case 0x201C: case 0x201D: cp = '"'; break;
            case 0x2013: case 0x2014: cp = '-'; break;
            case 0x2022: cp = '*'; break;
            default: break;
        }
        if (cp < 128 && f->ascii[cp] >= 0) return f->ascii[cp];
    }
    if (cp >= 'a' && cp <= 'z' && f->ascii[cp - 32] >= 0) return f->ascii[cp - 32];
    return f->qmark;
}

static int kern_of(const FontRt* f, u32 a, u32 b)
{
    if (!f->d->nKern || a > 0xFFFF || b > 0xFFFF) return 0;
    int lo = 0, hi = f->d->nKern - 1;
    while (lo <= hi) {
        int mid = (lo + hi) >> 1;
        const FontKern* k = &f->d->kern[mid];
        if (k->a == a && k->b == b) return k->k;
        if (k->a < a || (k->a == a && k->b < b)) lo = mid + 1; else hi = mid - 1;
    }
    return 0;
}

// ------------------------------------------------------------------ tokenizer (plain + rich)
enum { TK_END, TK_CHAR, TK_NL, TK_ICON, TK_COLOR, TK_COLOR_END, TK_WAVE, TK_WAVE_END, TK_SHAKE, TK_SHAKE_END };

typedef struct { int type; u32 cp; u32 color; int icon; } Tok;

static u32 parse_hex(const char* s, int n)
{
    u32 v = 0;
    for (int i = 0; i < n; i++) {
        char c = s[i];
        v <<= 4;
        if (c >= '0' && c <= '9') v |= (u32)(c - '0');
        else if (c >= 'a' && c <= 'f') v |= (u32)(c - 'a' + 10);
        else if (c >= 'A' && c <= 'F') v |= (u32)(c - 'A' + 10);
    }
    return v;
}

static int next_tok(const char** ps, const char* end, bool rich, Tok* t)
{
    const char* s = *ps;
    if (s >= end || !*s) { t->type = TK_END; return TK_END; }
    if (*s == '\n') { *ps = s + 1; t->type = TK_NL; return TK_NL; }
    if (rich && *s == '[') {
        const char* close = memchr(s, ']', (size_t)(end - s) < 20 ? (size_t)(end - s) : 20);
        if (close) {
            int n = (int)(close - s - 1);
            const char* name = s + 1;
            if (n == 13 && strncmp(name, "color=#", 7) == 0) {
                u32 rgb = parse_hex(name + 7, 6);
                t->type = TK_COLOR;
                t->color = UIC(rgb, 255);
                *ps = close + 1;
                return t->type;
            }
            if (n == 6 && strncmp(name, "/color", 6) == 0) { t->type = TK_COLOR_END; *ps = close + 1; return t->type; }
            if (n == 4 && strncmp(name, "wave", 4) == 0) { t->type = TK_WAVE; *ps = close + 1; return t->type; }
            if (n == 5 && strncmp(name, "/wave", 5) == 0) { t->type = TK_WAVE_END; *ps = close + 1; return t->type; }
            if (n == 5 && strncmp(name, "shake", 5) == 0) { t->type = TK_SHAKE; *ps = close + 1; return t->type; }
            if (n == 6 && strncmp(name, "/shake", 6) == 0) { t->type = TK_SHAKE_END; *ps = close + 1; return t->type; }
            for (int i = 0; i < NUM_ICONS; i++) {
                if ((int)strlen(kIconNames[i]) == n && strncmp(name, kIconNames[i], (size_t)n) == 0) {
                    t->type = TK_ICON;
                    t->icon = i;
                    *ps = close + 1;
                    return t->type;
                }
            }
        }
    }
    t->type = TK_CHAR;
    t->cp = utf8_next(ps);
    if (t->cp == '\t') t->cp = ' ';
    return TK_CHAR;
}

static float icon_adv(float px) { return px * 1.08f; }

// ------------------------------------------------------------------ layout
typedef struct { const char* s; const char* e; float w; bool ell; } Line;

static float scale_of(const FontRt* f, const TextStyle* st)
{
    float px = st->px * ((st->flags & TX_NOSCALE) ? 1.0f : text_size_mul());
    return px / (float)f->d->lineH;
}

static float char_adv(const FontRt* f, int gi, float sc, const TextStyle* st, u32 prev, u32 cp)
{
    float a = f->d->glyphs[gi].adv8 * 0.125f * sc + st->spacing;
    if (prev) a += kern_of(f, prev, cp) * sc;
    return a;
}

static int layout(const FontRt* f, const TextStyle* st, float sc, const char* str, Line* lines, int maxLines)
{
    bool rich = (st->flags & TX_RICH) != 0;
    bool wrap = (st->flags & TX_WRAP) && st->maxW > 0;
    float px = f->d->lineH * sc;
    int n = 0;
    const char* end = str + strlen(str);
    const char* p = str;
    const char* lineStart = str;
    const char* lastSpace = NULL;
    float w = 0, wAtSpace = 0;
    u32 prev = 0;
    Tok t;
    while (n < maxLines) {
        const char* before = p;
        int k = next_tok(&p, end, rich, &t);
        if (k == TK_END) {
            lines[n].s = lineStart; lines[n].e = p; lines[n].w = w; lines[n].ell = false;
            n++;
            break;
        }
        if (k == TK_NL) {
            lines[n].s = lineStart; lines[n].e = before; lines[n].w = w; lines[n].ell = false;
            n++;
            lineStart = p; lastSpace = NULL; w = 0; prev = 0;
            continue;
        }
        float a = 0;
        if (k == TK_CHAR) {
            int gi = glyph_of(f, t.cp);
            a = char_adv(f, gi, sc, st, prev, t.cp);
            if (t.cp == ' ') { lastSpace = before; wAtSpace = w; }
            prev = t.cp;
        } else if (k == TK_ICON) {
            a = icon_adv(px) + st->spacing;
            prev = 0;
        } else continue;   // style tags have no width
        if (wrap && w + a > st->maxW && w > 0) {
            if (lastSpace && lastSpace > lineStart) {
                lines[n].s = lineStart; lines[n].e = lastSpace; lines[n].w = wAtSpace; lines[n].ell = false;
                n++;
                p = lastSpace + 1;          // restart right after the space
            } else {
                lines[n].s = lineStart; lines[n].e = before; lines[n].w = w; lines[n].ell = false;
                n++;
                p = before;
            }
            lineStart = p; lastSpace = NULL; w = 0; prev = 0;
            continue;
        }
        w += a;
    }
    // ellipsis truncation (single line)
    if ((st->flags & TX_ELLIPSIS) && st->maxW > 0 && n > 0 && lines[0].w > st->maxW) {
        float ellW = 3.0f * char_adv(f, f->dot, sc, st, 0, '.');
        const char* q = lines[0].s;
        float ww = 0;
        u32 pv = 0;
        while (q < lines[0].e) {
            const char* b = q;
            int k = next_tok(&q, lines[0].e, rich, &t);
            if (k == TK_END) break;
            float a = 0;
            if (k == TK_CHAR) { int gi = glyph_of(f, t.cp); a = char_adv(f, gi, sc, st, pv, t.cp); pv = t.cp; }
            else if (k == TK_ICON) { a = icon_adv(px); pv = 0; }
            if (ww + a + ellW > st->maxW) { q = b; break; }
            ww += a;
        }
        lines[0].e = q;
        lines[0].w = ww + ellW;
        lines[0].ell = true;
        n = 1;
    }
    return n;
}

// ------------------------------------------------------------------ drawing
static void put_glyph(const FontRt* f, int gi, float gx, float gy, float sc, u32 c1, u32 c2, float depth, bool glowTex, float rot)
{
    const FontGlyph* g = &f->d->glyphs[gi];
    if (g->w <= 1 && g->h <= 1) return;
    float x = gx + g->xoff * sc, y = gy + g->yoff * sc;
    float wpx = g->w * sc;
    if (x < s_clip0 - 0.5f || x + wpx > s_clip1 + 0.5f) return;
    C2D_Image img = { glowTex ? (C3D_Tex*)&f->glow : (C3D_Tex*)&f->tex, &f->sub[gi] };
    C2D_ImageTint tint;
    C2D_SetImageTint(&tint, C2D_TopLeft, c1, 1.0f);
    C2D_SetImageTint(&tint, C2D_TopRight, c1, 1.0f);
    C2D_SetImageTint(&tint, C2D_BotLeft, c2, 1.0f);
    C2D_SetImageTint(&tint, C2D_BotRight, c2, 1.0f);
    if (rot != 0.0f) C2D_DrawImageAtRotated(img, x + wpx * 0.5f, y + g->h * sc * 0.5f, depth, rot, &tint, sc, sc);
    else C2D_DrawImageAt(img, x, y, depth, &tint, sc, sc);
    s_glyphs++;
}

static void glyph_all_passes(const FontRt* f, int gi, float gx, float gy, float sc, const TextStyle* st,
                             u32 col, u32 col2, float a, float rot)
{
    float px = f->d->lineH * sc;
    if (st->flags & TX_GLOW) {
        u32 gc = mul_alpha(st->glow, a);
        if (f->hasGlow) put_glyph(f, gi, gx, gy, sc, gc, gc, st->depth, true, rot);
        else {
            u32 soft = mul_alpha(st->glow, a * 0.35f);
            float o = px * 0.06f + 1.0f;
            put_glyph(f, gi, gx - o, gy, sc, soft, soft, st->depth, false, rot);
            put_glyph(f, gi, gx + o, gy, sc, soft, soft, st->depth, false, rot);
            put_glyph(f, gi, gx, gy - o, sc, soft, soft, st->depth, false, rot);
            put_glyph(f, gi, gx, gy + o, sc, soft, soft, st->depth, false, rot);
        }
    }
    if (st->flags & TX_SHADOW) {
        float o = px / 16.0f;
        if (o < 1.0f) o = 1.0f;
        u32 sc2 = mul_alpha(st->shadow, a);
        put_glyph(f, gi, gx + o, gy + o, sc, sc2, sc2, st->depth, false, rot);
    }
    if (st->flags & TX_OUTLINE) {
        float o = px / 22.0f;
        if (o < 1.0f) o = 1.0f;
        u32 oc = mul_alpha(st->outline, a);
        static const float dx[8] = { -1, 0, 1, -1, 1, -1, 0, 1 }, dy[8] = { -1, -1, -1, 0, 0, 1, 1, 1 };
        for (int k = 0; k < 8; k++) put_glyph(f, gi, gx + dx[k] * o, gy + dy[k] * o, sc, oc, oc, st->depth, false, rot);
    }
    put_glyph(f, gi, gx, gy, sc, mul_alpha(col, a), mul_alpha(col2, a), st->depth, false, rot);
}

static float sys_draw(float x, float y, const TextStyle* st, const char* str)
{
    if (!s_sysBuf || !str || !str[0]) return 0;
    C2D_Text t;
    const char* end = C2D_TextParse(&t, s_sysBuf, str);
    if (end && *end) s_sysOverflow++;
    C2D_TextOptimize(&t);
    float sc = st->px * ((st->flags & TX_NOSCALE) ? 1.0f : text_size_mul()) / SYS_LINE;
    float w = 0, h = 0;
    C2D_TextGetDimensions(&t, sc, sc, &w, &h);
    u32 fl = C2D_WithColor;
    if (st->align == TA_CENTER) fl |= C2D_AlignCenter;
    else if (st->align == TA_RIGHT) fl |= C2D_AlignRight;
    bool wrap = (st->flags & TX_WRAP) && st->maxW > 0;
    if (wrap) fl |= C2D_WordWrap;
    if (st->flags & TX_VCENTER) y -= h * 0.5f;
    float a = st->alpha;
    if (st->flags & TX_SHADOW) {
        u32 c = mul_alpha(st->shadow, a);
        if (wrap) C2D_DrawText(&t, fl, x + 1, y + 1, st->depth, sc, sc, c, st->maxW);
        else C2D_DrawText(&t, fl, x + 1, y + 1, st->depth, sc, sc, c);
    }
    if (st->flags & TX_OUTLINE) {
        u32 c = mul_alpha(st->outline, a);
        static const float dx[4] = { -1, 1, 0, 0 }, dy[4] = { 0, 0, -1, 1 };
        for (int k = 0; k < 4; k++) {
            if (wrap) C2D_DrawText(&t, fl, x + dx[k], y + dy[k], st->depth, sc, sc, c, st->maxW);
            else C2D_DrawText(&t, fl, x + dx[k], y + dy[k], st->depth, sc, sc, c);
        }
    }
    u32 c = mul_alpha(st->color, a);
    if (wrap) C2D_DrawText(&t, fl, x, y, st->depth, sc, sc, c, st->maxW);
    else C2D_DrawText(&t, fl, x, y, st->depth, sc, sc, c);
    return w;
}

static void draw_icon_shape(float x, float y, float px, int icon, float alpha);

float text_draw(float x, float y, const TextStyle* st, const char* str)
{
    if (!str || !str[0] || st->alpha <= 0.003f) return 0;
    int fi = st->font;
    if (s_forceSys) return sys_draw(x, y, st, str);
    if (fi <= FONT_SYSTEM || fi >= FONT_COUNT || !s_font[fi].ok) {
        // graceful fallback: try the UI font, then the system font
        if (fi != FONT_UI && fi != FONT_SYSTEM && s_font[FONT_UI].ok) {
            TextStyle s2 = *st;
            s2.font = FONT_UI;
            return text_draw(x, y, &s2, str);
        }
        return sys_draw(x, y, st, str);
    }
    const FontRt* f = &s_font[fi];
    float sc = scale_of(f, st);
    float lh = f->d->lineH * sc + st->lineGap;
    Line lines[MAX_LINES];
    int n = layout(f, st, sc, str, lines, MAX_LINES);
    float total = n * lh - st->lineGap;
    if (st->flags & TX_VCENTER) y -= total * 0.5f;
    bool rich = (st->flags & TX_RICH) != 0;
    u32 colStack[4];
    int colTop = 0;
    u32 col = st->color, col2 = (st->flags & TX_GRADIENT) ? st->color2 : st->color;
    bool wave = (st->flags & TX_WAVE) != 0, shake = (st->flags & TX_SHAKE) != 0;
    int ci = 0;
    float maxW = 0;
    float px = f->d->lineH * sc;
    for (int li = 0; li < n; li++) {
        Line* L = &lines[li];
        if (L->w > maxW) maxW = L->w;
        float lx = x;
        if (st->align == TA_CENTER) lx = x - L->w * 0.5f;
        else if (st->align == TA_RIGHT) lx = x - L->w;
        float ly = y + li * lh;
        const char* p = L->s;
        u32 prev = 0;
        Tok t;
        for (;;) {
            int k = next_tok(&p, L->e, rich, &t);
            if (k == TK_END) break;
            switch (k) {
                case TK_COLOR: if (colTop < 4) colStack[colTop++] = col; col = col2 = t.color; continue;
                case TK_COLOR_END:
                    if (colTop > 0) col = colStack[--colTop]; else col = st->color;
                    col2 = (colTop == 0 && (st->flags & TX_GRADIENT)) ? st->color2 : col;
                    continue;
                case TK_WAVE: wave = true; continue;
                case TK_WAVE_END: wave = (st->flags & TX_WAVE) != 0; continue;
                case TK_SHAKE: shake = true; continue;
                case TK_SHAKE_END: shake = (st->flags & TX_SHAKE) != 0; continue;
                case TK_NL: continue;
                default: break;
            }
            float a = st->alpha;
            if (st->reveal >= 0) {
                if ((float)ci >= st->reveal) goto done;
                a *= clamp01(st->reveal - (float)ci);
            }
            float dx = 0, dy = 0, rot = 0;
            if (wave) dy = sinf(st->t * 7.0f + ci * 0.55f) * px * 0.09f;
            if (shake) {
                float s1 = sinf(st->t * 47.0f + ci * 12.9898f), s2 = sinf(st->t * 53.0f + ci * 78.233f);
                dx = s1 * px * 0.05f; dy += s2 * px * 0.05f; rot = s1 * 0.06f;
            }
            if (k == TK_ICON) {
                draw_icon_shape(lx + dx, ly + dy, px, t.icon, a);
                lx += icon_adv(px) + st->spacing;
                prev = 0;
            } else {
                int gi = glyph_of(f, t.cp);
                lx += prev ? kern_of(f, prev, t.cp) * sc : 0;
                if (t.cp != ' ') glyph_all_passes(f, gi, lx + dx, ly + dy, sc, st, col, col2, a, rot);
                lx += f->d->glyphs[gi].adv8 * 0.125f * sc + st->spacing;
                prev = t.cp;
            }
            ci++;
        }
        if (L->ell) {
            for (int d = 0; d < 3; d++) {
                glyph_all_passes(f, f->dot, lx, ly, sc, st, col, col2, st->alpha, 0);
                lx += f->d->glyphs[f->dot].adv8 * 0.125f * sc + st->spacing;
            }
        }
    }
done:
    return maxW;
}

float text_drawf(float x, float y, const TextStyle* st, const char* fmt, ...)
{
    char buf[512];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(buf, sizeof buf, fmt, ap);
    va_end(ap);
    return text_draw(x, y, st, buf);
}

void text_measure(const TextStyle* st, const char* str, float* w, float* h)
{
    float ow = 0, oh = 0;
    if (str && str[0]) {
        int fi = st->font;
        if (!s_forceSys && fi > FONT_SYSTEM && fi < FONT_COUNT && s_font[fi].ok) {
            const FontRt* f = &s_font[fi];
            float sc = scale_of(f, st);
            Line lines[MAX_LINES];
            int n = layout(f, st, sc, str, lines, MAX_LINES);
            for (int i = 0; i < n; i++) if (lines[i].w > ow) ow = lines[i].w;
            oh = n * (f->d->lineH * sc + st->lineGap) - st->lineGap;
        } else if (s_sysBuf) {
            C2D_Text t;
            C2D_TextParse(&t, s_sysBuf, str);
            float sc = st->px * ((st->flags & TX_NOSCALE) ? 1.0f : text_size_mul()) / SYS_LINE;
            C2D_TextGetDimensions(&t, sc, sc, &ow, &oh);
        }
    }
    if (w) *w = ow;
    if (h) *h = oh;
}

float text_number(float x, float y, const TextStyle* st, const char* prefix, long value, bool thousands)
{
    char buf[40];
    int n = 0;
    if (prefix) while (*prefix && n < 12) buf[n++] = *prefix++;
    if (value < 0) { buf[n++] = '-'; value = -value; }
    char digits[24];
    int d = 0;
    do { digits[d++] = (char)('0' + value % 10); value /= 10; } while (value && d < 20);
    for (int i = d - 1; i >= 0; i--) {
        buf[n++] = digits[i];
        if (thousands && i > 0 && i % 3 == 0) buf[n++] = ',';
    }
    buf[n] = 0;
    TextStyle s = *st;
    s.flags &= ~(u32)(TX_RICH | TX_WRAP);
    return text_draw(x, y, &s, buf);
}

float text_marquee(float x, float y, float w, const TextStyle* st, const char* str, float t)
{
    float tw = 0, th = 0;
    TextStyle s = *st;
    s.flags &= ~(u32)(TX_WRAP | TX_ELLIPSIS | TX_VCENTER);
    s.align = TA_LEFT;
    text_measure(&s, str, &tw, &th);
    if (tw <= w) {
        TextStyle s2 = s;
        s2.align = st->align;
        float ax = st->align == TA_CENTER ? x + w * 0.5f : (st->align == TA_RIGHT ? x + w : x);
        return text_draw(ax, y, &s2, str);
    }
    float gap = 40.0f;
    float off = fmodf(t * 28.0f, tw + gap);
    s_clip0 = x;
    s_clip1 = x + w;
    text_draw(x - off, y, &s, str);
    text_draw(x - off + tw + gap, y, &s, str);
    s_clip0 = -1e9f;
    s_clip1 = 1e9f;
    return w;
}

int text_visible_chars(const char* str, bool rich)
{
    int n = 0;
    if (!str) return 0;
    const char* p = str;
    const char* end = str + strlen(str);
    Tok t;
    for (;;) {
        int k = next_tok(&p, end, rich, &t);
        if (k == TK_END) break;
        if (k == TK_CHAR || k == TK_ICON) n++;
    }
    return n;
}

// ------------------------------------------------------------------ button icons
static void icon_label(float cx, float cy, float px, const char* s, u32 c, float a)
{
    TextStyle st = text_style(FONT_SMALL, px * 0.62f, c);
    st.flags = TX_NOSCALE;
    st.alpha = a;
    st.align = TA_CENTER;
    float w, h;
    text_measure(&st, s, &w, &h);
    text_draw(cx, cy - h * 0.5f, &st, s);
}

static void draw_icon_shape(float x, float y, float px, int icon, float a)
{
    float s = px * 0.92f;
    float cx = x + px * 0.54f, cy = y + px * 0.52f;
    u32 dark = mul_alpha(UIC(0x22242C, 255), a), light = mul_alpha(UIC(0xF4F4F8, 255), a);
    switch (icon) {
        case 0: case 1: case 2: case 3: {
            static const u32 face[4] = { 0xE0383C, 0xE8C020, 0x2E6CE0, 0x2EA84A };
            C2D_DrawCircleSolid(cx, cy + 1, 0.5f, s * 0.5f, mul_alpha(UIC(0x000000, 120), a));
            C2D_DrawCircleSolid(cx, cy, 0.5f, s * 0.5f, mul_alpha(UIC(face[icon], 255), a));
            icon_label(cx, cy, px, kIconNames[icon], UIC(0xFFFFFF, 255), a);
        } break;
        case 4: case 5: case 6: case 7:
            C2D_DrawRectSolid(cx - s * 0.55f, cy - s * 0.4f, 0.5f, s * 1.1f, s * 0.8f, dark);
            C2D_DrawRectSolid(cx - s * 0.55f + 1, cy - s * 0.4f + 1, 0.5f, s * 1.1f - 2, 1, mul_alpha(UIC(0x6A6E7A, 255), a));
            icon_label(cx, cy, px, kIconNames[icon], UIC(0xFFFFFF, 255), a);
            break;
        case 8: case 9:
            C2D_DrawRectSolid(cx - s * 0.62f, cy - s * 0.3f, 0.5f, s * 1.24f, s * 0.6f, dark);
            C2D_DrawCircleSolid(cx - s * 0.62f, cy, 0.5f, s * 0.3f, dark);
            C2D_DrawCircleSolid(cx + s * 0.62f, cy, 0.5f, s * 0.3f, dark);
            icon_label(cx, cy, px * 0.8f, icon == 8 ? "START" : "SEL", UIC(0xFFFFFF, 255), a);
            break;
        case 10:
            C2D_DrawRectSolid(cx - s * 0.16f, cy - s * 0.48f, 0.5f, s * 0.32f, s * 0.96f, dark);
            C2D_DrawRectSolid(cx - s * 0.48f, cy - s * 0.16f, 0.5f, s * 0.96f, s * 0.32f, dark);
            C2D_DrawRectSolid(cx - s * 0.08f, cy - s * 0.08f, 0.5f, s * 0.16f, s * 0.16f, mul_alpha(UIC(0x6A6E7A, 255), a));
            break;
        case 11:
            C2D_DrawCircleSolid(cx, cy, 0.5f, s * 0.5f, dark);
            C2D_DrawCircleSolid(cx, cy, 0.5f, s * 0.3f, mul_alpha(UIC(0xC8CCD8, 255), a));
            break;
        case 12:
            C2D_DrawCircleSolid(cx, cy, 0.5f, s * 0.36f, dark);
            C2D_DrawCircleSolid(cx, cy, 0.5f, s * 0.18f, mul_alpha(UIC(0x9AA0B0, 255), a));
            break;
        default:
            C2D_DrawRectSolid(cx - s * 0.45f, cy - s * 0.35f, 0.5f, s * 0.9f, s * 0.7f, light);
            C2D_DrawRectSolid(cx - s * 0.38f, cy - s * 0.28f, 0.5f, s * 0.76f, s * 0.56f, dark);
            C2D_DrawLine(cx + s * 0.1f, cy + s * 0.05f, light, cx + s * 0.5f, cy + s * 0.5f, light, 2.0f, 0.5f);
            break;
    }
}

void text_icon(float x, float y, float px, const char* name, float alpha)
{
    for (int i = 0; i < NUM_ICONS; i++)
        if (strcmp(name, kIconNames[i]) == 0) { draw_icon_shape(x, y, px, i, alpha); return; }
}

// ------------------------------------------------------------------ text test screen
static int   s_testPage, s_testFont = FONT_DISPLAY;
static float s_stressMs;

void text_test_reset(void) { s_testPage = 0; s_testFont = FONT_DISPLAY; }

bool text_test_update(void)
{
    if (in.down & KEY_B) return false;
    if (in.down & (KEY_R | KEY_DRIGHT)) s_testPage = (s_testPage + 1) % 5;
    if (in.down & (KEY_L | KEY_DLEFT)) s_testPage = (s_testPage + 4) % 5;
    if (in.down & KEY_Y) s_testFont = s_testFont % (FONT_COUNT - 1) + 1;
    return true;
}

static const char* kPageNames[5] = { "Glyph set", "Fonts & sizes", "Effects", "Paragraphs & colors", "3D depth & stress" };

void text_test_draw_top(int eye, float slider, float t)
{
    ui_grad(0, 0, 400, 240, UIC(0x141830, 255), UIC(0x2A1450, 255));
    TextStyle h = text_style(FONT_DISPLAY, 30, UIC(0xFFD060, 255));
    h.flags = TX_SHADOW | TX_NOSCALE;
    text_drawf(8, 2, &h, "TEXT TEST %d/5", s_testPage + 1);
    TextStyle sm = text_style(FONT_SMALL, 13, UIC(0xC8CCE8, 255));
    sm.flags = TX_NOSCALE;
    text_drawf(392, 10, &(TextStyle){ .font = FONT_SMALL, .px = 13, .color = UIC(0xC8CCE8, 255), .color2 = UIC(0xC8CCE8, 255),
               .align = TA_RIGHT, .flags = TX_NOSCALE, .reveal = -1, .alpha = 1, .depth = 0.5f }, "%s", kPageNames[s_testPage]);
    float y = 40;
    switch (s_testPage) {
        case 0: {
            int fi = s_testFont;
            text_drawf(8, y, &sm, "Font: %s (%s)   Y = next font", text_font_name(fi), text_font_ok(fi) ? "loaded" : "FALLBACK");
            y += 18;
            if (!text_font_ok(fi)) break;
            const FontData* d = &g_fontData[fi - FONT_DISPLAY];
            TextStyle gs = text_style(fi, fi == FONT_DISPLAY ? 26 : 17, UIC(0xFFFFFF, 255));
            gs.flags = TX_NOSCALE;
            float x = 8, rowH = gs.px + 2;
            char buf[8];
            for (int i = 0; i < d->nGlyphs; i++) {
                u32 cp = d->glyphs[i].code;
                int k = 0;
                if (cp < 0x80) buf[k++] = (char)cp;
                else if (cp < 0x800) { buf[k++] = (char)(0xC0 | (cp >> 6)); buf[k++] = (char)(0x80 | (cp & 0x3F)); }
                else { buf[k++] = (char)(0xE0 | (cp >> 12)); buf[k++] = (char)(0x80 | ((cp >> 6) & 0x3F)); buf[k++] = (char)(0x80 | (cp & 0x3F)); }
                buf[k] = 0;
                float w = text_draw(x, y, &gs, buf);
                x += (w < 6 ? 6 : w) + 4;
                if (x > 380) { x = 8; y += rowH; }
                if (y > 225) break;
            }
        } break;
        case 1: {
            static const float sizes[3] = { 12, 18, 26 };
            for (int f = FONT_SYSTEM; f < FONT_COUNT; f++) {
                for (int s = 0; s < 3; s++) {
                    TextStyle st = text_style(f, sizes[s] * (f == FONT_DISPLAY ? 1.2f : 1.0f), UIC(0xFFFFFF, 255));
                    st.flags = TX_NOSCALE;
                    text_drawf(8 + s * 128, y, &st, "%s %.0f", f == FONT_SYSTEM ? "System" : g_fontData[f - 1].id, st.px);
                }
                y += 36;
            }
        } break;
        case 2: {
            TextStyle e = text_style(FONT_DISPLAY, 34, UIC(0xFFFFFF, 255));
            e.flags = TX_NOSCALE | TX_SHADOW; text_draw(8, y, &e, "SHADOW");
            e.flags = TX_NOSCALE | TX_OUTLINE; e.outline = UIC(0xC03050, 255); text_draw(140, y, &e, "OUTLINE");
            e.flags = TX_NOSCALE | TX_GRADIENT; e.color = UIC(0xFFF0A0, 255); e.color2 = UIC(0xFF6020, 255); text_draw(280, y, &e, "GRADIENT");
            y += 44;
            e = text_style(FONT_DISPLAY, 34, UIC(0xFFFFFF, 255));
            e.flags = TX_NOSCALE | TX_GLOW; e.glow = UIC(0xFF60C0, 220); text_draw(8, y, &e, "GLOW");
            e.flags = TX_NOSCALE | TX_WAVE; e.t = t; text_draw(110, y, &e, "WAVE");
            e.flags = TX_NOSCALE | TX_SHAKE; e.t = t; e.color = UIC(0xFF6060, 255); text_draw(220, y, &e, "SHAKE!");
            y += 44;
            TextStyle tw = text_style(FONT_UI, 17, UIC(0xFFFFFF, 255));
            tw.flags = TX_NOSCALE;
            tw.reveal = fmodf(t * 22.0f, 60.0f);
            text_draw(8, y, &tw, "Typewriter reveal: every letter fades in one by one...");
            y += 22;
            TextStyle rich = text_style(FONT_UI, 17, UIC(0xFFFFFF, 255));
            rich.flags = TX_NOSCALE | TX_RICH | TX_SHADOW;
            rich.t = t;
            text_draw(8, y, &rich, "Press [A] to enter, hold [B] to sprint, [color=#FFCC00]gold[/color], [wave]wavy[/wave], [shake]angry[/shake] [L][R][DPAD][CPAD][TOUCH][START]");
            y += 24;
            TextStyle mq = text_style(FONT_UI, 17, UIC(0x80E0FF, 255));
            mq.flags = TX_NOSCALE;
            text_marquee(8, y, 180, &mq, "MISSION 10: Harbor Lights - take down Corvina and take back the harbor", t);
            TextStyle el = text_style(FONT_UI, 17, UIC(0xFFB0B0, 255));
            el.flags = TX_NOSCALE | TX_ELLIPSIS;
            el.maxW = 180;
            text_draw(204, y, &el, "This sentence is far too long to fit in the box");
        } break;
        case 3: {
            const char* para = "Port Vesper never sleeps. The gulls argue on the pier, the neon over the Lucky Lobster hums, "
                               "and somewhere a courier named Sam is late again. Word wrap, alignment and line spacing are all "
                               "handled by the text engine.";
            ui_rect(4, y, 190, 190, UIC(0x101420, 255));
            ui_rect(206, y, 190, 190, UIC(0xF2EEE0, 255));
            TextStyle d = text_style(FONT_UI, 15, UIC(0xF0F0FF, 255));
            d.flags = TX_WRAP | TX_NOSCALE;
            d.maxW = 180;
            text_draw(9, y + 4, &d, para);
            d.color = d.color2 = UIC(0x202020, 255);
            d.align = TA_RIGHT;
            text_draw(391, y + 4, &d, para);
        } break;
        default: {
            float es = eye ? 1.0f : -1.0f;
            for (int i = 0; i < 4; i++) {
                float depth = (i - 1.5f) * 2.0f;
                TextStyle st = text_style(FONT_DISPLAY, 30, UIC(i == 0 ? 0xFF6060 : i == 1 ? 0xFFD060 : i == 2 ? 0x60FF90 : 0x60A0FF, 255));
                st.flags = TX_NOSCALE | TX_SHADOW;
                text_drawf(20 + i * 6 + es * depth * slider * 3.0f, y + i * 30, &st, "DEPTH %+.0f", -depth);
            }
            TextStyle sm2 = text_style(FONT_SMALL, 12, UIC(0xFFFFFF, 255));
            sm2.flags = TX_NOSCALE;
            u64 t0 = svcGetSystemTick();
            for (int i = 0; i < 500; i++) {
                char c[2] = { (char)('A' + i % 26), 0 };
                text_draw(220 + (i % 25) * 7, 40 + (i / 25) * 9, &sm2, c);
            }
            s_stressMs = (svcGetSystemTick() - t0) / (float)SYSCLOCK_ARM11 * 1000.0f;
            text_drawf(220, 222, &sm, "500 glyphs: %.2f ms CPU", s_stressMs);
        } break;
    }
    for (int f = FONT_DISPLAY; f < FONT_COUNT; f++)
        if (!text_font_ok(f)) {
            TextStyle err = text_style(FONT_SYSTEM, 14, UIC(0xFF5050, 255));
            text_drawf(8, 226, &err, "Font %s failed to load - using system font fallback", g_fontData[f - 1].id);
            break;
        }
}

void text_test_draw_bottom(float t)
{
    (void)t;
    ui_rect(0, 0, 320, 240, UIC(0x0E1226, 255));
    TextStyle st = text_style(FONT_UI, 17, UIC(0xFFFFFF, 255));
    st.flags = TX_NOSCALE | TX_RICH;
    text_draw(160, 10, &(TextStyle){ .font = FONT_DISPLAY, .px = 30, .color = UIC(0xFFD060, 255), .color2 = UIC(0xFFD060, 255),
              .align = TA_CENTER, .flags = TX_NOSCALE | TX_SHADOW, .shadow = UIC(0, 170), .reveal = -1, .alpha = 1, .depth = 0.5f }, "TEXT LAB");
    int g, peak, sysPeak, fb;
    text_stats(&g, &peak, &sysPeak, &fb);
    text_drawf(10, 56, &st, "Glyphs last frame: %d  (peak %d)", g, peak);
    text_drawf(10, 78, &st, "System buffer peak: %d / 4096", sysPeak);
    text_drawf(10, 100, &st, "Font fallbacks: %d", fb);
    text_drawf(10, 122, &st, "Linear free: %lu KB", (unsigned long)(linearSpaceFree() / 1024));
    for (int f = FONT_DISPLAY; f < FONT_COUNT; f++)
        text_drawf(10, 144 + (f - 1) * 16, &(TextStyle){ .font = FONT_SMALL, .px = 13, .color = text_font_ok(f) ? UIC(0x80FF90, 255) : UIC(0xFF6060, 255),
                   .color2 = text_font_ok(f) ? UIC(0x80FF90, 255) : UIC(0xFF6060, 255), .flags = TX_NOSCALE, .reveal = -1, .alpha = 1, .depth = 0.5f },
                   "%-8s %s", g_fontData[f - 1].id, text_font_ok(f) ? "OK" : "FALLBACK");
    text_draw(10, 212, &st, "[L][R] page   [Y] font   [B] back");
}

// ------------------------------------------------------------------ hardware self-test
// Glyphs can be drawn four ways. Each way draws a "W" into its own small off-screen
// texture; the pixels are copied back and counted, and the first way that really
// produced visible pixels is used. It runs once at start-up and once more right after
// the first 3D frame (where the GPU state matches gameplay). Results go to the log.
enum { PR_RECT, PR_SOLID, PR_MULT, PR_A8, PR_SYS, PR_565, PR_RAW, PR_COUNT };
static const char* const kModeName[TM_COUNT] = { "rgba8 solid tint", "rgba8 multiply tint", "a8 solid tint", "system font" };
#define PROBE_SZ    64
#define PROBE_BYTES (PROBE_SZ * PROBE_SZ * 4)

static C3D_Tex s_diagA8, s_diagChk;     // UI atlas as A8, and a runtime checkerboard
static bool s_diagInit, s_diagA8ok, s_diagChkOk;
static C3D_Tex s_probeTex[PR_COUNT];
static C3D_Tex s_white565, s_whiteRaw;  // plain color textures, drawn the way the map draws its tiles
static bool s_white565ok, s_whiteRawOk;
static bool s_tex565ok, s_texRawOk;     // latest probe verdicts for map textures
static C3D_RenderTarget* s_probeRt[PR_COUNT];
static u8*  s_probeBuf;
static bool s_probeReady;               // targets allocated (only ever created/freed between frames)
static bool s_probeDrawn;
static int  s_probeStage;               // 0 start-up pending, 1 after-3D pending, 2 done
static bool s_noPath;                   // no glyph path worked: show the diagnostic strip

int text_mode(void) { return s_textMode; }
bool text_probe_tex_ok(int fmt) { return fmt == GPU_RGB565 ? s_tex565ok : (fmt == GPU_RGBA8 ? s_texRawOk : false); }
const char* text_mode_name(int m) { return (m >= 0 && m < TM_COUNT) ? kModeName[m] : "?"; }
int text_tint_mode(void) { return s_textMode == TM_MULT ? C2D_TintMult : C2D_TintSolid; }
bool text_probe_wanted(void) { return s_probeStage == 1; }

static void diag_init(void)
{
    if (s_diagInit) return;
    s_diagInit = true;
    const FontData* d = &g_fontData[FONT_UI - FONT_DISPLAY];
    u8* lin = rle_decode(d->rle, d->rleLen, d->atlasW, d->atlasH);
    if (lin) { s_diagA8ok = upload_raw(&s_diagA8, lin, d->atlasW, d->atlasH, GPU_A8); free(lin); }
    static u8 chk[16 * 64];
    for (int y = 0; y < 16; y++)
        for (int x = 0; x < 64; x++) chk[y * 64 + x] = (((x >> 2) ^ (y >> 2)) & 1) ? 255 : 0;
    s_diagChkOk = upload_raw(&s_diagChk, chk, 64, 16, GPU_RGBA8);
}

static void probe_free(void)
{
    if (s_white565ok) { C3D_TexDelete(&s_white565); s_white565ok = false; }
    if (s_whiteRawOk) { C3D_TexDelete(&s_whiteRaw); s_whiteRawOk = false; }
    for (int i = 0; i < PR_COUNT; i++) {
        if (s_probeRt[i]) { C3D_RenderTargetDelete(s_probeRt[i]); s_probeRt[i] = NULL; }
        if (s_probeTex[i].data) { C3D_TexDelete(&s_probeTex[i]); memset(&s_probeTex[i], 0, sizeof s_probeTex[i]); }
    }
    if (s_probeBuf) { linearFree(s_probeBuf); s_probeBuf = NULL; }
}

static bool probe_alloc(void)
{
    s_probeBuf = (u8*)linearAlloc(PROBE_BYTES);
    if (!s_probeBuf) return false;
    if (C3D_TexInit(&s_white565, 8, 8, GPU_RGB565)) {
        memset(s_white565.data, 0xFF, 8 * 8 * 2);
        C3D_TexFlush(&s_white565);
        s_white565ok = true;
    }
    if (C3D_TexInit(&s_whiteRaw, 8, 8, GPU_RGBA8)) {
        memset(s_whiteRaw.data, 0xFF, 8 * 8 * 4);
        C3D_TexFlush(&s_whiteRaw);
        s_whiteRawOk = true;
    }
    for (int i = 0; i < PR_COUNT; i++) {
        // render targets must live in VRAM; a depth buffer keeps citro2d's clear well-formed
        if (!C3D_TexInitVRAM(&s_probeTex[i], PROBE_SZ, PROBE_SZ, GPU_RGBA8)) return false;
        s_probeRt[i] = C3D_RenderTargetCreateFromTex(&s_probeTex[i], GPU_TEXFACE_2D, 0, GPU_RB_DEPTH24_STENCIL8);
        if (!s_probeRt[i]) return false;
    }
    return true;
}

// outside any frame (citro3d must not create or delete render targets mid-frame)
void text_probe_prepare(void)
{
    if (s_probeReady || s_probeStage > 1) return;
    diag_init();
    if (probe_alloc()) { s_probeReady = true; return; }
    probe_free();
    s_probeStage = 2;
    LOGW("text probe: no memory for the test targets; keeping %s", kModeName[s_textMode]);
}

static void probe_glyph(C3D_Tex* tex, const FontRt* f, int gi)
{
    C2D_Image img = { tex, &f->sub[gi] };
    C2D_ImageTint t;
    C2D_PlainImageTint(&t, UIC(0xFFFFFF, 255), 1.0f);
    C2D_DrawImageAt(img, 6, 6, 0.5f, &t, 3.0f, 3.0f);
}

// inside C3D_FrameBegin/End, after ui_prepare(); leaves no 2D scene bound
void text_probe_draw(void)
{
    if (!s_probeReady || s_probeStage > 1 || s_probeDrawn) return;
    const FontRt* f = &s_font[FONT_UI];
    int gi = f->ok ? glyph_of(f, 'W') : -1;
    for (int i = 0; i < PR_COUNT; i++) {
        C2D_TargetClear(s_probeRt[i], 0);
        C2D_SceneBegin(s_probeRt[i]);
        switch (i) {
            case PR_RECT: C2D_DrawRectSolid(8, 8, 0.5f, 40, 40, UIC(0xFFFFFF, 255)); break;
            case PR_SOLID:
                if (gi >= 0) { C2D_SetTintMode(C2D_TintSolid); probe_glyph((C3D_Tex*)&f->tex, f, gi); }
                break;
            case PR_MULT:
                if (gi >= 0) { C2D_SetTintMode(C2D_TintMult); probe_glyph((C3D_Tex*)&f->tex, f, gi); }
                break;
            case PR_A8:
                if (gi >= 0 && s_diagA8ok) { C2D_SetTintMode(C2D_TintSolid); probe_glyph(&s_diagA8, f, gi); }
                break;
            case PR_SYS: {
                TextStyle st = text_style(FONT_SYSTEM, 40, UIC(0xFFFFFF, 255));
                st.flags = TX_NOSCALE;
                sys_draw(6, 2, &st, "W");
            } break;
            case PR_565: case PR_RAW: {
                C3D_Tex* t = i == PR_565 ? (s_white565ok ? &s_white565 : NULL) : (s_whiteRawOk ? &s_whiteRaw : NULL);
                if (!t) break;
                static const Tex3DS_SubTexture full = { 8, 8, 0.0f, 1.0f, 1.0f, 0.0f };
                C2D_Image img = { t, &full };
                C2D_ImageTint tint;
                C2D_PlainImageTint(&tint, UIC(0xFFFFFF, 255), 0.0f);     // texture color, untinted
                C2D_SetTintMode((C2D_TintMode)text_tint_mode());
                C2D_DrawImageAt(img, 8, 8, 0.5f, &tint, 5.0f, 5.0f);
            } break;
        }
        C2D_Flush();
    }
    C2D_SetTintMode((C2D_TintMode)text_tint_mode());
    s_probeDrawn = true;
}

static int probe_count(int i)
{
    C3D_SyncTextureCopy((u32*)s_probeTex[i].data, 0, (u32*)s_probeBuf, 0, PROBE_BYTES, 8);
    GSPGPU_InvalidateDataCache(s_probeBuf, PROBE_BYTES);
    int n = 0;
    for (int p = 0; p < PROBE_SZ * PROBE_SZ; p++) {
        const u8* px = s_probeBuf + p * 4;
        if ((int)px[0] + px[1] + px[2] + px[3] > 200) n++;
    }
    return n;
}

// re-upload every atlas in another texture format
static void atlases_reupload(GPU_TEXCOLOR fmt)
{
    s_atlasFmt = fmt;
    for (int fi = FONT_DISPLAY; fi < FONT_COUNT; fi++) {
        FontRt* r = &s_font[fi];
        if (!r->ok) continue;
        const FontData* d = r->d;
        C3D_TexDelete(&r->tex);
        if (r->hasGlow) C3D_TexDelete(&r->glow);
        r->hasGlow = false;
        if (!upload(&r->tex, d->rle, d->rleLen, d->atlasW, d->atlasH)) {
            r->ok = false;
            s_fallbacks++;
            LOGW("font %s: re-upload failed, using the system font", d->id);
            continue;
        }
        if (d->glowRle) r->hasGlow = upload(&r->glow, d->glowRle, d->glowRleLen, d->atlasW, d->atlasH);
    }
}

static void apply_mode(int mode)
{
    if (mode == TM_A8 && s_atlasFmt != GPU_A8) atlases_reupload(GPU_A8);
    s_forceSys = mode == TM_SYSTEM;
    if (mode != s_textMode) LOGI("text: glyph path %s -> %s", kModeName[s_textMode], kModeName[mode]);
    s_textMode = mode;
}

// after C3D_FrameEnd of the frame that called text_probe_draw()
void text_probe_collect(void)
{
    if (!s_probeDrawn) return;
    s_probeDrawn = false;
    int r[PR_COUNT];
    for (int i = 0; i < PR_COUNT; i++) r[i] = probe_count(i);
    const char* when = s_probeStage == 0 ? "start-up" : "after 3D";
    LOGI("text probe (%s): rect %d, %s solid %d, multiply %d, a8 %d, system %d, map565 %d, mapRGBA %d", when, r[PR_RECT],
         s_atlasFmt == GPU_A8 ? "a8" : "rgba8", r[PR_SOLID], r[PR_MULT], r[PR_A8], r[PR_SYS], r[PR_565], r[PR_RAW]);
    if (r[PR_RECT] >= 400) { s_tex565ok = r[PR_565] > 400; s_texRawOk = r[PR_RAW] > 400; }
    const int need = 40;
    int mode = -1;
    if (r[PR_RECT] < 400) LOGW("text probe: the test drawing itself failed; keeping %s", kModeName[s_textMode]);
    else if (r[PR_SOLID] > need) mode = s_atlasFmt == GPU_A8 ? TM_A8 : TM_SOLID;
    else if (r[PR_MULT] > need) mode = TM_MULT;
    else if (r[PR_A8] > need) mode = TM_A8;
    else if (r[PR_SYS] > need) mode = TM_SYSTEM;
    else LOGW("text probe: no glyph path produced pixels");
    s_noPath = r[PR_RECT] >= 400 && mode < 0;
    if (mode >= 0) apply_mode(mode);
    s_probeStage++;
    if (s_probeStage >= 2) { probe_free(); s_probeReady = false; }
    if (s_probeStage >= 2 && s_forceSys) {
        // the bitmap atlases will never be used: give their memory back
        for (int fi = FONT_DISPLAY; fi < FONT_COUNT; fi++) {
            FontRt* f = &s_font[fi];
            if (!f->ok) continue;
            C3D_TexDelete(&f->tex);
            if (f->hasGlow) C3D_TexDelete(&f->glow);
            f->hasGlow = false;
            free(f->sub);
            f->sub = NULL;
            f->ok = false;
        }
    }
}

// Six rows on the bottom screen, each marked by 1..6 white squares, each drawing the same
// letters through a different path. Shown only when the self-test found no working path,
// or while L + R + Y are held.
void text_diag_draw(void)
{
    if (!s_noPath && !((in.held & KEY_L) && (in.held & KEY_R) && (in.held & KEY_Y))) return;
    diag_init();
    const u32 white = UIC(0xFFFFFF, 255);
    C2D_DrawRectSolid(0, 128, 0.5f, 320, 112, UIC(0x400000, 255));
    for (int r = 0; r < 6; r++) {
        float y = 132 + r * 18;
        for (int k = 0; k <= r; k++) C2D_DrawRectSolid(4 + k * 6, y + 5, 0.5f, 4, 4, white);
    }
    const FontRt* f = &s_font[FONT_UI];
    Tex3DS_SubTexture crop = { 160, 16, 0.0f, 1.0f - 48.0f / 256.0f, 160.0f / 256.0f, 1.0f - 64.0f / 256.0f };
    if (f->ok) {
        C2D_Image img = { (C3D_Tex*)&f->tex, &crop };
        C2D_DrawImageAt(img, 48, 132, 0.5f, NULL, 1.0f, 1.0f);                // 1: raw texture, no tint
        C2D_ImageTint t;
        C2D_PlainImageTint(&t, white, 1.0f);
        C2D_SetTintMode(C2D_TintSolid);
        C2D_DrawImageAt(img, 48, 150, 0.5f, &t, 1.0f, 1.0f);                  // 2: solid white tint
        C2D_SetTintMode(C2D_TintMult);
        C2D_DrawImageAt(img, 48, 168, 0.5f, &t, 1.0f, 1.0f);                  // 3: multiply tint
        C2D_SetTintMode((C2D_TintMode)text_tint_mode());
    }
    TextStyle st = text_style(FONT_UI, 14, white);
    st.flags = TX_NOSCALE;
    text_draw(48, 186, &st, "ABCabc123 engine");                              // 4: text engine
    st.font = FONT_SYSTEM;
    sys_draw(48, 204, &st, "ABCabc123 system");                               // 5: system font
    if (s_diagChkOk) {
        Tex3DS_SubTexture full = { 64, 16, 0.0f, 1.0f, 1.0f, 0.0f };
        C2D_Image ci = { &s_diagChk, &full };
        C2D_DrawImageAt(ci, 48, 222, 0.5f, NULL, 1.0f, 1.0f);                 // 6: runtime checkerboard
    }
    if (s_diagA8ok) {
        C2D_Image ai = { &s_diagA8, &crop };
        C2D_ImageTint t;
        C2D_PlainImageTint(&t, white, 1.0f);
        C2D_SetTintMode(C2D_TintSolid);
        C2D_DrawImageAt(ai, 150, 222, 0.5f, &t, 1.0f, 1.0f);                  // 6b: A8 copy, white tint
        C2D_SetTintMode((C2D_TintMode)text_tint_mode());
    }
}
