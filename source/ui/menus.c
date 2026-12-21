// menus.c - see menus.h
#include "ui/menus.h"
#include "ui/ui2d.h"
#include "ui/hud.h"
#include "ui/minimap.h"
#include "ui/ease.h"
#include "game.h"
#include "engine/input.h"
#include "engine/config.h"
#include "engine/save.h"
#include "gameplay/player.h"
#include "gameplay/vehicle.h"
#include "gameplay/wanted.h"
#include "gameplay/mission.h"
#include "gameplay/side.h"
#include "ai/peds.h"
#include "world/city.h"
#include "world/sky.h"
#include "render/camera.h"
#include "audio/audio.h"
#include <stdio.h>
#include <string.h>

static int    s_menu = MENU_NONE, s_prevMenu = MENU_NONE, s_req = REQ_NONE;
static int    s_tab;
static UiList s_list, s_set;
static float  s_zoom = 1.0f, s_panX, s_panZ;
static int    s_remapWait = -1;
static bool   s_remapArm, s_wantRemap;
static int    s_teleIdx, s_spawnType;
static int    s_card = 7, s_next = 0, s_bet = 25, s_hilo;
static char   s_hiloMsg[64];
static int    s_finalMission;
static float  s_openAt = -10.0f, s_closeAt = -10.0f;   // UI clock stamps for the overlay fades

#define C_TEXT  UIC(0xF0F0FF, 255)
#define C_DIM   UIC(0x9AA0C8, 255)
#define C_GOLD  UIC(0xFFD040, 255)
#define C_BG    UIC(0x141830, 255)

int  menus_current(void) { return s_menu; }
bool menus_paused(void) { return s_menu != MENU_NONE; }
int  menus_request(void) { int r = s_req; s_req = REQ_NONE; return r; }
bool settings_wants_remap(void) { bool r = s_wantRemap; s_wantRemap = false; return r; }

void menus_reset(void) { s_menu = MENU_NONE; s_req = REQ_NONE; s_remapWait = -1; }

void menus_open(int m)
{
    if (m == MENU_REMAP) s_prevMenu = s_menu;
    s_menu = m;
    memset(&s_list, 0, sizeof s_list);
    if (m == MENU_MAP || (m == MENU_PHONE && s_tab == 0)) { s_panX = g.pl.pos.x; s_panZ = g.pl.pos.z; }
    if (m == MENU_CASINO) { s_hilo = 0; snprintf(s_hiloMsg, sizeof s_hiloMsg, "Pick a bet, then deal."); }
    if (m == MENU_RESULT) s_finalMission = mission_current() == g_missionCount - 1;
    if (m != MENU_NONE) {
        audio_sfx(SFX_BLIP, 0.6f, 0);
        ui_fade_kick(2, 0.16f);
        if (m != MENU_REMAP) s_openAt = ui_time();
    }
}

static void close_menu(void)
{
    if (s_menu == MENU_PHONE || s_menu == MENU_SETTINGS_STANDALONE) config_save();
    s_menu = MENU_NONE;
    s_closeAt = ui_time();
    ui_fade_kick(2, 0.16f);
}

// ------------------------------------------------------------------ settings
enum {
    SET_MASTER, SET_MUSIC, SET_SFX, SET_SCHEME, SET_REMAP, SET_INVERT, SET_GYRO, SET_SPRINT, SET_DIFF,
    SET_AIM, SET_SUBS, SET_TEXTSIZE, SET_QUALITY, SET_STEREO, SET_RADARTOP, SET_COLORBLIND, SET_FPS, SET_SKIPINTRO,
    SET_DEFAULTS, SET_COUNT
};

static void setting_change(int i, int dir)
{
    switch (i) {
        case SET_MASTER: cfg.masterVol = (u8)clampi(cfg.masterVol + dir, 0, 10); break;
        case SET_MUSIC:  cfg.musicVol = (u8)clampi(cfg.musicVol + dir, 0, 10); break;
        case SET_SFX:    cfg.sfxVol = (u8)clampi(cfg.sfxVol + dir, 0, 10); break;
        case SET_SCHEME:
            cfg.scheme = (u8)((cfg.scheme + SCHEME_COUNT + dir) % SCHEME_COUNT);
            input_set_scheme(cfg.scheme);
            memcpy(cfg.bind, in.bind, sizeof cfg.bind);
            break;
        case SET_REMAP:  if (dir > 0) s_wantRemap = true; break;
        case SET_INVERT: cfg.invertCamX ^= 1; break;
        case SET_GYRO:   cfg.gyroAim ^= 1; break;
        case SET_SPRINT: cfg.sprintToggle ^= 1; break;
        case SET_DIFF:   cfg.difficulty = (u8)((cfg.difficulty + 3 + dir) % 3); g.difficulty = cfg.difficulty; break;
        case SET_AIM:    cfg.aimAssist = (u8)((cfg.aimAssist + 3 + dir) % 3); break;
        case SET_SUBS:   cfg.subtitleSize ^= 1; break;
        case SET_TEXTSIZE: cfg.textSize = (u8)((cfg.textSize + 3 + dir) % 3); break;
        case SET_SKIPINTRO: cfg.skipIntro ^= 1; break;
        case SET_QUALITY: cfg.quality = (u8)((cfg.quality + 3 + dir) % 3); break;
        case SET_STEREO: cfg.stereoReduce ^= 1; break;
        case SET_RADARTOP: cfg.minimapTop ^= 1; break;
        case SET_COLORBLIND: cfg.colorblind ^= 1; break;
        case SET_FPS:    cfg.showFps ^= 1; break;
        case SET_DEFAULTS:
            if (dir > 0) { config_defaults(); hud_msg(0x80FF80, "Settings restored to defaults."); }
            break;
    }
    config_apply();
}

void settings_input(void)
{
    s_set.count = SET_COUNT;
    int a = ui_list_input(&s_set);
    if (a >= 0) setting_change(a, 1);
    if (in.down & KEY_DLEFT) { setting_change(s_set.sel, -1); audio_sfx(SFX_SELECT, 0.5f, 0); }
    if (in.down & KEY_DRIGHT) { setting_change(s_set.sel, 1); audio_sfx(SFX_SELECT, 0.5f, 0); }
}

