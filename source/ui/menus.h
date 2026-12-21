// menus.h - in-game menus on the bottom screen: phone (pause) with tabs,
// the two-screen map (ui/mapscreen.c), weapon picker, place menus for every shop
// and service (ui/placemenu.c), casino (Hi-Lo), mission result / fail screens,
// knocked-out / nabbed screens, settings, remapping and the hidden debug menu
// (L + R + SELECT).
#pragma once
#include <stdbool.h>

enum {
    MENU_NONE, MENU_PHONE, MENU_MAP, MENU_WEAPONS, MENU_SHOP, MENU_CLINIC, MENU_CASINO, MENU_SAFEHOUSE,
    MENU_RESULT, MENU_FAILED, MENU_KO, MENU_DEBUG, MENU_REMAP, MENU_SETTINGS_STANDALONE, MENU_PLACE,
};

enum { REQ_NONE, REQ_QUIT_TITLE, REQ_CREDITS_END, REQ_TEXTTEST };

void menus_reset(void);
void menus_open(int m);
void menus_open_place(int place);  // the shop / service menu of a place (world/places.h)
int  menus_current(void);
bool menus_paused(void);
void menus_update(float dt);
void menus_draw_bottom(void);
void menus_draw_top(void);
int  menus_request(void);          // consumed
void menus_gameplay_bottom(void);  // radar + touch buttons when no menu is open

// settings list (used by the phone and the title screen)
void settings_input(void);
void settings_draw(float x, float y, float w, int visibleRows);
bool settings_wants_remap(void);   // consumed
