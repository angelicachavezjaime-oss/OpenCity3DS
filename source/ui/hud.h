// hud.h - top-screen HUD + message system (toasts, banners, subtitles).
#pragma once
#include <3ds.h>
#include <stdbool.h>

void hud_reset(void);
void hud_update(float dt);
void hud_msg(u32 rgb, const char* fmt, ...) __attribute__((format(printf, 2, 3)));
void hud_big(const char* title, const char* sub, float secs, u32 rgb);
void hud_subtitle(const char* speaker, const char* text, float secs);
void hud_mission_card(int number, const char* name, const char* giver, bool final);
bool hud_subtitle_busy(void);
void hud_radio_popup(void);
void hud_draw_top(void);
void hud_draw_minimap_top(void);   // optional small radar on the top screen