void settings_draw(float x, float y, float w, int rows)
{
    static const char* onoff[2] = { "Off", "On" };
    static const char* diff[3] = { "Easy", "Normal", "Hard" };
    static const char* aim[3] = { "Off", "Low", "High" };
    static const char* qual[3] = { "Low", "Medium", "High" };
    ui_list_setup(&s_set, SET_COUNT, x, y, w, 22, rows);
    char v[48];
    for (int i = s_set.top; i < s_set.top + rows && i < SET_COUNT; i++) {
        const char* label = "";
        v[0] = 0;
        switch (i) {
            case SET_MASTER: label = "Master volume"; snprintf(v, sizeof v, "%d", cfg.masterVol); break;
            case SET_MUSIC: label = "Music / radio"; snprintf(v, sizeof v, "%d", cfg.musicVol); break;
            case SET_SFX: label = "Sound effects"; snprintf(v, sizeof v, "%d", cfg.sfxVol); break;
            case SET_SCHEME: label = "Controls"; snprintf(v, sizeof v, "%s", input_scheme_name(cfg.scheme)); break;
            case SET_REMAP: label = "Remap buttons..."; break;
            case SET_INVERT: label = "Invert camera"; snprintf(v, sizeof v, "%s", onoff[cfg.invertCamX & 1]); break;
            case SET_GYRO: label = "Gyro fine aim"; snprintf(v, sizeof v, "%s", onoff[cfg.gyroAim & 1]); break;
            case SET_SPRINT: label = "Sprint"; snprintf(v, sizeof v, "%s", cfg.sprintToggle ? "Toggle" : "Hold"); break;
            case SET_DIFF: label = "Difficulty"; snprintf(v, sizeof v, "%s", diff[cfg.difficulty % 3]); break;
            case SET_AIM: label = "Aim assist"; snprintf(v, sizeof v, "%s", aim[cfg.aimAssist % 3]); break;
            case SET_SUBS: label = "Subtitles"; snprintf(v, sizeof v, "%s", cfg.subtitleSize ? "Large" : "Normal"); break;
            case SET_TEXTSIZE: label = "Text size"; snprintf(v, sizeof v, "%s", cfg.textSize == 0 ? "Small" : cfg.textSize == 2 ? "Large" : "Normal"); break;
            case SET_SKIPINTRO: label = "Skip intro at boot"; snprintf(v, sizeof v, "%s", onoff[cfg.skipIntro & 1]); break;
            case SET_QUALITY: label = "Graphics / traffic"; snprintf(v, sizeof v, "%s", qual[cfg.quality % 3]); break;
            case SET_STEREO: label = "3D: lower detail"; snprintf(v, sizeof v, "%s", onoff[cfg.stereoReduce & 1]); break;
            case SET_RADARTOP: label = "Radar on top screen"; snprintf(v, sizeof v, "%s", onoff[cfg.minimapTop & 1]); break;
            case SET_COLORBLIND: label = "Colorblind markers"; snprintf(v, sizeof v, "%s", onoff[cfg.colorblind & 1]); break;
            case SET_FPS: label = "Show FPS / profiler"; snprintf(v, sizeof v, "%s", onoff[cfg.showFps & 1]); break;
            case SET_DEFAULTS: label = "Restore defaults"; break;
        }
        ui_list_row(&s_set, i, label, v);
    }
    ui_text(x + w * 0.5f, y + rows * 22 + 2, 0.38f, C_DIM, AL_CENTER, "Up/Down select   Left/Right change   B back");
}

// ------------------------------------------------------------------ remap
static void remap_update(void)
{
    if (s_remapWait >= 0) {
        if (!s_remapArm) { s_remapArm = true; return; }
        if (in.down & KEY_START) { s_remapWait = -1; return; }
        u32 k = input_any_key_down();
        if (k) {
            in.bind[s_remapWait] = k;
            memcpy(cfg.bind, in.bind, sizeof cfg.bind);
            audio_sfx(SFX_CHECK, 0.7f, 0);
            s_remapWait = -1;
        }
        return;
    }
    s_list.count = ACT_COUNT + 1;
    int a = ui_list_input(&s_list);
    if (a >= 0) {
        if (a == ACT_COUNT) { input_set_scheme(cfg.scheme); memcpy(cfg.bind, in.bind, sizeof cfg.bind); hud_msg(0x80FF80, "Bindings reset."); }
        else if (a == ACT_PAUSE || a == ACT_MAP) hud_msg(0xFFB060, "START / SELECT stay fixed so you can't get stuck.");
        else { s_remapWait = a; s_remapArm = false; }
    }
    if (in.down & KEY_B) { config_save(); s_menu = s_prevMenu; }
}

static void remap_draw(void)
{
    ui_text(160, 4, 0.55f, C_GOLD, AL_CENTER, "Remap buttons");
    ui_list_setup(&s_list, ACT_COUNT + 1, 8, 26, 304, 21, 9);
    for (int i = s_list.top; i < s_list.top + 9 && i <= ACT_COUNT; i++) {
        if (i == ACT_COUNT) ui_list_row(&s_list, i, "Restore scheme defaults", "");
        else ui_list_row(&s_list, i, input_action_name(i), input_key_name(in.bind[i]));
    }
    if (s_remapWait >= 0) {
        ui_dim(320, 240, 170);
        ui_panel(30, 80, 260, 70, C_BG, C_GOLD);
        ui_text(160, 90, 0.5f, C_TEXT, AL_CENTER, "Press a button for:");
        ui_text(160, 110, 0.5f, C_GOLD, AL_CENTER, "%s", input_action_name(s_remapWait));
        ui_text(160, 130, 0.38f, C_DIM, AL_CENTER, "(START cancels)");
    } else ui_text(160, 222, 0.38f, C_DIM, AL_CENTER, "A rebind   B back (saves)");
}

// ------------------------------------------------------------------ phone
static const char* kTabs[6] = { "MAP", "JOBS", "STATS", "RADIO", "OPTIONS", "SYSTEM" };

static void respawn_after(bool nabbed)
{
    Player* p = &g.pl;
    if (nabbed) {
        int fine = p->cash / 10;
        if (fine < 50) fine = 50;
        if (fine > p->cash) fine = p->cash;
        p->cash -= fine;
        V3 d = city_poi_door(POI_PRECINCT);
        player_reset(v3(d.x - 2.0f, 0, d.z), -PI_F * 0.5f);
        hud_msg(0xFF8080, "Fined $%d. Try not to do that again.", fine);
    } else {
        int bill = p->cash < 100 ? p->cash : 100;
        p->cash -= bill;
        V3 d = city_poi_door(POI_CLINIC);
        player_reset(v3(d.x - 2.0f, 0, d.z), -PI_F * 0.5f);
        hud_msg(0xFF8080, "Clinic bill: $%d. Good as new!", bill);
    }
    wanted_clear();
    for (int i = 0; i < MAX_PEDS; i++) if (g.ped[i].active && (g.ped[i].kind == PK_COP || g.ped[i].kind == PK_SWAT)) g.ped[i].active = false;
    g.timeOfDay = g.timeOfDay + 6.0f;
    if (g.timeOfDay >= 24.0f) g.timeOfDay -= 24.0f;
}

