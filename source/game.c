// game.c - global state, content tables (weapons, vehicles), small helpers,
// new game / save / load glue.
#include "game.h"
#include "engine/save.h"
#include "engine/config.h"
#include "engine/log.h"
#include "world/city.h"
#include "gameplay/player.h"
#include "gameplay/vehicle.h"
#include "gameplay/wanted.h"
#include "ui/hud.h"
#include "world/places.h"
#include "gameplay/gps.h"
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

Game g;

// ------------------------------------------------------------------ content tables
static const WeaponDef kWeapons[W_COUNT] = {
    //  name                desc                               dmg  range cd    ranged speed ammo price color
    { "Fists",             "Good old knuckles.",               8,  1.4f, 0.36f, false,  0,   0,   0,  0xD8A880 },
    { "Slugger Bat",       "Foam-core bonk stick.",           18,  1.9f, 0.55f, false,  0,   0, 120,  0xB07840 },
    { "Zap Baton",         "Tingly. Stuns for two seconds.",  12,  1.7f, 0.50f, false,  0,   0, 260,  0x60C0FF },
    { "Splash Blaster",    "Pressurized water. Pew pew.",      9, 28.0f, 0.22f, true,  34,  60, 180,  0x40A0FF },
    { "Net Gun",           "Wraps targets up for 4 seconds.",  2, 22.0f, 1.00f, true,  22,   8, 300,  0xE0E0E0 },
    { "Confetti Launcher", "Party-grade knockdowns. Boom!",   30, 26.0f, 1.20f, true,  16,   5, 450,  0xFF60C0 },
};

static const VehDef kVeh[VT_COUNT] = {
    //  brand          model          L     W     H    top  acc  brk  turn grip mass   hp     paint     2w     water  air    fixed
    { "Hoppa",        "Bean",        3.6f, 1.7f, 1.5f, 26, 9.0f, 16, 2.6f, 7.5f,  900,  600, 0xE05050, false, false, false, false },
    { "Marlow",       "Cruiser",     4.6f, 1.85f,1.5f, 30, 8.5f, 16, 2.2f, 7.0f, 1300,  800, 0x4A78C8, false, false, false, false },
    { "Volante",      "Stinger",     4.3f, 1.9f, 1.2f, 44, 14,   20, 2.5f, 6.0f, 1200,  600, 0xF0C020, false, false, false, false },
    { "Parcel Pro",   "Hauler",      5.0f, 2.0f, 2.4f, 25, 6.5f, 14, 1.8f, 7.5f, 2000, 1100, 0xE8B04A, false, false, false, true  },
    { "Ridgeback",    "Mule",        4.9f, 1.95f,1.8f, 30, 8.0f, 15, 2.0f, 6.5f, 1700, 1000, 0x4E8A4E, false, false, false, false },
    { "Vesper Transit","Rumbler",   10.0f, 2.5f, 3.2f, 20, 4.0f, 10, 1.3f, 8.0f, 6000, 2000, 0xF0E0A0, false, false, false, true  },
    { "Marlow",       "Cab",         4.6f, 1.85f,1.5f, 31, 9.0f, 16, 2.3f, 7.0f, 1300,  800, 0xF2C230, false, false, false, true  },
    { "Marlow",       "Interceptor", 4.7f, 1.9f, 1.5f, 38, 12,   19, 2.4f, 7.5f, 1400, 1000, 0xF0F0F0, false, false, false, true  },
    { "Zipline",      "Scoot",       2.1f, 0.6f, 1.2f, 34, 12,   18, 3.2f, 8.0f,  250,  300, 0xD04080, true,  false, false, false },
    { "Seagull",      "Skipper",     5.5f, 2.0f, 1.2f, 28, 7.0f,  6, 1.4f, 2.5f, 1000,  800, 0xF0F0F0, false, true,  false, false },
    { "Bulwark",      "Response",    5.4f, 2.2f, 2.6f, 28, 8.0f, 14, 1.8f, 8.0f, 3000, 1800, 0x283040, false, false, false, true  },
    { "Kite",         "Watcher",     8.0f, 2.0f, 2.5f, 30, 6.0f,  6, 1.0f, 4.0f, 1500, 1500, 0x3050A0, false, false, true,  true  },
};

const WeaponDef* weapon_def(int w) { return &kWeapons[clampi(w, 0, W_COUNT - 1)]; }
const VehDef* veh_def(int t) { return &kVeh[clampi(t, 0, VT_COUNT - 1)]; }

int wanted_stars(void)
{
    if (g.heat <= 0.05f) return 0;
    int s = (int)ceilf(g.heat - 0.05f);
    return clampi(s, 0, 5);
}

float diff_enemy_damage(void) { static const float k[3] = { 0.6f, 1.0f, 1.4f }; return k[clampi(g.difficulty, 0, 2)]; }
float diff_heat_mul(void)     { static const float k[3] = { 0.7f, 1.0f, 1.3f }; return k[clampi(g.difficulty, 0, 2)]; }

void game_chaos(V3 pos, float radius)
{
    ChaosEvent* e = &g.ev[g.evHead];
    g.evHead = (g.evHead + 1) % MAX_EVENTS;
    e->pos = pos;
    e->radius = radius;
    e->t = g.time;
}

bool game_chaos_near(V3 pos, float since, V3* where)
{
    for (int i = 0; i < MAX_EVENTS; i++) {
        const ChaosEvent* e = &g.ev[i];
        if (e->radius <= 0 || g.time - e->t > since) continue;
        if (dist2d_sq(pos, e->pos) < e->radius * e->radius) { if (where) *where = e->pos; return true; }
    }
    return false;
}

