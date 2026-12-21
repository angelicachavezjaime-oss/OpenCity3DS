// placemenu.c - see placemenu.h
#include "ui/placemenu.h"
#include "ui/mapview.h"
#include "ui/ui2d.h"
#include "ui/text.h"
#include "ui/hud.h"
#include "world/places.h"
#include "engine/input.h"
#include "audio/audio.h"
#include "game.h"
#include <stdio.h>
#include <string.h>

#define C_BG   UIC(0x141830, 255)
#define C_TEXT UIC(0xF0F0FF, 255)
#define C_DIM  UIC(0x9AA0C8, 255)
#define C_GOLD UIC(0xFFD040, 255)

enum { AR_OFF, AR_WAIT, AR_GO, AR_RESULT };

static int    s_place = -1;
static UiList s_list;
static char   s_msg[110];
static float  s_msgT;
static bool   s_wantMap;
// Quick Draw
static int    s_ar;
static float  s_arT, s_arDelay;
static u64    s_goTick;
static int    s_arMs, s_arWin;
static Rng    s_rng = { 0x51C4A11u };

const char* placemenu_title(void)
{
    const Place* p = place_get(s_place);
    return p ? p->name : "";
}

bool placemenu_wants_map(void) { bool r = s_wantMap; s_wantMap = false; return r; }

void placemenu_open(int place)
{
    s_place = place;
    memset(&s_list, 0, sizeof s_list);
    s_msg[0] = 0;
    s_msgT = 0;
    s_ar = AR_OFF;
    s_wantMap = false;
    const Place* p = place_get(place);
    if (p && !place_open_now(p)) {
        char h[24];
        place_hours_text(p, h, sizeof h);
        snprintf(s_msg, sizeof s_msg, "Closed right now. Hours: %s.", h);
        s_msgT = 4.0f;
    }
}

static void arcade_start(void)
{
    s_ar = AR_WAIT;
    s_arT = 0;
    s_arDelay = rng_range(&s_rng, 1.4f, 3.8f);
}

static bool arcade_update(float dt)
{
    s_arT += dt;
    switch (s_ar) {
        case AR_WAIT:
            if (in.down & KEY_A) {
                s_ar = AR_RESULT; s_arMs = -1; s_arWin = 0; s_arT = 0;
                audio_sfx(SFX_FAIL, 0.6f, 0);
            } else if (s_arT >= s_arDelay) {
                s_ar = AR_GO;
                s_goTick = svcGetSystemTick();
                audio_sfx(SFX_BLIP, 1.0f, 0);
            }
            break;
        case AR_GO:
            if (in.down & KEY_A) {
                s_arMs = (int)((svcGetSystemTick() - s_goTick) / (float)SYSCLOCK_ARM11 * 1000.0f);
                s_arWin = s_arMs < 220 ? 25 : (s_arMs < 300 ? 12 : (s_arMs < 400 ? 6 : 0));
                if (s_arWin) { game_add_cash(s_arWin, true); audio_sfx(SFX_COIN, 1.0f, 0); }
                else audio_sfx(SFX_SELECT, 0.6f, 0);
                s_ar = AR_RESULT;
                s_arT = 0;
            } else if (s_arT > 2.5f) {
                s_ar = AR_RESULT; s_arMs = 9999; s_arWin = 0; s_arT = 0;
            }
            break;
        case AR_RESULT:
            if (s_arT < 0.4f) break;
            if (in.down & KEY_A) {
                if (g.pl.cash < 5) { snprintf(s_msg, sizeof s_msg, "Not enough cash for another round."); s_msgT = 3.0f; s_ar = AR_OFF; break; }
                game_add_cash(-5, true);
                arcade_start();
            } else if (in.down & KEY_B) s_ar = AR_OFF;
            break;
    }
    return true;
}

bool placemenu_update(float dt)
{
    if (s_msgT > 0) s_msgT -= dt;
    if (s_ar != AR_OFF) return arcade_update(dt);
    if (in.down & KEY_B) return false;
    int n = place_service_count(s_place);
    s_list.count = n + 1;
    int a = ui_list_input(&s_list);
    if (a < 0) return true;
    if (a == n) return false;                       // "Leave"
    Service s;
    char nb[48];
    if (!place_service_get(s_place, a, &s, nb, sizeof nb)) return true;
    if (s.fx == FX_TAXI) {
        if (!place_open_now(place_get(s_place))) return true;
        s_wantMap = true;
        return false;
    }
    bool close = false;
    bool ok = place_service_buy(s_place, a, s_msg, sizeof s_msg, &close);
    s_msgT = 4.0f;
    if (ok && s.fx == FX_ARCADE) { arcade_start(); return true; }
    if (ok && s.fx != FX_INFO && s.fx != FX_MISSIONINFO && s_msg[0]) hud_msg(0x80FF90, "%s", s_msg);
    return !close;
}