static void phone_jobs_update(void)
{
    int nStory = g_missionCount;
    int count = nStory + GIG_COUNT + 2;
    s_list.count = count;
    int a = ui_list_input(&s_list);
    if (a < 0) return;
    if (a < nStory) {
        if (a < g.storyDone) hud_msg(0x80FF80, "\"%s\" - done!", g_missions[a].name);
        else if (a == g.storyDone) hud_msg(0xFFE070, "Next: meet %s at %s (yellow marker).", g_missions[a].giver, city_poi(g_missions[a].poi)->name);
        else hud_msg(0xA0A0C0, "Locked. Finish the story in order.");
    } else if (a < nStory + GIG_COUNT) {
        close_menu();
        side_start_gig(a - nStory);
    } else if (a == nStory + GIG_COUNT) {
        if (side_active()) { side_cancel(); hud_msg(0xFFB060, "Activity cancelled."); }
    } else {
        close_menu();
        hud_msg(0x80E0FF, "Street race: stop your car in the checkered marker at %s.", city_poi(POI_RACE)->name);
    }
}

static void phone_jobs_draw(void)
{
    int nStory = g_missionCount;
    int count = nStory + GIG_COUNT + 2;
    ui_list_setup(&s_list, count, 6, 34, 308, 21, 8);
    char v[32];
    for (int i = s_list.top; i < s_list.top + 8 && i < count; i++) {
        if (i < nStory) {
            snprintf(v, sizeof v, "%s", i < g.storyDone ? "Done" : i == g.storyDone ? "NEXT" : "Locked");
            char lbl[48];
            snprintf(lbl, sizeof lbl, "%d. %s", i + 1, g_missions[i].name);
            ui_list_row(&s_list, i, lbl, v);
        } else if (i < nStory + GIG_COUNT) {
            ui_list_row(&s_list, i, side_gig_name(i - nStory), "Start");
        } else if (i == nStory + GIG_COUNT) {
            ui_list_row(&s_list, i, "Cancel current activity", side_active() ? "Active" : "-");
        } else ui_list_row(&s_list, i, "Street race info", "");
    }
    if (mission_active()) ui_text(160, 206, 0.4f, C_GOLD, AL_CENTER, "On mission: %s", g_missions[mission_current()].name);
}

static void phone_stats_draw(void)
{
    Player* p = &g.pl;
    float y = 34;
    ui_text(10, y, 0.5f, C_GOLD, AL_LEFT, "%s", p->name);
    ui_text(310, y, 0.5f, UIC(0x70FF90, 255), AL_RIGHT, "$%ld", (long)p->cash);
    y += 20;
    u32 t = g.playSeconds;
    ui_text(10, y, 0.42f, C_TEXT, AL_LEFT, "Story %d/%d   Tapes %d/%d   Jumps %d/%d", g.storyDone, g_missionCount,
            side_tapes_found(), NUM_TAPES, __builtin_popcount(g.jumps), city_ramp_count());
    y += 16;
    ui_text(10, y, 0.42f, C_TEXT, AL_LEFT, "Races won %d   Gigs %d   Play time %lu:%02lu", g.racesWon, g.gigsDone,
            (unsigned long)(t / 3600), (unsigned long)((t / 60) % 60));
    y += 16;
    ui_text(10, y, 0.42f, C_TEXT, AL_LEFT, "Knockouts %lu   Crimes %lu   Max heat %lu   Nabbed %lu",
            (unsigned long)g.stats[STAT_KOS], (unsigned long)g.stats[STAT_CRIMES], (unsigned long)g.stats[STAT_MAX_STARS],
            (unsigned long)g.stats[STAT_NABBED]);
    y += 16;
    ui_text(10, y, 0.42f, C_TEXT, AL_LEFT, "Driven %.1f km   Walked %.1f km   Cars borrowed %lu",
            g.stats[STAT_DIST_DRIVEN] / 1000.0f, g.stats[STAT_DIST_WALKED] / 1000.0f, (unsigned long)g.stats[STAT_CARS_TAKEN]);
    y += 22;
    static const char* sk[SK_COUNT] = { "Driving", "Stamina", "Strength", "Shooting" };
    for (int i = 0; i < SK_COUNT; i++) {
        ui_text(10, y, 0.42f, C_DIM, AL_LEFT, "%s", sk[i]);
        ui_bar(90, y + 4, 200, 7, p->skills[i] / 100.0f, UIC(0x60C0FF, 255), UIC(0x202840, 255));
        y += 16;
    }
    ui_text(160, y + 4, 0.38f, C_DIM, AL_CENTER, "Skills grow as you drive, sprint, fight and aim.");
}

static void phone_radio(bool draw)
{
    if (!draw) {
        s_list.count = RADIO_STATIONS + 1;
        int a = ui_list_input(&s_list);
        if (a >= 0) { g.radio = a == 0 ? -1 : a; hud_radio_popup(); }
        return;
    }
    ui_list_setup(&s_list, RADIO_STATIONS + 1, 6, 40, 308, 26, 4);
    for (int i = 0; i <= RADIO_STATIONS; i++)
        ui_list_row(&s_list, i, i == 0 ? "Radio off" : audio_station_name(i), (i == 0 ? g.radio < 0 : g.radio == i) ? "ON AIR" : "");
    ui_text(160, 160, 0.4f, C_DIM, AL_CENTER, "In a car: D-pad Up/Down changes station.");
    ui_text(160, 176, 0.4f, C_DIM, AL_CENTER, "Now playing: %s", g.radio > 0 ? audio_song_name(g.radio) : "-");
}

static void phone_system(bool draw)
{
    static const char* items[5] = { "Resume", "Save game", "Retry mission", "Abort mission", "Quit to title" };
    if (!draw) {
        s_list.count = 5;
        int a = ui_list_input(&s_list);
        switch (a) {
            case 0: close_menu(); break;
            case 1:
                if (mission_active()) hud_msg(0xFFB060, "Can't save during a mission.");
                else { game_save(); hud_msg(0x80FF80, "Game saved."); }
                break;
            case 2: if (mission_active()) { mission_retry(); close_menu(); } break;
            case 3: if (mission_active()) { mission_quit(); close_menu(); hud_msg(0xFFB060, "Mission aborted."); } break;
            case 4: s_req = REQ_QUIT_TITLE; close_menu(); break;
        }
        return;
    }
    ui_list_setup(&s_list, 5, 6, 40, 308, 28, 5);
    for (int i = 0; i < 5; i++) {
        const char* v = "";
        if ((i == 2 || i == 3) && !mission_active()) v = "-";
        if (i == 1 && save_busy()) v = "saving...";
        ui_list_row(&s_list, i, items[i], v);
    }
    ui_text(160, 196, 0.38f, C_DIM, AL_CENTER, "Saves: sdmc:/3ds/OpenCity3DS/save.dat (+ backup)");
}

