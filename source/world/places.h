// places.h - the places database: every shop, service, contact, collectible and
// marker in Port Vesper, in one table. The full map, the phone map, the radar, the
// in-world sign posts and the shop menus all read from here, so they never disagree.
//
// Static places are built once from hand-written data (and from the city, ramps and
// tapes); a fixed tail of dynamic entries holds the next story mission and the ten
// player markers, so every index stays stable for the whole session.
//
// Player data that is not in the main save (map filters, markers, bank balance, owned
// apartments, discovered places, explored map cells) lives in places.dat next to it.
// The progress part is a snapshot taken at each game save and tied to that save.
#pragma once
#include "game.h"

enum {
    PC_CLOTHES, PC_BARBER, PC_WEAPONS, PC_CARS, PC_MODS, PC_REPAIR, PC_GAS, PC_FOOD, PC_STORE,
    PC_PAWN, PC_BANK, PC_ATM, PC_CASINO, PC_ARCADE, PC_HOME, PC_FORSALE, PC_GARAGE, PC_HOSPITAL,
    PC_POLICE, PC_CONTACT, PC_MISSION, PC_GIG, PC_RACE, PC_JUMP, PC_TAPE, PC_TAXI, PC_BUS,
    PC_DOCK, PC_HELI, PC_LANDMARK, PC_MARKER, PC_COUNT
};

// icon shapes (every category has a shape + letter, never color alone)
enum { SH_CIRCLE, SH_SQUARE, SH_DIAMOND, SH_TRIANGLE, SH_STAR, SH_HEX, SH_HOUSE, SH_CROSS,
       SH_SHIELD, SH_FLAG, SH_PIN, SH_DOT };

typedef struct {
    const char* name;
    u32  color;
    u8   shape;
    char glyph;
    bool minor;          // street furniture: only drawn once you zoom in
    const char* blurb;   // legend text
} CategoryDef;

// what a service does when bought
enum {
    FX_INFO, FX_HEAL, FX_HEALFULL, FX_STAMINA, FX_JACKET, FX_PANTS, FX_HAIR, FX_WEAPON, FX_AMMO,
    FX_BUYCAR, FX_TUNE, FX_PAINT, FX_REPAIR, FX_WASH, FX_PAWN, FX_DEPOSIT, FX_WITHDRAW,
    FX_RENTBOAT, FX_FLIGHT, FX_CLEARHEAT, FX_BUYHOME, FX_SAVE, FX_SLEEP, FX_ARCADE, FX_GIG,
    FX_MISSIONINFO, FX_GARAGECAR, FX_TAXI, FX_BUSTO, FX_COUNT
};

typedef struct {
    const char* name;
    s16  price;          // dollars (0 = free / info); FX_CLEARHEAT: per star
    u8   fx;
    s16  a, b;           // effect arguments (weapon/ammo, color index, vehicle type, ...)
} Service;

enum { PF_LEGACY_MENU = 1, PF_DYNAMIC = 2, PF_NOSIGN = 4 };

typedef struct {
    char        name[28];
    const char* desc;
    const Service* svc;
    V3   pos;            // door / spot (ground level)
    u8   cat, district, open, close;   // hours: open..close (close may pass 24)
    u8   nSvc, flags;
    s8   poi;            // city POI this place is (-1 = none)
    s8   ref;            // tape / ramp / home / marker / mission index (-1 = none)
    char glyph;          // icon letter override (0 = category letter)
    bool active;         // dynamic entries can be switched off
    u32  color;          // icon color override (0 = category color)
} Place;

#define MAX_MARKERS 10
#define NUM_HOMES   2

// ---- database ----
void  places_init(void);                // after city_init() and side_init()
void  places_refresh(void);             // dynamic entries (mission, markers); cheap
int   places_count(void);               // static + dynamic slots (check place->active)
const Place* place_get(int i);
const CategoryDef* place_cat(int c);
int   places_for_poi(int poi);          // place index of a city POI, -1
int   place_marker_index(int m);        // place index of custom marker m
int   place_mission_index(void);

// ---- state ----
bool  place_open_now(const Place* p);
bool  place_discovered(int i);
bool  place_owned(int i);               // safehouse, bought apartments, garage
bool  place_locked(int i);              // contacts not met yet, homes for sale
bool  place_done(int i);                // jumps landed, tapes found
bool  place_mission_flag(int i);        // tied to the next story mission
bool  place_visible(int i);             // after filters / hidden collectibles
bool  place_has_menu(int i);            // can be walked up to and used
u32   place_color(int i);
char  place_glyph(int i);
void  place_hours_text(const Place* p, char* out, int n);

// ---- filters (persisted) ----
bool  places_cat_shown(int c);
void  places_cat_set(int c, bool shown);
void  places_cat_all(bool shown);

// ---- custom markers (persisted) ----
bool  marker_used(int m);
int   marker_add(float x, float z);     // -1 when all 10 are used
void  marker_remove(int m);
void  marker_rename(int m, const char* name);
void  marker_cycle_color(int m);
u32   marker_color(int m);
const char* marker_name(int m);
V3    marker_pos(int m);

// ---- money and homes ----
s32   bank_balance(void);
bool  places_save_point(V3* out);       // door of a home you own within 12 m of the player
int   home_price(int home);

// ---- fog of war ----
bool  places_cell_explored(int cx, int cz);

// ---- gameplay ----
void  places_update(float dt);          // discovery, explored cells, walk-up requests
int   places_request(void);             // place the player wants to use this frame (-1); consumed
int   places_prompt(void);              // usable place the player stands at (-1): HUD shows "A: name"
void  places_draw(void);                // sign posts near the player
int   place_service_count(int i);       // including generated entries (bus rides)
bool  place_service_get(int i, int k, Service* out, char* nameBuf, int nameLen);
// Runs service k of place i. Returns true when something happened; msg gets a short
// result line either way. *closeMenu asks the caller to leave the shop menu.
bool  place_service_buy(int i, int k, char* msg, int msgLen, bool* closeMenu);
const char* place_service_hint(int i, int k);   // one-line explanation of what it does

// ---- persistence ----
void  places_load(void);                // at boot: filters and markers
void  places_on_new_game(void);
void  places_on_load(void);             // after game_load(): restore progress for this save
void  places_on_save(void);             // after game_save(): snapshot progress
void  places_write(void);               // filters / markers changed