static void draw_arcade(void)
{
    u32 bg = s_ar == AR_GO ? UIC(0x1E8A3A, 255) : (s_ar == AR_WAIT ? UIC(0x8A1E2A, 255) : UIC(0x202640, 255));
    ui_rect(0, 0, 320, 240, bg);
    TextStyle t = text_style(FONT_DISPLAY, 44, UIC(0xFFFFFF, 255));
    t.flags = TX_NOSCALE | TX_SHADOW;
    t.align = TA_CENTER;
    TextStyle b = text_style(FONT_UI, 15, UIC(0xFFFFFF, 255));
    b.align = TA_CENTER;
    switch (s_ar) {
        case AR_WAIT: text_draw(160, 70, &t, "WAIT..."); text_draw(160, 140, &b, "Press A the instant it turns green."); break;
        case AR_GO:   text_draw(160, 70, &t, "DRAW!"); break;
        default:
            if (s_arMs < 0) text_draw(160, 60, &t, "TOO SOON!");
            else if (s_arMs >= 9999) text_draw(160, 60, &t, "TOO SLOW");
            else { char buf[24]; snprintf(buf, sizeof buf, "%d ms", s_arMs); text_draw(160, 60, &t, buf); }
            if (s_arWin > 0) text_drawf(160, 120, &b, "You win $%d!", s_arWin);
            else text_draw(160, 120, &b, "Under 220 ms wins $25, 300 ms $12, 400 ms $6.");
            text_draw(160, 170, &b, "A: another round ($5)    B: back");
            break;
    }
}

void placemenu_draw_bottom(void)
{
    if (s_ar != AR_OFF) { draw_arcade(); return; }
    const Place* p = place_get(s_place);
    ui_rect(0, 0, 320, 240, C_BG);
    if (!p) return;
    const CategoryDef* c = place_cat(p->cat);
    mapview_icon(16, 16, 8.0f, c->shape, place_color(s_place), place_glyph(s_place));
    TextStyle t = text_style(FONT_UI, 17, UIC(c->color, 255));
    t.flags = TX_ELLIPSIS | TX_SHADOW;
    t.maxW = 200;
    text_draw(30, 5, &t, p->name);
    char h[24];
    place_hours_text(p, h, sizeof h);
    bool open = place_open_now(p);
    TextStyle hs = text_style(FONT_SMALL, 12, open ? UIC(0x70FF90, 255) : UIC(0xFF7070, 255));
    text_drawf(30, 24, &hs, "%s  %s", open ? "Open" : "Closed", h);
    TextStyle ms = text_style(FONT_SMALL, 12, C_GOLD);
    ms.align = TA_RIGHT;
    if (p->cat == PC_BANK || p->cat == PC_ATM) text_drawf(314, 8, &ms, "Cash $%ld  Bank $%ld", (long)g.pl.cash, (long)bank_balance());
    else text_drawf(314, 8, &ms, "Cash $%ld", (long)g.pl.cash);
    TextStyle ds = text_style(FONT_SMALL, 12, C_DIM);
    ds.flags = TX_ELLIPSIS;
    ds.maxW = 308;
    text_draw(6, 40, &ds, p->desc);

    int n = place_service_count(s_place);
    int rows = 7;
    ui_list_setup(&s_list, n + 1, 4, 58, 312, 20, rows);
    for (int k = s_list.top; k < s_list.top + rows && k <= n; k++) {
        if (k == n) { ui_list_row(&s_list, k, "Leave", ""); continue; }
        Service s;
        char nb[48], pv[20];
        place_service_get(s_place, k, &s, nb, sizeof nb);
        if (s.fx == FX_CLEARHEAT) snprintf(pv, sizeof pv, "$%d/star", s.price);
        else if (s.fx == FX_BUYHOME && place_owned(s_place)) snprintf(pv, sizeof pv, "Owned");
        else if (s.price > 0) snprintf(pv, sizeof pv, "$%d", s.price);
        else snprintf(pv, sizeof pv, "%s", (s.fx == FX_INFO || s.fx == FX_MISSIONINFO) ? "Info" : "Free");
        ui_list_row(&s_list, k, nb, pv);
    }
    TextStyle hint = text_style(FONT_SMALL, 12, UIC(0xB8C0E8, 255));
    hint.flags = TX_WRAP;
    hint.maxW = 308;
    if (s_msgT > 0 && s_msg[0]) {
        hint.color = hint.color2 = UIC(0xFFFFFF, 255);
        ui_rect(2, 202, 316, 36, UIC(0x2A3460, 255));
        text_draw(6, 204, &hint, s_msg);
    } else if (s_list.sel < n) {
        text_draw(6, 204, &hint, place_service_hint(s_place, s_list.sel));
    } else {
        text_draw(6, 204, &hint, "B or Leave to walk away.");
    }
}