static void phone_update(void)
{
    if (in.down & (KEY_L | KEY_ZL)) { s_tab = (s_tab + 5) % 6; memset(&s_list, 0, sizeof s_list); audio_sfx(SFX_SELECT, 0.6f, 0); ui_fade_kick(2, 0.12f); }
    if (in.down & (KEY_R | KEY_ZR)) { s_tab = (s_tab + 1) % 6; memset(&s_list, 0, sizeof s_list); audio_sfx(SFX_SELECT, 0.6f, 0); ui_fade_kick(2, 0.12f); }
    for (int i = 0; i < 6; i++)
        if (touch_hit(2 + i * 53, 2, 51, 26) && s_tab != i) { s_tab = i; memset(&s_list, 0, sizeof s_list); audio_sfx(SFX_SELECT, 0.6f, 0); ui_fade_kick(2, 0.12f); }
    if ((in.down & (KEY_B | KEY_START)) && s_tab != 4) { close_menu(); return; }
    if ((in.down & KEY_START) && s_tab == 4) { close_menu(); return; }
    switch (s_tab) {
        case 0: {
            s_panX -= in.sx * 400.0f / s_zoom * (1.0f / 30.0f);
            s_panZ += in.sy * 400.0f / s_zoom * (1.0f / 30.0f);
            if (touch_hit(276, 34, 40, 34)) s_zoom = minf(s_zoom * 2.0f, 8.0f);
            if (touch_hit(276, 72, 40, 34)) s_zoom = maxf(s_zoom * 0.5f, 1.0f);
            if (touch_hit(276, 110, 40, 34)) { s_panX = g.pl.pos.x; s_panZ = g.pl.pos.z; }
            if (in.down & KEY_X) s_zoom = minf(s_zoom * 2.0f, 8.0f);
            if (in.down & KEY_Y) s_zoom = maxf(s_zoom * 0.5f, 1.0f);
        } break;
        case 1: phone_jobs_update(); break;
        case 3: phone_radio(false); break;
        case 4:
            settings_input();
            if (settings_wants_remap()) menus_open(MENU_REMAP);
            if (in.down & KEY_B) close_menu();
            break;
        case 5: phone_system(false); break;
        default: break;
    }
}

static void phone_draw(void)
{
    ui_rect(0, 0, 320, 240, C_BG);
    for (int i = 0; i < 6; i++) {
        bool on = i == s_tab;
        ui_panel(2 + i * 53, 2, 51, 26, on ? UIC(0x4A5C9A, 255) : UIC(0x232A44, 255), on ? C_GOLD : UIC(0x404A78, 255));
        ui_text(27 + i * 53, 8, 0.38f, on ? C_GOLD : C_TEXT, AL_CENTER, "%s", kTabs[i]);
    }
    switch (s_tab) {
        case 0:
            minimap_draw_full(4, 32, 268, 204, s_zoom, s_panX, s_panZ);
            ui_button(276, 34, 40, 34, "+", false);
            ui_button(276, 72, 40, 34, "-", false);
            ui_button(276, 110, 40, 34, "Me", false);
            ui_text(296, 150, 0.36f, C_DIM, AL_CENTER, "Pad pans");
            ui_text(296, 164, 0.36f, C_DIM, AL_CENTER, "X/Y zoom");
            break;
        case 1: phone_jobs_draw(); break;
        case 2: phone_stats_draw(); break;
        case 3: phone_radio(true); break;
        case 4: settings_draw(6, 34, 308, 8); break;
        case 5: phone_system(true); break;
    }
    ui_text(160, 226, 0.36f, C_DIM, AL_CENTER, "L/R switch tabs   B close");
}

// ------------------------------------------------------------------ shop / clinic / safehouse / casino
typedef struct { const char* name; int price; int weapon; int ammo; } ShopItem;
static const ShopItem kShop[] = {
    { "Slugger Bat", 120, W_BAT, 0 },        { "Zap Baton", 260, W_BATON, 0 },
    { "Splash Blaster (+60)", 180, W_BLASTER, 60 }, { "Blaster refill x60", 40, W_BLASTER, -60 },
    { "Net Gun (+8)", 300, W_NETGUN, 8 },    { "Net refill x8", 60, W_NETGUN, -8 },
    { "Confetti Launcher (+5)", 450, W_CONFETTI, 5 }, { "Confetti refill x5", 120, W_CONFETTI, -5 },
    { "Snack bar (+40 health)", 15, -1, 0 }, { "Leave", 0, -2, 0 },
};
#define SHOP_N ((int)(sizeof kShop / sizeof kShop[0]))

static void shop_update(void)
{
    s_list.count = SHOP_N;
    int a = ui_list_input(&s_list);
    if (in.down & KEY_B) { close_menu(); return; }
    if (a < 0) return;
    const ShopItem* it = &kShop[a];
    if (it->weapon == -2) { close_menu(); return; }
    bool refill = it->ammo < 0;
    if (refill && !(g.pl.owned & (1u << it->weapon))) { hud_msg(0xFFB060, "Buy the %s first.", weapon_def(it->weapon)->name); return; }
    if (!refill && it->weapon >= 0 && (g.pl.owned & (1u << it->weapon)) && !weapon_def(it->weapon)->ranged) { hud_msg(0xFFB060, "You already own that."); return; }
    if (g.pl.cash < it->price) { hud_msg(0xFF6060, "Not enough cash."); audio_sfx(SFX_FAIL, 0.6f, 0); return; }
    game_add_cash(-it->price, true);
    audio_sfx(SFX_COIN, 1.0f, 0);
    if (it->weapon == -1) player_heal(40);
    else player_give_weapon(it->weapon, refill ? -it->ammo : it->ammo);
}