void game_add_cash(int amount, bool msg)
{
    g.pl.cash += amount;
    if (g.pl.cash < 0) g.pl.cash = 0;
    if (msg && amount != 0) hud_msg(amount > 0 ? 0x60FF80 : 0xFF8060, "%s$%d", amount > 0 ? "+" : "-", amount > 0 ? amount : -amount);
}

u32 veh_handle(int i) { return (i < 0 || i >= MAX_VEH) ? 0xFFFFFFFFu : ((u32)g.veh[i].gen << 8) | (u32)i; }
int veh_from_handle(u32 h)
{
    int i = (int)(h & 0xFF);
    if (h == 0xFFFFFFFFu || i >= MAX_VEH || !g.veh[i].active || g.veh[i].gen != (u8)(h >> 8)) return -1;
    return i;
}
u32 ped_handle(int i) { return (i < 0 || i >= MAX_PEDS) ? 0xFFFFFFFFu : ((u32)g.ped[i].gen << 8) | (u32)i; }
int ped_from_handle(u32 h)
{
    int i = (int)(h & 0xFF);
    if (h == 0xFFFFFFFFu || i >= MAX_PEDS || !g.ped[i].active || g.ped[i].gen != (u8)(h >> 8)) return -1;
    return i;
}

const char* game_time_string(void)
{
    static char buf[8];
    int h = (int)g.timeOfDay, m = (int)((g.timeOfDay - h) * 60.0f);
    snprintf(buf, sizeof buf, "%02d:%02d", h % 24, m % 60);
    return buf;
}

void game_respawn_at(V3 pos, float yaw)
{
    player_reset(pos, yaw);
}

void game_new(const char* name, u32 jacket, u32 pants, u32 skin, u32 hair)
{
    // keep entity generations so stale handles never match after a restart
    u8 vg[MAX_VEH], pg[MAX_PEDS];
    for (int i = 0; i < MAX_VEH; i++) vg[i] = g.veh[i].gen;
    for (int i = 0; i < MAX_PEDS; i++) pg[i] = g.ped[i].gen;
    memset(&g, 0, sizeof g);
    for (int i = 0; i < MAX_VEH; i++) g.veh[i].gen = vg[i];
    for (int i = 0; i < MAX_PEDS; i++) g.ped[i].gen = pg[i];

    g.rng = rng_seeded((u32)osGetTime() ^ 0xA5A5u);
    g.timeOfDay = 8.5f;
    g.weather = WX_CLEAR;
    g.garageVeh = 0xFF;
    g.radio = 1;
    g.difficulty = cfg.difficulty;
    Player* p = &g.pl;
    snprintf(p->name, sizeof p->name, "%s", name && name[0] ? name : "Sam Kestrel");
    p->jacket = jacket; p->pants = pants; p->skin = skin; p->hair = hair;
    p->cash = 60;
    p->owned = 1u << W_FISTS;
    p->weapon = W_FISTS;
    V3 door = city_poi_door(POI_DEPOT);
    player_reset(v3(door.x - 3.0f, 0, door.z - 3.0f), 0.0f);
    places_on_new_game();
    gps_clear();
    LOGI("new game: %s", p->name);
}

bool game_save(void)
{
    SaveData d;
    memset(&d, 0, sizeof d);
    const Player* p = &g.pl;
    snprintf(d.name, sizeof d.name, "%s", p->name);
    d.jacket = p->jacket; d.pants = p->pants; d.skin = p->skin; d.hair = p->hair;
    d.cash = p->cash;
    d.storyDone = g.storyDone;
    d.weaponsOwned = p->owned;
    d.garageVeh = g.garageVeh;
    d.difficulty = g.difficulty;
    for (int i = 0; i < W_COUNT && i < 8; i++) d.ammo[i] = p->ammo[i];
    d.tapes = g.tapes; d.jumps = g.jumps;
    d.racesWon = g.racesWon; d.gigsDone = g.gigsDone;
    d.timeOfDay = g.timeOfDay;
    // wake up at the home you saved in (the Kestrel Nest, or an apartment you bought)
    V3 sh = city_poi_door(POI_SAFEHOUSE);
    V3 home;
    if (places_save_point(&home)) { d.posX = home.x; d.posZ = home.z; }
    else { d.posX = sh.x - 2.5f; d.posZ = sh.z; }
    for (int i = 0; i < SK_COUNT; i++) d.skills[i] = p->skills[i];
    for (int i = 0; i < STAT_COUNT && i < 8; i++) d.stats[i] = g.stats[i];
    d.playSeconds = g.playSeconds;
    save_finalize(&d);
    bool ok = save_write_async(&d);
    if (ok) places_on_save();     // bank, homes and discoveries are tied to this save
    return ok;
}

bool game_load(void)
{
    SaveData d;
    if (!save_read(&d)) return false;
    game_new(d.name, d.jacket, d.pants, d.skin, d.hair);
    Player* p = &g.pl;
    p->cash = d.cash;
    g.storyDone = d.storyDone;
    p->owned = d.weaponsOwned | (1u << W_FISTS);
    g.garageVeh = d.garageVeh;
    g.difficulty = d.difficulty;
    for (int i = 0; i < W_COUNT && i < 8; i++) p->ammo[i] = d.ammo[i];
    g.tapes = d.tapes; g.jumps = d.jumps;
    g.racesWon = d.racesWon; g.gigsDone = d.gigsDone;
    g.timeOfDay = d.timeOfDay;
    for (int i = 0; i < SK_COUNT; i++) p->skills[i] = d.skills[i];
    for (int i = 0; i < STAT_COUNT && i < 8; i++) g.stats[i] = d.stats[i];
    g.playSeconds = d.playSeconds;
    player_reset(v3(d.posX, 0, d.posZ), PI_F * 0.5f);
    places_on_load();
    gps_clear();
    LOGI("loaded save: %s, story %d", p->name, g.storyDone);
    return true;
}