static void shop_draw(void)
{
    ui_rect(0, 0, 320, 240, C_BG);
    ui_text(160, 4, 0.6f, UIC(0xFF60C0, 255), AL_CENTER, "Vesper Mart");
    ui_text(160, 24, 0.38f, C_DIM, AL_CENTER, "\"Gadgets, gear and questionable toys.\"   Cash: $%ld", (long)g.pl.cash);
    ui_list_setup(&s_list, SHOP_N, 6, 42, 308, 19, 9);
    char v[24];
    for (int i = s_list.top; i < s_list.top + 9 && i < SHOP_N; i++) {
        const ShopItem* it = &kShop[i];
        v[0] = 0;
        if (it->weapon >= 0 && it->ammo >= 0 && (g.pl.owned & (1u << it->weapon)) && !weapon_def(it->weapon)->ranged) snprintf(v, sizeof v, "Owned");
        else if (it->price > 0) snprintf(v, sizeof v, "$%d", it->price);
        ui_list_row(&s_list, i, it->name, v);
    }
    if (s_list.sel >= 0 && s_list.sel < SHOP_N && kShop[s_list.sel].weapon >= 0)
        ui_text(160, 218, 0.38f, C_DIM, AL_CENTER, "%s", weapon_def(kShop[s_list.sel].weapon)->desc);
}

static void clinic_update(void)
{
    if (touch_hit(40, 120, 110, 50) || (in.down & KEY_A)) {
        if (g.pl.hp >= g.pl.maxHp) hud_msg(0x80FF80, "You're already in great shape!");
        else if (g.pl.cash < 50) hud_msg(0xFF6060, "That'll be $50. Come back with cash.");
        else { game_add_cash(-50, true); g.pl.hp = g.pl.maxHp; audio_sfx(SFX_PASS, 0.6f, 0); hud_msg(0x80FF80, "All patched up!"); }
        close_menu();
    }
    if (touch_hit(170, 120, 110, 50) || (in.down & KEY_B)) close_menu();
}

static void clinic_draw(void)
{
    ui_rect(0, 0, 320, 240, C_BG);
    ui_text(160, 20, 0.6f, UIC(0x60FF90, 255), AL_CENTER, "Sunny Side Clinic");
    ui_text(160, 56, 0.45f, C_TEXT, AL_CENTER, "Health %d / %d", (int)g.pl.hp, (int)g.pl.maxHp);
    ui_text(160, 80, 0.42f, C_DIM, AL_CENTER, "Full patch-up: $50");
    ui_button(40, 120, 110, 50, "Patch up (A)", true);
    ui_button(170, 120, 110, 50, "Leave (B)", false);
}

static void safehouse_update(void)
{
    s_list.count = 3;
    int a = ui_list_input(&s_list);
    if (in.down & KEY_B) { close_menu(); return; }
    if (a == 0) {
        if (mission_active()) hud_msg(0xFFB060, "Finish your mission first.");
        else { g.pl.hp = g.pl.maxHp; game_save(); hud_big("GAME SAVED", "Kestrel Nest, sweet Kestrel Nest.", 2.0f, 0x50E0FF); close_menu(); }
    } else if (a == 1) {
        if (mission_active()) hud_msg(0xFFB060, "No naps during missions.");
        else { g.timeOfDay = 8.0f; g.pl.hp = g.pl.maxHp; wanted_clear(); hud_big("GOOD MORNING", "08:00 - rested and ready.", 2.0f, 0x50E0FF); close_menu(); }
    } else if (a == 2) close_menu();
}

static void safehouse_draw(void)
{
    static const char* items[3] = { "Save game (full heal)", "Sleep until 8:00", "Leave" };
    ui_rect(0, 0, 320, 240, C_BG);
    ui_text(160, 10, 0.6f, UIC(0x50E0FF, 255), AL_CENTER, "The Kestrel Nest");
    ui_text(160, 32, 0.38f, C_DIM, AL_CENTER, "Tip: stop a car in the safehouse marker to store it in the garage.");
    ui_list_setup(&s_list, 3, 30, 70, 260, 34, 3);
    for (int i = 0; i < 3; i++) ui_list_row(&s_list, i, items[i], "");
    if (g.garageVeh != 0xFF) ui_text(160, 190, 0.4f, C_TEXT, AL_CENTER, "In the garage: %s %s", veh_def(g.garageVeh)->brand, veh_def(g.garageVeh)->model);
}

static void casino_update(void)
{
    if (in.down & KEY_B) { close_menu(); return; }
    static const int bets[3] = { 25, 50, 100 };
    for (int i = 0; i < 3; i++)
        if (s_hilo == 0 && touch_hit(20 + i * 70, 176, 62, 30)) s_bet = bets[i];
    if (s_hilo == 0 && (in.down & KEY_DLEFT)) s_bet = s_bet == 100 ? 50 : 25;
    if (s_hilo == 0 && (in.down & KEY_DRIGHT)) s_bet = s_bet == 25 ? 50 : 100;
    if (s_hilo == 0 && (touch_hit(230, 170, 80, 40) || (in.down & KEY_A))) {
        if (g.pl.cash < s_bet) { snprintf(s_hiloMsg, sizeof s_hiloMsg, "Not enough cash for that bet."); return; }
        s_card = 1 + rng_int(&g.rng, 13);
        s_hilo = 1;
        snprintf(s_hiloMsg, sizeof s_hiloMsg, "Higher or lower than this card?");
        audio_sfx(SFX_DOOR, 0.6f, 0);
        return;
    }
    if (s_hilo == 1) {
        int guess = 0;
        if (touch_hit(30, 170, 120, 40) || (in.down & KEY_DUP)) guess = 1;
        if (touch_hit(170, 170, 120, 40) || (in.down & KEY_DDOWN)) guess = -1;
        if (guess) {
            s_next = 1 + rng_int(&g.rng, 13);
            if (s_next == s_card) snprintf(s_hiloMsg, sizeof s_hiloMsg, "A tie! Your bet comes back.");
            else if ((s_next > s_card) == (guess > 0)) { game_add_cash(s_bet, true); snprintf(s_hiloMsg, sizeof s_hiloMsg, "Winner! +$%d", s_bet); audio_sfx(SFX_COIN, 1, 0); }
            else { game_add_cash(-s_bet, true); snprintf(s_hiloMsg, sizeof s_hiloMsg, "The house says thanks. -$%d", s_bet); audio_sfx(SFX_FAIL, 0.5f, 0); }
            s_hilo = 2;
        }
        return;
    }
    if (s_hilo == 2 && (in.down & KEY_A || in.touchDown)) { s_hilo = 0; snprintf(s_hiloMsg, sizeof s_hiloMsg, "Another round?"); }
}

static void draw_card(float x, float y, int rank, bool faceUp)
{
    static const char* names[14] = { "", "A", "2", "3", "4", "5", "6", "7", "8", "9", "10", "J", "Q", "K" };
    ui_panel(x, y, 70, 96, faceUp ? UIC(0xFAFAF0, 255) : UIC(0xB03030, 255), UIC(0x202020, 255));
    if (!faceUp) { ui_star(x + 35, y + 48, 18, UIC(0xFFD040, 255)); return; }
    u32 c = (rank % 2) ? UIC(0xD02828, 255) : UIC(0x202020, 255);
    ui_text(x + 35, y + 26, 1.3f, c, AL_CENTER, "%s", names[clampi(rank, 1, 13)]);
    ui_text(x + 8, y + 4, 0.5f, c, AL_LEFT, "%s", names[clampi(rank, 1, 13)]);
}

static void casino_draw(void)
{
    ui_rect(0, 0, 320, 240, UIC(0x0E3A24, 255));
    ui_text(160, 4, 0.6f, UIC(0xFFD040, 255), AL_CENTER, "The Lucky Lobster - Hi-Lo");
    ui_text(160, 24, 0.4f, C_TEXT, AL_CENTER, "Cash $%ld   Bet $%d", (long)g.pl.cash, s_bet);
    draw_card(70, 44, s_card, s_hilo != 0);
    draw_card(180, 44, s_next, s_hilo == 2);
    ui_text(160, 146, 0.45f, C_TEXT, AL_CENTER, "%s", s_hiloMsg);
    if (s_hilo == 0) {
        static const int bets[3] = { 25, 50, 100 };
        char b[8];
        for (int i = 0; i < 3; i++) { snprintf(b, sizeof b, "$%d", bets[i]); ui_button(20 + i * 70, 176, 62, 30, b, s_bet == bets[i]); }
        ui_button(230, 170, 80, 40, "DEAL (A)", true);
    } else if (s_hilo == 1) {
        ui_button(30, 170, 120, 40, "HIGHER (Up)", false);
        ui_button(170, 170, 120, 40, "LOWER (Down)", false);
    } else ui_text(160, 186, 0.42f, C_DIM, AL_CENTER, "A / tap to continue   B to leave");
}

// ------------------------------------------------------------------ weapons
static void weapons_update(void)
{
    if (in.down & KEY_B) { close_menu(); return; }
    for (int w = 0; w < W_COUNT; w++) {
        float x = 8 + (w % 3) * 104, y = 30 + (w / 3) * 96;
        if (!(g.pl.owned & (1u << w))) continue;
        if (touch_hit((int)x, (int)y, 96, 88)) { g.pl.weapon = w; close_menu(); audio_sfx(SFX_SELECT, 1, 0); return; }
    }
}

static void weapons_draw(void)
{
    ui_rect(0, 0, 320, 240, C_BG);
    ui_text(160, 6, 0.5f, C_GOLD, AL_CENTER, "Pick a weapon");
    for (int w = 0; w < W_COUNT; w++) {
        float x = 8 + (w % 3) * 104, y = 30 + (w / 3) * 96;
        bool owned = (g.pl.owned & (1u << w)) != 0;
        const WeaponDef* d = weapon_def(w);
        ui_panel(x, y, 96, 88, owned ? (w == g.pl.weapon ? UIC(0x4A5C9A, 255) : UIC(0x232A44, 255)) : UIC(0x181C2C, 255),
                 w == g.pl.weapon ? C_GOLD : UIC(0x404A78, 255));
        if (!owned) { ui_text(x + 48, y + 36, 0.4f, UIC(0x505870, 255), AL_CENTER, "???"); continue; }
        ui_rect(x + 38, y + 14, 20, 20, UIC(d->color, 255));
        ui_text(x + 48, y + 44, 0.36f, C_TEXT, AL_CENTER, "%s", d->name);
        if (d->ranged) ui_text(x + 48, y + 62, 0.4f, C_GOLD, AL_CENTER, "%d", g.pl.ammo[w]);
    }
    ui_text(160, 226, 0.36f, C_DIM, AL_CENTER, "Tap to equip   B close   (D-pad Up/Down cycles in play)");
}

// ------------------------------------------------------------------ result / fail / KO
static void result_update(void)
{
    if (in.down & KEY_A || touch_hit(100, 170, 120, 44)) {
        bool fin = s_finalMission;
        mission_ack();
        close_menu();
        if (fin) s_req = REQ_CREDITS_END;
    }
}

static void failed_update(void)
{
    if (in.down & KEY_A || touch_hit(30, 160, 120, 50)) { mission_retry(); close_menu(); return; }
    if (in.down & KEY_B || touch_hit(170, 160, 120, 50)) {
        mission_quit();
        s_menu = MENU_NONE;
        if (g.pl.state == PL_KO || g.pl.state == PL_NABBED) menus_open(MENU_KO);
    }
}

static void ko_update(void)
{
    if (in.down & KEY_A || touch_hit(100, 160, 120, 50)) {
        respawn_after(g.pl.state == PL_NABBED);
        close_menu();
    }
}

// ------------------------------------------------------------------ debug
enum { DBG_GOD, DBG_FREECAM, DBG_TELE, DBG_SPAWN, DBG_HEAT_UP, DBG_HEAT_0, DBG_SKIP, DBG_CASH, DBG_WEAPONS,
       DBG_TIME, DBG_WEATHER, DBG_FPS, DBG_NOPOLICE, DBG_TEXTLAB, DBG_CLOSE, DBG_COUNT };

static void debug_update(void)
{
    s_list.count = DBG_COUNT;
    int a = ui_list_input(&s_list);
    if (in.down & KEY_B) { close_menu(); return; }
    if ((in.down & (KEY_DLEFT | KEY_DRIGHT)) && s_list.sel == DBG_TELE) s_teleIdx = (s_teleIdx + ((in.down & KEY_DRIGHT) ? 1 : POI_COUNT - 1)) % POI_COUNT;
    if ((in.down & (KEY_DLEFT | KEY_DRIGHT)) && s_list.sel == DBG_SPAWN) s_spawnType = (s_spawnType + ((in.down & KEY_DRIGHT) ? 1 : VT_COUNT - 2)) % (VT_COUNT - 1);
    switch (a) {
        case DBG_GOD: g.god = !g.god; break;
        case DBG_FREECAM: g.freeCam = !g.freeCam; close_menu(); break;
        case DBG_TELE: {
            if (g.pl.state == PL_DRIVE) player_exit_vehicle(false);
            V3 d = city_poi_door(s_teleIdx);
            player_reset(v3(d.x - 2.0f, 0, d.z), 0);
            close_menu();
        } break;
        case DBG_SPAWN: {
            V3 f = heading_fwd(g.pl.yaw);
            V3 p = v3(g.pl.pos.x + f.x * 5, 0, g.pl.pos.z + f.z * 5);
            if (s_spawnType == VT_BOAT) p = city_pier_end();
            vehicle_spawn(s_spawnType, p, g.pl.yaw, AI_NONE);
            close_menu();
        } break;
        case DBG_HEAT_UP: wanted_set(wanted_stars() + 1); break;
        case DBG_HEAT_0: wanted_clear(); break;
        case DBG_SKIP:
            if (mission_active()) { mission_quit(); g.storyDone = (u8)clampi(g.storyDone + 1, 0, g_missionCount); }
            else if (g.storyDone < g_missionCount) g.storyDone++;
            hud_msg(0x80FF80, "Story progress: %d/%d", g.storyDone, g_missionCount);
            break;
        case DBG_CASH: game_add_cash(1000, true); break;
        case DBG_WEAPONS: for (int w = 1; w < W_COUNT; w++) player_give_weapon(w, weapon_def(w)->ammoPack * 3); g.pl.weapon = W_FISTS; break;
        case DBG_TIME: g.timeOfDay = fmodf(g.timeOfDay + 3.0f, 24.0f); break;
        case DBG_WEATHER: sky_set_weather((g.weather + 1) % WX_COUNT); break;
        case DBG_FPS: cfg.showFps ^= 1; break;
        case DBG_NOPOLICE: g.noPolice = !g.noPolice; if (g.noPolice) wanted_clear(); break;
        case DBG_TEXTLAB: close_menu(); s_req = REQ_TEXTTEST; break;
        case DBG_CLOSE: close_menu(); break;
    }
}

static void debug_draw(void)
{
    ui_rect(0, 0, 320, 240, UIC(0x200A0A, 255));
    ui_text(160, 2, 0.5f, UIC(0xFF8080, 255), AL_CENTER, "DEBUG MENU");
    ui_list_setup(&s_list, DBG_COUNT, 6, 22, 308, 19, 10);
    char v[40];
    for (int i = s_list.top; i < s_list.top + 10 && i < DBG_COUNT; i++) {
        const char* l = "";
        v[0] = 0;
        switch (i) {
            case DBG_GOD: l = "God mode"; snprintf(v, sizeof v, "%s", g.god ? "On" : "Off"); break;
            case DBG_FREECAM: l = "Free camera (toggle)"; snprintf(v, sizeof v, "%s", g.freeCam ? "On" : "Off"); break;
            case DBG_TELE: l = "Teleport (L/R)"; snprintf(v, sizeof v, "%s", city_poi(s_teleIdx)->name); break;
            case DBG_SPAWN: l = "Spawn vehicle (L/R)"; snprintf(v, sizeof v, "%s %s", veh_def(s_spawnType)->brand, veh_def(s_spawnType)->model); break;
            case DBG_HEAT_UP: l = "Heat +1 star"; snprintf(v, sizeof v, "%d", wanted_stars()); break;
            case DBG_HEAT_0: l = "Clear heat"; break;
            case DBG_SKIP: l = "Skip story mission"; snprintf(v, sizeof v, "%d/%d", g.storyDone, g_missionCount); break;
            case DBG_CASH: l = "+$1000"; break;
            case DBG_WEAPONS: l = "All weapons + ammo"; break;
            case DBG_TIME: l = "Time +3h"; snprintf(v, sizeof v, "%s", game_time_string()); break;
            case DBG_WEATHER: l = "Next weather"; snprintf(v, sizeof v, "%s", sky_weather_name(g.weather)); break;
            case DBG_FPS: l = "Profiler overlay"; snprintf(v, sizeof v, "%s", cfg.showFps ? "On" : "Off"); break;
            case DBG_NOPOLICE: l = "No police"; snprintf(v, sizeof v, "%s", g.noPolice ? "On" : "Off"); break;
            case DBG_TEXTLAB: l = "Text lab (fonts & effects)"; break;
            case DBG_CLOSE: l = "Close"; break;
        }
        ui_list_row(&s_list, i, l, v);
    }
    ui_text(160, 214, 0.36f, C_DIM, AL_CENTER, "linear free %lu KB  slots %d", (unsigned long)(linearSpaceFree() / 1024), city_slots_used());
}

// ------------------------------------------------------------------ dispatch
void menus_update(float dt)
{
    (void)dt;
    switch (s_menu) {
        case MENU_PHONE: phone_update(); break;
        case MENU_MAP:
            s_panX -= in.sx * 400.0f / s_zoom * (1.0f / 30.0f);
            s_panZ += in.sy * 400.0f / s_zoom * (1.0f / 30.0f);
            if (in.down & KEY_X) s_zoom = minf(s_zoom * 2.0f, 8.0f);
            if (in.down & KEY_Y) s_zoom = maxf(s_zoom * 0.5f, 1.0f);
            if (touch_hit(276, 34, 40, 34)) s_zoom = minf(s_zoom * 2.0f, 8.0f);
            if (touch_hit(276, 72, 40, 34)) s_zoom = maxf(s_zoom * 0.5f, 1.0f);
            if (touch_hit(276, 110, 40, 34)) { s_panX = g.pl.pos.x; s_panZ = g.pl.pos.z; }
            if (in.down & (KEY_B | KEY_SELECT | KEY_START)) close_menu();
            break;
        case MENU_WEAPONS: weapons_update(); break;
        case MENU_SHOP: shop_update(); break;
        case MENU_CLINIC: clinic_update(); break;
        case MENU_SAFEHOUSE: safehouse_update(); break;
        case MENU_CASINO: casino_update(); break;
        case MENU_RESULT: result_update(); break;
        case MENU_FAILED: failed_update(); break;
        case MENU_KO: ko_update(); break;
        case MENU_DEBUG: debug_update(); break;
        case MENU_REMAP: remap_update(); break;
        case MENU_SETTINGS_STANDALONE:
            settings_input();
            if (settings_wants_remap()) menus_open(MENU_REMAP);
            else if (in.down & KEY_B) close_menu();
            break;
        default: break;
    }
}

void menus_draw_bottom(void)
{
    switch (s_menu) {
        case MENU_PHONE: phone_draw(); break;
        case MENU_MAP:
            ui_rect(0, 0, 320, 240, C_BG);
            minimap_draw_full(4, 4, 268, 232, s_zoom, s_panX, s_panZ);
            ui_button(276, 34, 40, 34, "+", false);
            ui_button(276, 72, 40, 34, "-", false);
            ui_button(276, 110, 40, 34, "Me", false);
            minimap_draw_legend(274, 150);
            break;
        case MENU_WEAPONS: weapons_draw(); break;
        case MENU_SHOP: shop_draw(); break;
        case MENU_CLINIC: clinic_draw(); break;
        case MENU_SAFEHOUSE: safehouse_draw(); break;
        case MENU_CASINO: casino_draw(); break;
        case MENU_RESULT:
            ui_rect(0, 0, 320, 240, C_BG);
            ui_text(160, 40, 0.5f, C_TEXT, AL_CENTER, "%s", mission_current() >= 0 ? g_missions[mission_current()].name : "");
            ui_text(160, 80, 0.8f, UIC(0x70FF90, 255), AL_CENTER, "+$%d", mission_last_reward());
            ui_text(160, 120, 0.42f, C_DIM, AL_CENTER, "Story %d/%d complete. Progress saved.", g.storyDone, g_missionCount);
            ui_button(100, 170, 120, 44, "Continue (A)", true);
            break;
        case MENU_FAILED:
            ui_rect(0, 0, 320, 240, UIC(0x2A0E14, 255));
            ui_text(160, 40, 0.6f, UIC(0xFF6060, 255), AL_CENTER, "Mission failed");
            ui_text(160, 80, 0.48f, C_TEXT, AL_CENTER, "%s", mission_fail_reason());
            ui_button(30, 160, 120, 50, "Retry (A)", true);
            ui_button(170, 160, 120, 50, "Quit (B)", false);
            break;
        case MENU_KO:
            ui_rect(0, 0, 320, 240, UIC(0x2A0E14, 255));
            if (g.pl.state == PL_NABBED) {
                ui_text(160, 40, 0.6f, UIC(0x80A0FF, 255), AL_CENTER, "NABBED!");
                ui_text(160, 80, 0.42f, C_TEXT, AL_CENTER, "A night at Precinct 3 and a fine.");
            } else {
                ui_text(160, 40, 0.6f, UIC(0xFF8060, 255), AL_CENTER, "KNOCKED OUT");
                ui_text(160, 80, 0.42f, C_TEXT, AL_CENTER, "You wake up at Sunny Side Clinic.");
            }
            ui_button(100, 160, 120, 50, "Continue (A)", true);
            break;
        case MENU_DEBUG: debug_draw(); break;
        case MENU_REMAP: ui_rect(0, 0, 320, 240, C_BG); remap_draw(); break;
        case MENU_SETTINGS_STANDALONE:
            ui_rect(0, 0, 320, 240, C_BG);
            ui_text(160, 4, 0.55f, C_GOLD, AL_CENTER, "Options");
            settings_draw(6, 26, 308, 8);
            break;
        default: break;
    }
}

static u8 s_lastDim = 90;

void menus_draw_top(void)
{
    float now = ui_time();
    if (s_menu == MENU_NONE) {
        // the veil eases away after a menu closes
        float t = (now - s_closeAt) / 0.22f;
        if (t >= 0 && t < 1) ui_dim(400, 240, (u8)(s_lastDim * (1.0f - t) * (1.0f - t)));
        return;
    }
    // everything eases in: the dim deepens, titles rise and fade up
    float k = ease_out_cubic((now - s_openAt) / 0.24f);
    float rise = (1.0f - k) * 14.0f;
    u8 ta = (u8)(255.0f * k);
    switch (s_menu) {
        case MENU_RESULT:
            s_lastDim = 110;
            ui_dim(400, 240, (u8)(110 * k));
            ui_text_shadow(200, 86 + rise, 1.2f, UIC(0x70FF90, ta), AL_CENTER, "MISSION PASSED");
            ui_text_shadow(200, 126 + rise * 1.5f, 0.6f, UIC(0xFFFFFF, ta), AL_CENTER, "+$%d", mission_last_reward());
            break;
        case MENU_FAILED:
            s_lastDim = 120;
            ui_dim(400, 240, (u8)(120 * k));
            ui_text_shadow(200, 86 + rise, 1.2f, UIC(0xFF5050, ta), AL_CENTER, "MISSION FAILED");
            ui_text_shadow(200, 126 + rise * 1.5f, 0.5f, UIC(0xFFFFFF, ta), AL_CENTER, "%s", mission_fail_reason());
            break;
        case MENU_KO:
            s_lastDim = 140;
            ui_dim(400, 240, (u8)(140 * k));
            ui_text_shadow(200, 96 + rise, 1.3f, g.pl.state == PL_NABBED ? UIC(0x80A0FF, ta) : UIC(0xFF8060, ta), AL_CENTER,
                           "%s", g.pl.state == PL_NABBED ? "NABBED!" : "KNOCKED OUT");
            break;
        default:
            s_lastDim = 90;
            ui_dim(400, 240, (u8)(90 * k));
            ui_text_shadow(200, 104 + rise, 0.9f, UIC(0xFFFFFF, ta), AL_CENTER, "%s",
                           s_menu == MENU_PHONE ? "PAUSED" : s_menu == MENU_SHOP ? "Vesper Mart" : s_menu == MENU_CASINO ? "The Lucky Lobster" :
                           s_menu == MENU_DEBUG ? "DEBUG" : s_menu == MENU_MAP ? "Port Vesper" : "");
            break;
    }
}

// ------------------------------------------------------------------ gameplay bottom screen
void menus_gameplay_bottom(void)
{
    ui_rect(0, 0, 320, 240, UIC(0x0E1226, 255));
    minimap_draw_radar(110, 122, 104, 1.25f, true);
    ui_panel(4, 16, 212, 212, UIC(0x000000, 0), UIC(0x6A78B0, 255));
    ui_text(8, 0, 0.42f, UIC(0xD0D8FF, 255), AL_LEFT, "%s", city_district_name(city_district_at(g.pl.pos.x, g.pl.pos.z)));
    if (ui_button(222, 6, 94, 52, "PHONE", false)) menus_open(MENU_PHONE);
    if (ui_button(222, 64, 94, 52, "MAP", false)) menus_open(MENU_MAP);
    if (ui_button(222, 122, 94, 52, weapon_def(g.pl.weapon)->name, false)) menus_open(MENU_WEAPONS);
    if (ui_button(222, 180, 94, 52, g.radio > 0 ? "RADIO: ON" : "RADIO: OFF", false)) {
        g.radio = g.radio >= RADIO_STATIONS ? -1 : (g.radio < 0 ? 1 : g.radio + 1);
        hud_radio_popup();
    }
    ui_text(8, 228, 0.34f, UIC(0x8088B0, 255), AL_LEFT, "Tapes %d/%d", side_tapes_found(), NUM_TAPES);
}
