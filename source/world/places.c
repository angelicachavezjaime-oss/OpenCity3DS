// places.c - see places.h
#include "world/places.h"
#include "world/city.h"
#include "world/sky.h"
#include "gameplay/side.h"
#include "gameplay/mission.h"
#include "gameplay/vehicle.h"
#include "gameplay/wanted.h"
#include "gameplay/player.h"
#include "gameplay/gps.h"
#include "render/gfx3d.h"
#include "render/camera.h"
#include "render/particles.h"
#include "audio/audio.h"
#include "ui/hud.h"
#include "engine/save.h"
#include "engine/config.h"
#include "engine/log.h"
#include <stddef.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>

// ------------------------------------------------------------------ categories
static const CategoryDef kCat[PC_COUNT] = {
    [PC_CLOTHES]  = { "Clothing",        0xF070C8, SH_SQUARE,   'T', false, "Jackets and pants in new colors." },
    [PC_BARBER]   = { "Barber & tattoo", 0xB880FF, SH_SQUARE,   'B', false, "Haircuts and hair color." },
    [PC_WEAPONS]  = { "Gear & gadgets",  0xFF5A5A, SH_HEX,      'W', false, "Toy-grade weapons and ammo." },
    [PC_CARS]     = { "Car dealer",      0x40C8FF, SH_DIAMOND,  'C', false, "Buy a car: it waits out front." },
    [PC_MODS]     = { "Mod shop",        0x60FF80, SH_DIAMOND,  'M', false, "Paint, tune, lose the heat." },
    [PC_REPAIR]   = { "Repair shop",     0x90E8B0, SH_DIAMOND,  'R', false, "Fix your car's damage." },
    [PC_GAS]      = { "Gas station",     0xFFB040, SH_DIAMOND,  'G', false, "Car wash, snacks and coffee." },
    [PC_FOOD]     = { "Food",            0xFF8040, SH_CIRCLE,   'F', false, "Eat to restore health." },
    [PC_STORE]    = { "Convenience",     0xF0E060, SH_CIRCLE,   'S', false, "Snacks, drinks and bandages." },
    [PC_PAWN]     = { "Pawn shop",       0xC8A868, SH_SQUARE,   'P', false, "Quick cash, second-hand gear." },
    [PC_BANK]     = { "Bank",            0x50E0A0, SH_HEX,      '$', false, "Money in the bank is safe from fines." },
    [PC_ATM]      = { "ATM",             0x50E0A0, SH_DOT,      '$', true,  "Deposit or withdraw ($2 fee)." },
    [PC_CASINO]   = { "Casino",          0xFFD040, SH_STAR,     '7', false, "Hi-Lo cards." },
    [PC_ARCADE]   = { "Arcade",          0x40FFE0, SH_STAR,     'A', false, "Quick Draw: win cash with fast reflexes." },
    [PC_HOME]     = { "Safehouse",       0x50E0FF, SH_HOUSE,    'H', false, "Save, heal and sleep." },
    [PC_FORSALE]  = { "Home for sale",   0x8CA8C8, SH_HOUSE,    '$', false, "Buy it to get another safehouse." },
    [PC_GARAGE]   = { "Your garage",     0x30D0C0, SH_HOUSE,    'G', false, "Your stored car." },
    [PC_HOSPITAL] = { "Hospital",        0x60FF90, SH_CROSS,    '+', false, "Health for a price." },
    [PC_POLICE]   = { "Police",          0x6090FF, SH_SHIELD,   'P', false, "Pay off your wanted level." },
    [PC_CONTACT]  = { "Contact",         0xFFC860, SH_TRIANGLE, 0,   false, "People with work for you." },
    [PC_MISSION]  = { "Story mission",   0xFFD040, SH_STAR,     '!', false, "Walk into the marker to start." },
    [PC_GIG]      = { "Side job",        0x70C8FF, SH_TRIANGLE, 'J', false, "Courier, taxi and watch gigs." },
    [PC_RACE]     = { "Street race",     0xF0F0F0, SH_FLAG,     'R', false, "Drive into the gantry to race." },
    [PC_JUMP]     = { "Stunt jump",      0xFFA030, SH_TRIANGLE, '^', false, "Hit the ramp fast in a car." },
    [PC_TAPE]     = { "Hidden tape",     0xFF70C0, SH_DOT,      't', true,  "Collectible mixtapes." },
    [PC_TAXI]     = { "Taxi stand",      0xF8D840, SH_DOT,      'T', true,  "Hail a cab to fast travel." },
    [PC_BUS]      = { "Bus stop",        0x5090FF, SH_DOT,      'B', true,  "$5 ride to any other stop." },
    [PC_DOCK]     = { "Docks",           0x40A0FF, SH_DIAMOND,  'D', false, "Boat rental." },
    [PC_HELI]     = { "Helipad",         0xE8E8F0, SH_CIRCLE,   'H', false, "Sightseeing flights." },
    [PC_LANDMARK] = { "Landmark",        0xB0B4C0, SH_SQUARE,   '*', false, "Places from the story." },
    [PC_MARKER]   = { "Your marker",     0xFF4080, SH_PIN,      0,   false, "Pins you placed on the map." },
};

// ------------------------------------------------------------------ palettes for services
static const u32 kWear[] = { 0xD83838, 0x2E4A8C, 0x2E7A46, 0xE0B030, 0x7A40B8, 0x202428, 0xF07AB0, 0x30A8B0,
                             0xFF7A5A, 0x70B8F0, 0xA8E050, 0x2A3048, 0x6A4A32, 0x1E1E24, 0x707884, 0xE8D8B0, 0xF0F0F0 };
static const u32 kHairC[] = { 0x18140E, 0x5A3A20, 0xE0C070, 0x9A3424, 0xB8B8C0, 0x3080F0 };
static const u32 kPaintC[] = { 0xD8202C, 0x1A2A6A, 0x9AE030, 0xD8A830, 0xF2F0EA };
static const char* const kPaintN[] = { "Candy red", "Midnight blue", "Acid lime", "Gold flake", "Pearl white" };

// ------------------------------------------------------------------ services
#define SVN(arr) (arr), (u8)(sizeof(arr) / sizeof((arr)[0]))
static const Service kSvcMart[] = {
    { "Slugger Bat", 120, FX_WEAPON, W_BAT, 0 },           { "Zap Baton", 260, FX_WEAPON, W_BATON, 0 },
    { "Splash Blaster (+60)", 180, FX_WEAPON, W_BLASTER, 60 }, { "Blaster refill x60", 40, FX_AMMO, W_BLASTER, 60 },
    { "Net Gun (+8)", 300, FX_WEAPON, W_NETGUN, 8 },        { "Net refill x8", 60, FX_AMMO, W_NETGUN, 8 },
    { "Confetti Launcher (+5)", 450, FX_WEAPON, W_CONFETTI, 5 }, { "Confetti refill x5", 120, FX_AMMO, W_CONFETTI, 5 },
    { "Snack bar (+40 health)", 15, FX_HEAL, 40, 0 },
};
static const Service kSvcSplash[] = {
    { "Slugger Bat", 110, FX_WEAPON, W_BAT, 0 },           { "Zap Baton", 240, FX_WEAPON, W_BATON, 0 },
    { "Splash Blaster (+60)", 170, FX_WEAPON, W_BLASTER, 60 }, { "Blaster refill x60", 35, FX_AMMO, W_BLASTER, 60 },
    { "Net Gun (+8)", 280, FX_WEAPON, W_NETGUN, 8 },        { "Net refill x8", 55, FX_AMMO, W_NETGUN, 8 },
    { "Confetti refill x5", 110, FX_AMMO, W_CONFETTI, 5 },
};
static const Service kSvcClinic[]  = { { "Full patch-up", 50, FX_HEALFULL, 0, 0 }, { "First-aid kit (+30 health)", 15, FX_HEAL, 30, 0 } };
static const Service kSvcSpray[]   = { { "Respray + repair + lose the heat", 100, FX_INFO, 0, 0 } };
static const Service kSvcPolice[]  = { { "Pay off your wanted level", 150, FX_CLEARHEAT, 0, 0 } };
static const Service kSvcCasino[]  = { { "Hi-Lo table: $25 / $50 / $100", 0, FX_INFO, 1, 0 } };
static const Service kSvcBank[]    = {
    { "Deposit $100", 0, FX_DEPOSIT, 100, 0 }, { "Deposit $500", 0, FX_DEPOSIT, 500, 0 }, { "Deposit everything", 0, FX_DEPOSIT, 0, 0 },
    { "Withdraw $100", 0, FX_WITHDRAW, 100, 0 }, { "Withdraw $500", 0, FX_WITHDRAW, 500, 0 }, { "Withdraw everything", 0, FX_WITHDRAW, 0, 0 },
};
static const Service kSvcAtm[]     = { { "Deposit $100 ($2 fee)", 0, FX_DEPOSIT, 100, 2 }, { "Withdraw $100 ($2 fee)", 0, FX_WITHDRAW, 100, 2 },
                                       { "Withdraw $500 ($2 fee)", 0, FX_WITHDRAW, 500, 2 } };
static const Service kSvcPearl[]   = { { "Dragon Broth (+60 health)", 12, FX_HEAL, 60, 0 }, { "Pork buns (+25 health)", 5, FX_HEAL, 25, 0 },
                                       { "Jasmine tea (stamina)", 3, FX_STAMINA, 0, 0 }, { "Ask Pearl about work", 0, FX_MISSIONINFO, 0, 0 } };
static const Service kSvcHQ[]      = { { "Knock on the office door", 0, FX_MISSIONINFO, 0, 0 } };
static const Service kSvcScrap[]   = { { "Read the sign", 0, FX_INFO, 2, 0 } };
static const Service kSvcDock[]    = { { "Rent the Skipper speedboat", 50, FX_RENTBOAT, 0, 0 } };
static const Service kSvcRace[]    = { { "$100 entry, $500 prize", 0, FX_INFO, 3, 0 } };
static const Service kSvcDepot[]   = { { "Start a courier run", 0, FX_GIG, GIG_COURIER, 0 }, { "Ask Dot about work", 0, FX_MISSIONINFO, 0, 0 } };
static const Service kSvcSafe[]    = { { "Save game (full heal)", 0, FX_SAVE, 0, 0 }, { "Sleep until 8:00", 0, FX_SLEEP, 0, 0 } };
static const Service kSvcClothes[] = {
    { "Jacket: Fire red", 60, FX_JACKET, 0, 0 },  { "Jacket: Navy", 60, FX_JACKET, 1, 0 },     { "Jacket: Forest", 60, FX_JACKET, 2, 0 },
    { "Jacket: Mustard", 80, FX_JACKET, 3, 0 },   { "Jacket: Violet", 80, FX_JACKET, 4, 0 },   { "Jacket: Midnight", 90, FX_JACKET, 5, 0 },
    { "Jacket: Bubblegum", 90, FX_JACKET, 6, 0 }, { "Jacket: Teal", 90, FX_JACKET, 7, 0 },
    { "Pants: Indigo", 40, FX_PANTS, 11, 0 },     { "Pants: Walnut", 40, FX_PANTS, 12, 0 },    { "Pants: Black", 50, FX_PANTS, 13, 0 },
    { "Pants: Slate", 50, FX_PANTS, 14, 0 },
};
static const Service kSvcBeach[]   = { { "Jacket: Coral", 55, FX_JACKET, 8, 0 }, { "Jacket: Sky", 55, FX_JACKET, 9, 0 }, { "Jacket: Lime", 55, FX_JACKET, 10, 0 },
                                       { "Pants: Sand", 35, FX_PANTS, 15, 0 }, { "Pants: Sailor white", 45, FX_PANTS, 16, 0 } };
static const Service kSvcBarber[]  = { { "Cut + color: Jet black", 25, FX_HAIR, 0, 0 }, { "Cut + color: Chestnut", 25, FX_HAIR, 1, 0 },
                                       { "Cut + color: Blonde", 35, FX_HAIR, 2, 0 }, { "Cut + color: Auburn", 35, FX_HAIR, 3, 0 },
                                       { "Cut + color: Silver", 40, FX_HAIR, 4, 0 }, { "Cut + color: Electric blue", 45, FX_HAIR, 5, 0 },
                                       { "Tattoo (artist booked this month)", 0, FX_INFO, 4, 0 } };
static const Service kSvcCars[]    = { { "Zipline Scoot", 700, FX_BUYCAR, VT_MOTO, 0 }, { "Hoppa Bean", 900, FX_BUYCAR, VT_COMPACT, 0 },
                                       { "Marlow Cruiser", 1400, FX_BUYCAR, VT_SEDAN, 0 }, { "Ridgeback Mule", 1800, FX_BUYCAR, VT_PICKUP, 0 },
                                       { "Volante Stinger", 3500, FX_BUYCAR, VT_SPORTS, 0 } };
static const Service kSvcMods[]    = { { "Street tune (+8% top speed)", 400, FX_TUNE, 0, 0 }, { "Paint: Candy red", 120, FX_PAINT, 0, 0 },
                                       { "Paint: Midnight blue", 120, FX_PAINT, 1, 0 }, { "Paint: Acid lime", 120, FX_PAINT, 2, 0 },
                                       { "Paint: Gold flake", 160, FX_PAINT, 3, 0 }, { "Paint: Pearl white", 140, FX_PAINT, 4, 0 } };
static const Service kSvcRepair[]  = { { "Full repair", 60, FX_REPAIR, 100, 0 }, { "Quick patch (+40%)", 25, FX_REPAIR, 40, 0 } };
static const Service kSvcGas[]     = { { "Car wash (+25% condition)", 15, FX_WASH, 0, 0 }, { "Sandwich (+20 health)", 6, FX_HEAL, 20, 0 },
                                       { "Coffee (stamina)", 4, FX_STAMINA, 0, 0 } };
static const Service kSvcBurger[]  = { { "Double burger (+50 health)", 10, FX_HEAL, 50, 0 }, { "Fries (+20 health)", 4, FX_HEAL, 20, 0 },
                                       { "Milkshake (stamina)", 5, FX_STAMINA, 0, 0 } };
static const Service kSvcPizza[]   = { { "Whole pie (+70 health)", 14, FX_HEAL, 70, 0 }, { "Slice (+25 health)", 4, FX_HEAL, 25, 0 } };
static const Service kSvcTaco[]    = { { "Taco trio (+40 health)", 8, FX_HEAL, 40, 0 }, { "Horchata (stamina)", 3, FX_STAMINA, 0, 0 } };
static const Service kSvcCafe[]    = { { "Club sandwich (+30 health)", 7, FX_HEAL, 30, 0 }, { "Espresso (stamina)", 4, FX_STAMINA, 0, 0 } };
static const Service kSvcStore[]   = { { "Snack bar (+15 health)", 3, FX_HEAL, 15, 0 }, { "Energy drink (stamina)", 4, FX_STAMINA, 0, 0 },
                                       { "Bandages (+30 health)", 9, FX_HEAL, 30, 0 } };
static const Service kSvcPawn[]    = { { "Pawn your watch (+$40)", 0, FX_PAWN, 40, 0 }, { "Used Slugger Bat", 80, FX_WEAPON, W_BAT, 0 } };
static const Service kSvcArcade[]  = { { "Quick Draw ($5 a round)", 5, FX_ARCADE, 0, 0 } };
static const Service kSvcLoft[]    = { { "Buy the loft", 6000, FX_BUYHOME, 0, 0 }, { "Save game (full heal)", 0, FX_SAVE, 0, 0 },
                                       { "Sleep until 8:00", 0, FX_SLEEP, 0, 0 } };
static const Service kSvcBungalow[] = { { "Buy the bungalow", 3500, FX_BUYHOME, 1, 0 }, { "Save game (full heal)", 0, FX_SAVE, 0, 0 },
                                        { "Sleep until 8:00", 0, FX_SLEEP, 0, 0 } };
static const Service kSvcGarage[]  = { { "Bring my stored car out", 0, FX_GARAGECAR, 0, 0 } };
static const Service kSvcTaxi[]    = { { "Hail a cab (fast travel)", 0, FX_TAXI, 0, 0 }, { "Drive taxi fares (side job)", 0, FX_GIG, GIG_TAXI, 0 } };
static const Service kSvcWatch[]   = { { "Join tonight's patrol (side job)", 0, FX_GIG, GIG_WATCH, 0 } };
static const Service kSvcHeli[]    = { { "Sightseeing flight", 120, FX_FLIGHT, 0, 0 } };
static const Service kSvcContact[] = { { "What's the job?", 0, FX_MISSIONINFO, 0, 0 } };

static const char* const kInfo[] = {
    "Drive a car into the Spray Away marker: $100 for paint, repairs and a clean slate.",
    "Hi-Lo: guess if the next card is higher or lower. Ties push.",
    "\"KEEP OUT. THIS MEANS YOU. YES, YOU.\" - the Chrome Gulls",
    "Drive a car into the start gantry to enter. Win the Grand Loop for $500.",
    "The tattoo artist is booked solid this month. Haircuts only.",
};

// ------------------------------------------------------------------ static place specs
typedef struct {
    const char* name;
    u8   cat;
    s8   poi;            // city POI, or -1 = placed in cell (cx, cz) at local (lx, lz)
    s8   cx, cz;
    float lx, lz;
    u8   open, close;
    const char* desc;
    const Service* svc;
    u8   nSvc;
    u8   flags;
    s8   ref;
} Spec;

#define DOOR 34.0f
#define SIDE 13.5f
static const Spec kSpecs[] = {
    // ---- city POIs (existing buildings)
    { "Zippy Parcel Depot", PC_GIG, POI_DEPOT, 0, 0, 0, 0, 6, 22, "Courier dispatch. Dot hands out delivery runs here.", SVN(kSvcDepot), PF_NOSIGN, -1 },
    { "The Kestrel Nest", PC_HOME, POI_SAFEHOUSE, 0, 0, 0, 0, 0, 24, "Your safehouse: save, heal, sleep. Stop a car in the marker to store it.", SVN(kSvcSafe), PF_NOSIGN, -1 },
    { "Vesper Mart", PC_WEAPONS, POI_MART, 0, 0, 0, 0, 8, 22, "Gadgets, gear and questionable toys.", SVN(kSvcMart), PF_NOSIGN, -1 },
    { "Spray Away", PC_MODS, POI_SPRAY, 0, 0, 0, 0, 0, 24, "Drive in: new paint, dents fixed, heat gone. $100.", SVN(kSvcSpray), PF_NOSIGN, -1 },
    { "Sunny Side Clinic", PC_HOSPITAL, POI_CLINIC, 0, 0, 0, 0, 0, 24, "Patch-ups and first aid, day and night.", SVN(kSvcClinic), PF_NOSIGN, -1 },
    { "Vesper PD Precinct 3", PC_POLICE, POI_PRECINCT, 0, 0, 0, 0, 0, 24, "Where nabbed folks end up. Fines can be paid at the desk.", SVN(kSvcPolice), PF_NOSIGN, -1 },
    { "The Lucky Lobster", PC_CASINO, POI_CASINO, 0, 0, 0, 0, 16, 30, "Hi-Lo cards. The house always wins-ish.", SVN(kSvcCasino), PF_NOSIGN | PF_LEGACY_MENU, -1 },
    { "Vesper Savings & Loan", PC_BANK, POI_BANK, 0, 0, 0, 0, 9, 17, "Deposit cash so fines and hospital bills can't touch it.", SVN(kSvcBank), PF_NOSIGN, -1 },
    { "Auntie Pearl's Noodles", PC_FOOD, POI_PEARL, 0, 0, 0, 0, 7, 23, "Best broth on the boardwalk. Pearl has work for you, too.", SVN(kSvcPearl), PF_NOSIGN, -1 },
    { "Tidewater Warehouse 9", PC_LANDMARK, POI_HQ, 0, 0, 0, 0, 0, 24, "Madame Corvina's harbor office. Lenny hangs around too.", SVN(kSvcHQ), PF_NOSIGN, -1 },
    { "Chrome Gulls Scrapyard", PC_LANDMARK, POI_SCRAPYARD, 0, 0, 0, 0, 0, 24, "Gang turf. Keep out unless a job takes you in.", SVN(kSvcScrap), PF_NOSIGN, -1 },
    { "Harbor Pier", PC_DOCK, POI_DOCK, 0, 0, 0, 0, 6, 22, "Boats tie up at the end of the pier. Rentals on the dock.", SVN(kSvcDock), PF_NOSIGN, -1 },
    { "Grand Loop Start", PC_RACE, POI_RACE, 0, 0, 0, 0, 0, 24, "Street race start gantry. Drive in to enter.", SVN(kSvcRace), PF_NOSIGN, -1 },
    // ---- shops and services
    { "Threadline Outfitters", PC_CLOTHES, -1, 14, 12, DOOR, SIDE, 9, 21, "Downtown fashion: new jackets and pants.", SVN(kSvcClothes), 0, -1 },
    { "Boardwalk Threads", PC_CLOTHES, -1, 24, 4, DOOR, SIDE, 9, 20, "Beachwear in loud colors.", SVN(kSvcBeach), 0, -1 },
    { "Fade & Ink", PC_BARBER, -1, 19, 22, DOOR, SIDE, 10, 20, "Haircuts and bold colors. (Tattoos: fully booked.)", SVN(kSvcBarber), 0, -1 },
    { "Splash Zone Supply", PC_WEAPONS, -1, 7, 9, DOOR, SIDE, 8, 20, "Warehouse prices on blasters, nets and bats.", SVN(kSvcSplash), 0, -1 },
    { "Marlow Motors", PC_CARS, -1, 25, 7, DOOR, SIDE, 9, 19, "New cars, delivered to the curb and to your garage.", SVN(kSvcCars), 0, -1 },
    { "Torque Theory Customs", PC_MODS, -1, 5, 15, DOOR, SIDE, 10, 22, "Paint jobs and a street tune. Drive in.", SVN(kSvcMods), 0, -1 },
    { "Patch & Go Auto", PC_REPAIR, -1, 12, 14, DOOR, SIDE, 7, 21, "Dents out, health back. Drive in or walk over.", SVN(kSvcRepair), 0, -1 },
    { "Gull Gas Harbor", PC_GAS, -1, 8, 5, DOOR, SIDE, 0, 24, "Open all night: car wash, sandwiches, coffee.", SVN(kSvcGas), 0, -1 },
    { "Gull Gas Maple", PC_GAS, -1, 27, 16, DOOR, SIDE, 0, 24, "Open all night: car wash, sandwiches, coffee.", SVN(kSvcGas), 0, -1 },
    { "Gull Gas Canal", PC_GAS, -1, 12, 20, DOOR, SIDE, 0, 24, "Open all night: car wash, sandwiches, coffee.", SVN(kSvcGas), 0, -1 },
    { "Boardwalk Burger", PC_FOOD, -1, 19, 4, DOOR, SIDE, 10, 26, "Double burgers and thick shakes by the sea.", SVN(kSvcBurger), 0, -1 },
    { "Slice Society", PC_FOOD, -1, 20, 17, DOOR, SIDE, 11, 25, "Pizza by the slice or by the pie.", SVN(kSvcPizza), 0, -1 },
    { "Taco Tide", PC_FOOD, -1, 23, 9, DOOR, SIDE, 11, 23, "Tacos and horchata.", SVN(kSvcTaco), 0, -1 },
    { "Lantern Hill Cafe", PC_FOOD, -1, 6, 24, DOOR, SIDE, 7, 18, "Park-side sandwiches and strong espresso.", SVN(kSvcCafe), 0, -1 },
    { "Corner Stop Midtown", PC_STORE, -1, 22, 6, DOOR, SIDE, 0, 24, "Never closes. Snacks, drinks, bandages.", SVN(kSvcStore), 0, -1 },
    { "Corner Stop Rustline", PC_STORE, -1, 2, 8, DOOR, SIDE, 0, 24, "Never closes. Snacks, drinks, bandages.", SVN(kSvcStore), 0, -1 },
    { "Corner Stop Maple", PC_STORE, -1, 14, 27, DOOR, SIDE, 0, 24, "Never closes. Snacks, drinks, bandages.", SVN(kSvcStore), 0, -1 },
    { "Second Chance Pawn", PC_PAWN, -1, 9, 13, DOOR, SIDE, 10, 20, "Quick cash for your watch, cheap used bats.", SVN(kSvcPawn), 0, -1 },
    { "Pixel Pier Arcade", PC_ARCADE, -1, 28, 3, DOOR, SIDE, 12, 26, "Quick Draw cabinet: be fast, win cash.", SVN(kSvcArcade), 0, -1 },
    { "Harborview Loft", PC_FORSALE, -1, 2, 5, DOOR, SIDE, 0, 24, "Loft over the docks. Buy it for another safehouse.", SVN(kSvcLoft), 0, 0 },
    { "Maple Hollow Bungalow", PC_FORSALE, -1, 24, 20, DOOR, SIDE, 0, 24, "Quiet street, big porch. Buy it for another safehouse.", SVN(kSvcBungalow), 0, 1 },
    { "Neighborhood Watch Hall", PC_GIG, -1, 23, 14, DOOR, SIDE, 17, 29, "Volunteer patrols every night. Pays in cash.", SVN(kSvcWatch), 0, -1 },
    { "Vesper Sky Tours", PC_HELI, -1, 15, 18, DOOR, SIDE, 9, 21, "Helicopter sightseeing over Port Vesper.", SVN(kSvcHeli), 0, -1 },
    { "Cab Rank Downtown", PC_TAXI, -1, 16, 13, 22.0f, SIDE, 0, 24, "Hail a cab to anywhere you've been, or drive fares.", SVN(kSvcTaxi), 0, -1 },
    { "Cab Rank Midtown", PC_TAXI, -1, 21, 5, 22.0f, SIDE, 0, 24, "Hail a cab to anywhere you've been, or drive fares.", SVN(kSvcTaxi), 0, -1 },
    { "Cab Rank Lantern Hill", PC_TAXI, -1, 8, 21, 22.0f, SIDE, 0, 24, "Hail a cab to anywhere you've been, or drive fares.", SVN(kSvcTaxi), 0, -1 },
    { "Bus: Downtown North", PC_BUS, -1, 13, 10, 22.0f, SIDE, 5, 25, "$5 to any other stop.", NULL, 0, 0, -1 },
    { "Bus: Casino Row", PC_BUS, -1, 17, 18, 22.0f, SIDE, 5, 25, "$5 to any other stop.", NULL, 0, 0, -1 },
    { "Bus: Maple Gate", PC_BUS, -1, 22, 12, 22.0f, SIDE, 5, 25, "$5 to any other stop.", NULL, 0, 0, -1 },
    { "Bus: Maple Hollow", PC_BUS, -1, 26, 22, 22.0f, SIDE, 5, 25, "$5 to any other stop.", NULL, 0, 0, -1 },
    { "Bus: Canal Hill", PC_BUS, -1, 12, 26, 22.0f, SIDE, 5, 25, "$5 to any other stop.", NULL, 0, 0, -1 },
    { "Bus: Lantern Hill", PC_BUS, -1, 4, 20, 22.0f, SIDE, 5, 25, "$5 to any other stop.", NULL, 0, 0, -1 },
    { "Bus: Rustline", PC_BUS, -1, 7, 7, 22.0f, SIDE, 5, 25, "$5 to any other stop.", NULL, 0, 0, -1 },
    { "Bus: East Beach", PC_BUS, -1, 30, 5, 22.0f, SIDE, 5, 25, "$5 to any other stop.", NULL, 0, 0, -1 },
    { "ATM Downtown", PC_ATM, -1, 13, 14, 46.0f, SIDE, 0, 24, "Cash machine.", SVN(kSvcAtm), 0, -1 },
    { "ATM Financial District", PC_ATM, -1, 19, 11, 46.0f, SIDE, 0, 24, "Cash machine.", SVN(kSvcAtm), 0, -1 },
    { "ATM Midtown South", PC_ATM, -1, 17, 23, 46.0f, SIDE, 0, 24, "Cash machine.", SVN(kSvcAtm), 0, -1 },
    { "ATM Maple Hollow", PC_ATM, -1, 26, 13, 46.0f, SIDE, 0, 24, "Cash machine.", SVN(kSvcAtm), 0, -1 },
    { "ATM Rustline", PC_ATM, -1, 5, 6, 46.0f, SIDE, 0, 24, "Cash machine.", SVN(kSvcAtm), 0, -1 },
    { "ATM Boardwalk", PC_ATM, -1, 14, 4, 46.0f, SIDE, 0, 24, "Cash machine.", SVN(kSvcAtm), 0, -1 },
};
#define NUM_SPECS ((int)(sizeof kSpecs / sizeof kSpecs[0]))

// contacts stand next to the door of the place they work from
static const struct { const char* name; s8 poi; float ox, oz; char glyph; s8 firstMission; const char* desc; } kContacts[] = {
    { "Dot", POI_DEPOT, -3.0f, 0.0f, 'D', 0, "Your boss at Zippy Parcel. Means well. Mostly." },
    { "Auntie Pearl", POI_PEARL, 3.0f, 0.0f, 'P', 1, "Runs the noodle shop and half the boardwalk's gossip." },
    { "Lenny Two-Tone", POI_HQ, -3.0f, 0.0f, 'L', 2, "Fast talker. Faster car. Not to be trusted." },
    { "Madame Corvina", POI_HQ, 3.0f, 0.0f, 'C', 6, "Owns the harbor. Wants the rest of the town." },
};
#define NUM_CONTACTS ((int)(sizeof kContacts / sizeof kContacts[0]))

#define MAX_PLACES 160
static Place s_pl[MAX_PLACES];
static int   s_nStatic, s_n;
static int   s_missionSlot, s_markerSlot;
static int   s_poiPlace[POI_COUNT];

// ------------------------------------------------------------------ persistence
#define PLACES_PATH SAVE_DIR "/places.dat"
#define PLACES_TMP  SAVE_DIR "/places.tmp"
#define PL_MAGIC    0x504C4344u
#define PL_VER      1

typedef struct { u8 used, color, pad[2]; float x, z; char name[16]; } MarkerRec;
typedef struct {
    s32 bank;
    u8  homes, valid, pad[2];
    u32 pawnAt;
    u8  discovered[32];      // 256 static places
    u8  explored[128];       // 32 x 32 cells
    u32 nameHash, playSeconds;
} Progress;
typedef struct {
    u32 magic;
    u16 version, size;
    u32 hidden;              // categories hidden on the map
    MarkerRec markers[MAX_MARKERS];
    Progress snap;           // progress at the last game save
    u32 crc;
} PlacesFile;

static PlacesFile s_file;
static Progress   s_prog;    // live progress
static int  s_req = -1, s_near = -1;
static float s_refreshT, s_driveT, s_driveCool, s_toastCool;
static const u32 kMarkerColors[] = { 0xFF4080, 0xFFD040, 0x40E0FF, 0x80FF60, 0xC080FF, 0xFF8040 };
#define NUM_MCOLORS ((int)(sizeof kMarkerColors / sizeof kMarkerColors[0]))

static u32 name_hash(const char* s)
{
    u32 h = 2166136261u;
    while (s && *s) { h ^= (u8)*s++; h *= 16777619u; }
    return h;
}

static bool bit_get(const u8* a, int i) { return (a[i >> 3] >> (i & 7)) & 1; }
static void bit_set(u8* a, int i) { a[i >> 3] |= (u8)(1u << (i & 7)); }

// ------------------------------------------------------------------ build
static Place* add_place(const char* name, u8 cat, V3 pos, const char* desc)
{
    if (s_n >= MAX_PLACES) return NULL;
    Place* p = &s_pl[s_n++];
    memset(p, 0, sizeof *p);
    snprintf(p->name, sizeof p->name, "%s", name);
    p->cat = cat;
    p->pos = v3(pos.x, city_ground_y(pos.x, pos.z), pos.z);
    p->district = (u8)city_district_at(pos.x, pos.z);
    p->desc = desc;
    p->open = 0; p->close = 24;
    p->poi = -1; p->ref = -1;
    p->active = true;
    return p;
}

void places_init(void)
{
    s_n = 0;
    for (int i = 0; i < POI_COUNT; i++) s_poiPlace[i] = -1;
    for (int i = 0; i < NUM_SPECS; i++) {
        const Spec* sp = &kSpecs[i];
        V3 pos = sp->poi >= 0 ? city_poi_door(sp->poi) : v3(sp->cx * CELL + sp->lx, 0, sp->cz * CELL + sp->lz);
        Place* p = add_place(sp->name, sp->cat, pos, sp->desc);
        if (!p) break;
        p->open = sp->open; p->close = sp->close;
        p->svc = sp->svc; p->nSvc = sp->nSvc;
        p->flags = sp->flags;
        p->poi = sp->poi;
        p->ref = sp->ref;
        if (sp->poi >= 0) s_poiPlace[sp->poi] = s_n - 1;
    }
    for (int i = 0; i < NUM_CONTACTS; i++) {
        V3 d = city_poi_door(kContacts[i].poi);
        Place* p = add_place(kContacts[i].name, PC_CONTACT, v3(d.x + kContacts[i].ox, 0, d.z + kContacts[i].oz), kContacts[i].desc);
        if (!p) break;
        p->glyph = kContacts[i].glyph;
        p->ref = (s8)i;
        p->svc = kSvcContact; p->nSvc = 1;
        p->flags = PF_NOSIGN;
    }
    // the safehouse garage sits on the curb in front of the Kestrel Nest
    {
        V3 d = city_poi_door(POI_SAFEHOUSE);
        Place* p = add_place("Kestrel Nest Garage", PC_GARAGE, v3(d.x - 10.5f, 0, d.z - 8.0f), "Where your stored car waits.");
        if (p) { p->svc = kSvcGarage; p->nSvc = 1; p->flags = PF_NOSIGN; }
    }
    for (int i = 0; i < city_ramp_count(); i++) {
        const Ramp* r = city_ramp(i);
        char nm[28];
        snprintf(nm, sizeof nm, "Stunt jump %d", i + 1);
        Place* p = add_place(nm, PC_JUMP, v3((r->x0 + r->x1) * 0.5f, 0, (r->z0 + r->z1) * 0.5f),
                             "Hit the ramp fast in a car. Unique jumps pay out.");
        if (p) { p->ref = (s8)i; p->flags = PF_NOSIGN; }
    }
    for (int i = 0; i < NUM_TAPES; i++) {
        char nm[28];
        snprintf(nm, sizeof nm, "Lost mixtape %d", i + 1);
        Place* p = add_place(nm, PC_TAPE, side_tape_pos(i), "A hidden cassette. Find all 20 for a prize.");
        if (p) { p->ref = (s8)i; p->flags = PF_NOSIGN; }
    }
    s_nStatic = s_n;
    // fixed dynamic tail: next story mission + the player's markers
    s_missionSlot = s_n;
    Place* m = add_place("Next story mission", PC_MISSION, v3(0, 0, 0), "Walk into the marker to start.");
    if (m) { m->flags = PF_NOSIGN | PF_DYNAMIC; m->active = false; }
    s_markerSlot = s_n;
    for (int i = 0; i < MAX_MARKERS; i++) {
        Place* p = add_place("Marker", PC_MARKER, v3(0, 0, 0), "A pin you placed on the map.");
        if (p) { p->ref = (s8)i; p->flags = PF_NOSIGN | PF_DYNAMIC; p->active = false; }
    }
    places_refresh();
    LOGI("places: %d static, %d slots", s_nStatic, s_n);
}

void places_refresh(void)
{
    if (s_n == 0) return;
    Place* m = &s_pl[s_missionSlot];
    int next = mission_next();
    m->active = next >= 0 && !mission_active();
    if (m->active) {
        V3 p = mission_start_pos(next);
        m->pos = v3(p.x, city_ground_y(p.x, p.z), p.z);
        m->district = (u8)city_district_at(p.x, p.z);
        snprintf(m->name, sizeof m->name, "%s", g_missions[next].name);
        m->desc = g_missions[next].blurb;
        m->color = g_missions[next].color;
    }
    for (int i = 0; i < MAX_MARKERS; i++) {
        Place* p = &s_pl[s_markerSlot + i];
        const MarkerRec* r = &s_file.markers[i];
        p->active = r->used != 0;
        if (!p->active) continue;
        p->pos = v3(r->x, city_ground_y(r->x, r->z), r->z);
        p->district = (u8)city_district_at(r->x, r->z);
        snprintf(p->name, sizeof p->name, "%s", r->name[0] ? r->name : "Marker");
        p->color = kMarkerColors[r->color % NUM_MCOLORS];
        p->glyph = (char)(i < 9 ? '1' + i : '0');
    }
}

int places_count(void) { return s_n; }
const Place* place_get(int i) { return (i >= 0 && i < s_n) ? &s_pl[i] : NULL; }
const CategoryDef* place_cat(int c) { return &kCat[c >= 0 && c < PC_COUNT ? c : PC_LANDMARK]; }
int places_for_poi(int poi) { return (poi >= 0 && poi < POI_COUNT) ? s_poiPlace[poi] : -1; }
int place_marker_index(int m) { return (m >= 0 && m < MAX_MARKERS) ? s_markerSlot + m : -1; }
int place_mission_index(void) { return s_missionSlot; }

// ------------------------------------------------------------------ state
bool place_open_now(const Place* p)
{
    if (!p || p->close - p->open >= 24) return true;
    float t = g.timeOfDay;
    return (t >= p->open && t < p->close) || (t + 24.0f >= p->open && t + 24.0f < p->close);
}

void place_hours_text(const Place* p, char* out, int n)
{
    if (!p || p->close - p->open >= 24) { snprintf(out, n, "Open 24 hours"); return; }
    snprintf(out, n, "%02d:00 - %02d:00", p->open % 24, p->close % 24);
}

bool place_discovered(int i)
{
    if (i < 0 || i >= s_n) return false;
    if (i >= s_nStatic) return true;
    return bit_get(s_prog.discovered, i);
}

bool place_owned(int i)
{
    const Place* p = place_get(i);
    if (!p) return false;
    if (p->cat == PC_HOME || p->cat == PC_GARAGE) return true;
    if (p->cat == PC_FORSALE && p->ref >= 0) return (s_prog.homes >> p->ref) & 1;
    return false;
}

bool place_locked(int i)
{
    const Place* p = place_get(i);
    if (!p) return false;
    if (p->cat == PC_CONTACT && p->ref >= 0) return g.storyDone < (u8)kContacts[p->ref].firstMission;
    return false;
}

bool place_done(int i)
{
    const Place* p = place_get(i);
    if (!p) return false;
    if (p->cat == PC_JUMP && p->ref >= 0) return (g.jumps >> p->ref) & 1;
    if (p->cat == PC_TAPE && p->ref >= 0) return side_tape_taken(p->ref);
    return false;
}

bool place_mission_flag(int i)
{
    const Place* p = place_get(i);
    int next = mission_next();
    if (!p || next < 0 || mission_active()) return false;
    if (p->cat == PC_MISSION) return true;
    if (p->poi >= 0 && p->poi == g_missions[next].poi) return true;
    if (p->cat == PC_CONTACT && p->ref >= 0) return kContacts[p->ref].poi == g_missions[next].poi &&
                                                    strcmp(kContacts[p->ref].name, g_missions[next].giver) == 0;
    return false;
}

bool place_visible(int i)
{
    const Place* p = place_get(i);
    if (!p || !p->active) return false;
    if (!places_cat_shown(p->cat)) return false;
    if (p->cat == PC_TAPE && !place_done(i) && !cfg.showCollectibles) return false;
    return true;
}

bool place_has_menu(int i)
{
    const Place* p = place_get(i);
    if (!p || !p->active) return false;
    if (p->cat == PC_TAPE || p->cat == PC_JUMP || p->cat == PC_MISSION || p->cat == PC_MARKER) return false;
    return p->nSvc > 0 || p->cat == PC_BUS || (p->flags & PF_LEGACY_MENU);
}

u32 place_color(int i)
{
    const Place* p = place_get(i);
    if (!p) return 0xFFFFFF;
    u32 c = p->color ? p->color : kCat[p->cat].color;
    if (place_done(i) || place_locked(i)) c = rgb_lerp(c, 0x707080, 0.6f);
    return c;
}

char place_glyph(int i)
{
    const Place* p = place_get(i);
    if (!p) return '?';
    return p->glyph ? p->glyph : kCat[p->cat].glyph;
}

// ------------------------------------------------------------------ filters
bool places_cat_shown(int c) { return c >= 0 && c < PC_COUNT && !((s_file.hidden >> c) & 1); }
void places_cat_set(int c, bool shown)
{
    if (c < 0 || c >= PC_COUNT) return;
    if (shown) s_file.hidden &= ~(1u << c); else s_file.hidden |= 1u << c;
}
void places_cat_all(bool shown) { s_file.hidden = shown ? 0 : 0xFFFFFFFFu; }

// ------------------------------------------------------------------ markers
bool marker_used(int m) { return m >= 0 && m < MAX_MARKERS && s_file.markers[m].used; }
int marker_add(float x, float z)
{
    for (int m = 0; m < MAX_MARKERS; m++) {
        MarkerRec* r = &s_file.markers[m];
        if (r->used) continue;
        memset(r, 0, sizeof *r);
        r->used = 1;
        r->color = (u8)(m % NUM_MCOLORS);
        r->x = clampf(x, 4.0f, WORLD_MAX - 4.0f);
        r->z = clampf(z, 4.0f, WORLD_MAX - 4.0f);
        snprintf(r->name, sizeof r->name, "Marker %d", m + 1);
        places_refresh();
        return m;
    }
    return -1;
}
void marker_remove(int m) { if (marker_used(m)) { s_file.markers[m].used = 0; places_refresh(); } }
void marker_rename(int m, const char* name)
{
    if (!marker_used(m) || !name || !name[0]) return;
    snprintf(s_file.markers[m].name, sizeof s_file.markers[m].name, "%s", name);
    places_refresh();
}
void marker_cycle_color(int m)
{
    if (!marker_used(m)) return;
    s_file.markers[m].color = (u8)((s_file.markers[m].color + 1) % NUM_MCOLORS);
    places_refresh();
}
u32 marker_color(int m) { return marker_used(m) ? kMarkerColors[s_file.markers[m].color % NUM_MCOLORS] : 0x808080; }
const char* marker_name(int m) { return marker_used(m) ? s_file.markers[m].name : ""; }
V3 marker_pos(int m) { return marker_used(m) ? v3(s_file.markers[m].x, 0, s_file.markers[m].z) : v3(0, 0, 0); }

s32 bank_balance(void) { return s_prog.bank; }

bool places_save_point(V3* out)
{
    for (int i = 0; i < s_nStatic; i++) {
        const Place* p = &s_pl[i];
        if ((p->cat != PC_HOME && p->cat != PC_FORSALE) || !place_owned(i)) continue;
        if (dist2d_sq(p->pos, g.pl.pos) < 12.0f * 12.0f) { *out = p->pos; return true; }
    }
    return false;
}
int home_price(int home) { return home == 0 ? kSvcLoft[0].price : kSvcBungalow[0].price; }

bool places_cell_explored(int cx, int cz)
{
    if (cx < 0 || cz < 0 || cx >= GRID || cz >= GRID) return true;
    return bit_get(s_prog.explored, cz * GRID + cx);
}

// ------------------------------------------------------------------ persistence
static void file_defaults(void)
{
    memset(&s_file, 0, sizeof s_file);
}

void places_load(void)
{
    file_defaults();
    memset(&s_prog, 0, sizeof s_prog);
    FILE* f = fopen(PLACES_PATH, "rb");
    if (!f) return;
    PlacesFile t;
    size_t r = fread(&t, 1, sizeof t, f);
    fclose(f);
    if (r != sizeof t || t.magic != PL_MAGIC || t.version != PL_VER || t.size != sizeof t ||
        t.crc != crc32_calc(&t, offsetof(PlacesFile, crc))) {
        LOGW("places.dat invalid, using defaults");
        return;
    }
    s_file = t;
    for (int m = 0; m < MAX_MARKERS; m++) s_file.markers[m].name[sizeof s_file.markers[m].name - 1] = 0;
}

void places_write(void)
{
    s_file.magic = PL_MAGIC;
    s_file.version = PL_VER;
    s_file.size = sizeof s_file;
    s_file.crc = crc32_calc(&s_file, offsetof(PlacesFile, crc));
    mkdir("sdmc:/3ds", 0777);
    mkdir(SAVE_DIR, 0777);
    FILE* f = fopen(PLACES_TMP, "wb");
    if (!f) { LOGW("places: cannot write"); return; }
    size_t w = fwrite(&s_file, 1, sizeof s_file, f);
    int e = fclose(f);
    if (w != sizeof s_file || e != 0) { LOGW("places: short write"); return; }
    remove(PLACES_PATH);
    if (rename(PLACES_TMP, PLACES_PATH) != 0) LOGW("places: rename failed");
    places_refresh();
}

void places_on_new_game(void)
{
    memset(&s_prog, 0, sizeof s_prog);
    s_req = -1;
}

void places_on_load(void)
{
    memset(&s_prog, 0, sizeof s_prog);
    const Progress* sn = &s_file.snap;
    if (sn->valid && sn->nameHash == name_hash(g.pl.name) && sn->playSeconds == g.playSeconds) s_prog = *sn;
    else if (sn->valid) LOGI("places: progress snapshot belongs to another save; starting fresh");
    s_req = -1;
}

void places_on_save(void)
{
    s_prog.valid = 1;
    s_prog.nameHash = name_hash(g.pl.name);
    s_prog.playSeconds = g.playSeconds;
    s_file.snap = s_prog;
    places_write();
}

// ------------------------------------------------------------------ gameplay
int places_request(void) { int r = s_req; s_req = -1; return r; }
int places_prompt(void) { return s_near; }

static bool vehicle_service(const Place* p)
{
    return p->cat == PC_MODS || p->cat == PC_REPAIR || p->cat == PC_GAS;
}

void places_update(float dt)
{
    if (s_n == 0) return;
    s_refreshT -= dt;
    if (s_refreshT <= 0) { s_refreshT = 1.0f; places_refresh(); }
    if (s_toastCool > 0) s_toastCool -= dt;
    if (s_driveCool > 0) s_driveCool -= dt;
    V3 pp = g.pl.pos;
    // explored cells (fog of war): the player's cell and its neighbors
    int pcx = (int)floorf(pp.x / CELL), pcz = (int)floorf(pp.z / CELL);
    for (int dz = -1; dz <= 1; dz++)
        for (int dx = -1; dx <= 1; dx++) {
            int cx = pcx + dx, cz = pcz + dz;
            if (cx >= 0 && cz >= 0 && cx < GRID && cz < GRID) bit_set(s_prog.explored, cz * GRID + cx);
        }
    // discovery + the nearest usable place
    s_near = -1;
    float bestNear = 2.6f * 2.6f;
    for (int i = 0; i < s_nStatic; i++) {
        const Place* p = &s_pl[i];
        float d2 = dist2d_sq(pp, p->pos);
        if (!bit_get(s_prog.discovered, i) && d2 < 25.0f * 25.0f && p->cat != PC_TAPE) {
            bit_set(s_prog.discovered, i);
            if (!kCat[p->cat].minor && p->cat != PC_JUMP && p->cat != PC_CONTACT && s_toastCool <= 0 && g.time > 2.0f) {
                hud_msg(kCat[p->cat].color, "New place: %s (%s)", p->name, kCat[p->cat].name);
                s_toastCool = 1.2f;
            }
        }
        if (g.pl.state == PL_FOOT && d2 < bestNear && place_has_menu(i)) { bestNear = d2; s_near = i; }
    }
    // walk up and press A (city POIs are routed through side.c and still land here via places_for_poi)
    if (s_near >= 0 && g.pl.interact && s_pl[s_near].poi < 0) { s_req = s_near; g.pl.interact = false; }
    // drive-in services: stop in front of a garage, repair shop or gas station
    if (g.pl.state == PL_DRIVE && g.pl.veh >= 0 && s_driveCool <= 0) {
        Vehicle* v = &g.veh[g.pl.veh];
        int hit = -1;
        for (int i = 0; i < s_nStatic; i++)
            if (s_pl[i].poi < 0 && vehicle_service(&s_pl[i]) && dist2d_sq(v->pos, s_pl[i].pos) < 10.0f * 10.0f) { hit = i; break; }
        if (hit >= 0 && fabsf(v->speed) < 1.5f) s_driveT += dt; else s_driveT = 0;
        if (s_driveT > 0.6f) { s_driveT = 0; s_driveCool = 6.0f; s_req = hit; }
    }
}

void places_draw(void)
{
    const Cam* c = gfx3d_cam();
    for (int i = 0; i < s_nStatic; i++) {
        const Place* p = &s_pl[i];
        if (p->flags & PF_NOSIGN) continue;
        if (dist2d_sq(p->pos, c->pos) > 55.0f * 55.0f) continue;
        if (!gfx3d_sphere_visible(v3(p->pos.x, p->pos.y + 1.5f, p->pos.z), 2.0f)) continue;
        u32 col = kCat[p->cat].color;
        Mat34 m;
        if (p->cat == PC_ATM) {
            mat34_trs(&m, p->pos, 0, 0, 0, v3(0.7f, 1.5f, 0.5f));
            dyn_box(&m, 0x5A606C, A_SOLID);
            mat34_trs(&m, v3(p->pos.x, p->pos.y + 0.95f, p->pos.z - 0.26f), 0, 0, 0, v3(0.5f, 0.4f, 0.04f));
            dyn_box(&m, col, A_GLOW);
            continue;
        }
        mat34_trs(&m, p->pos, 0, 0, 0, v3(0.1f, 2.6f, 0.1f));
        dyn_box(&m, 0x6A6E78, A_SOLID);
        bool small = kCat[p->cat].minor;
        mat34_trs(&m, v3(p->pos.x, p->pos.y + (small ? 2.0f : 1.9f), p->pos.z), 0, 0, 0,
                  small ? v3(0.6f, 0.45f, 0.08f) : v3(1.1f, 0.7f, 0.1f));
        dyn_box(&m, col, A_GLOW);
    }
}

// ------------------------------------------------------------------ services
int place_service_count(int i)
{
    const Place* p = place_get(i);
    if (!p) return 0;
    if (p->cat == PC_BUS) {
        int n = 0;
        for (int j = 0; j < s_nStatic; j++) if (s_pl[j].cat == PC_BUS && j != i) n++;
        return n;
    }
    return p->nSvc;
}

bool place_service_get(int i, int k, Service* out, char* nameBuf, int nameLen)
{
    const Place* p = place_get(i);
    if (!p || k < 0 || k >= place_service_count(i)) return false;
    if (p->cat == PC_BUS) {
        int n = 0;
        for (int j = 0; j < s_nStatic; j++) {
            if (s_pl[j].cat != PC_BUS || j == i) continue;
            if (n == k) {
                const char* nm = s_pl[j].name;
                if (strncmp(nm, "Bus: ", 5) == 0) nm += 5;
                snprintf(nameBuf, nameLen, "Ride to %s", nm);
                out->name = nameBuf;
                out->price = 5;
                out->fx = FX_BUSTO;
                out->a = (s16)j;
                out->b = 0;
                return true;
            }
            n++;
        }
        return false;
    }
    *out = p->svc[k];
    if (nameBuf && nameLen > 0) snprintf(nameBuf, nameLen, "%s", out->name);
    return true;
}

const char* place_service_hint(int i, int k)
{
    Service s;
    char nb[48];
    if (!place_service_get(i, k, &s, nb, sizeof nb)) return "";
    switch (s.fx) {
        case FX_INFO:        return kInfo[clampi(s.a, 0, (int)(sizeof kInfo / sizeof kInfo[0]) - 1)];
        case FX_HEAL:        return "Restores health right away.";
        case FX_HEALFULL:    return "Back to full health.";
        case FX_STAMINA:     return "Refills your sprint stamina.";
        case FX_JACKET:      return "Changes your jacket color.";
        case FX_PANTS:       return "Changes your pants color.";
        case FX_HAIR:        return "Changes your hair color.";
        case FX_WEAPON:      return "Adds the weapon to your D-pad weapon list.";
        case FX_AMMO:        return "Ammo for a weapon you already own.";
        case FX_BUYCAR:      return "Parked out front, and stored in your safehouse garage.";
        case FX_TUNE:        return "Your car (driven in or parked nearby): +8% top speed.";
        case FX_PAINT:       return "New paint on your car (driven in or parked nearby).";
        case FX_REPAIR:      return "Repairs your car (driven in or parked nearby).";
        case FX_WASH:        return "Cleans and fixes up your car a little.";
        case FX_PAWN:        return "Free cash, once every 10 minutes of play.";
        case FX_DEPOSIT:     return "Banked cash is safe from fines and hospital bills.";
        case FX_WITHDRAW:    return "Take cash out of your account.";
        case FX_RENTBOAT:    return "A speedboat waits at the end of the pier.";
        case FX_FLIGHT:      return "A helicopter loop over the whole city.";
        case FX_CLEARHEAT:   return "$150 per wanted star.";
        case FX_BUYHOME:     return "Another place to save, heal and sleep.";
        case FX_SAVE:        return "Saves your game and heals you.";
        case FX_SLEEP:       return "Skip to 8:00, heal and lose the heat.";
        case FX_ARCADE:      return "Press A the moment the light turns green.";
        case FX_GIG:         return "Starts the side job right away.";
        case FX_MISSIONINFO: return "Hear about the next story job.";
        case FX_GARAGECAR:   return "Your stored car rolls out to the curb.";
        case FX_TAXI:        return "Pick any place you've been on the map.";
        case FX_BUSTO:       return "A short ride, then you step off at the stop.";
        default:             return "";
    }
}

static Vehicle* service_vehicle(void)
{
    if (g.pl.state == PL_DRIVE && g.pl.veh >= 0) return &g.veh[g.pl.veh];
    Vehicle* best = NULL;
    float bd = 16.0f * 16.0f;
    for (int i = 0; i < MAX_VEH; i++) {
        Vehicle* v = &g.veh[i];
        if (!v->active || v->wrecked || v->hasDriver) continue;
        const VehDef* d = veh_def(v->type);
        if (d->air || d->water) continue;
        float d2 = dist2d_sq(v->pos, g.pl.pos);
        if (d2 < bd) { bd = d2; best = v; }
    }
    return best;
}

static bool pay(int price, char* msg, int n)
{
    if (price <= 0) return true;
    if (g.pl.cash < price) {
        snprintf(msg, n, "Not enough cash: that's $%d.", price);
        audio_sfx(SFX_FAIL, 0.6f, 0);
        return false;
    }
    game_add_cash(-price, true);
    audio_sfx(SFX_COIN, 1.0f, 0);
    return true;
}

static bool busy(char* msg, int n)
{
    if (mission_active()) { snprintf(msg, n, "Finish your mission first."); return true; }
    return false;
}

static void spawn_owned_car(int type, V3 pos, float yaw)
{
    int vi = vehicle_spawn(type, pos, yaw, AI_PARKED);
    if (vi >= 0) { g.veh[vi].mission = true; g.veh[vi].hasDriver = false; }
}

bool place_service_buy(int i, int k, char* msg, int msgLen, bool* closeMenu)
{
    *closeMenu = false;
    msg[0] = 0;
    const Place* p = place_get(i);
    Service s;
    char nb[48];
    if (!p || !place_service_get(i, k, &s, nb, sizeof nb)) return false;
    if (!place_open_now(p)) {
        char h[24];
        place_hours_text(p, h, sizeof h);
        snprintf(msg, msgLen, "Closed right now. Hours: %s.", h);
        return false;
    }
    Player* pl = &g.pl;
    switch (s.fx) {
        case FX_INFO:
            snprintf(msg, msgLen, "%s", place_service_hint(i, k));
            return true;
        case FX_HEAL:
            if (pl->hp >= pl->maxHp) { snprintf(msg, msgLen, "You're already at full health."); return false; }
            if (!pay(s.price, msg, msgLen)) return false;
            player_heal((float)s.a);
            snprintf(msg, msgLen, "Mmm. +%d health.", s.a);
            return true;
        case FX_HEALFULL:
            if (pl->hp >= pl->maxHp) { snprintf(msg, msgLen, "You're already in great shape!"); return false; }
            if (!pay(s.price, msg, msgLen)) return false;
            pl->hp = pl->maxHp;
            snprintf(msg, msgLen, "All patched up!");
            return true;
        case FX_STAMINA:
            if (pl->stamina >= pl->maxStamina - 0.5f) { snprintf(msg, msgLen, "You're wide awake already."); return false; }
            if (!pay(s.price, msg, msgLen)) return false;
            pl->stamina = pl->maxStamina;
            snprintf(msg, msgLen, "Full of energy.");
            return true;
        case FX_JACKET: case FX_PANTS: case FX_HAIR: {
            u32 c = s.fx == FX_HAIR ? kHairC[clampi(s.a, 0, 5)] : kWear[clampi(s.a, 0, (int)(sizeof kWear / sizeof kWear[0]) - 1)];
            u32* slot = s.fx == FX_JACKET ? &pl->jacket : (s.fx == FX_PANTS ? &pl->pants : &pl->hair);
            if (*slot == c) { snprintf(msg, msgLen, "You're already wearing that."); return false; }
            if (!pay(s.price, msg, msgLen)) return false;
            *slot = c;
            particles_spawn(P_STAR, v3(pl->pos.x, pl->pos.y + 1.6f, pl->pos.z), 6);
            snprintf(msg, msgLen, "Looking sharp!");
            return true;
        }
        case FX_WEAPON: {
            const WeaponDef* w = weapon_def(s.a);
            if ((pl->owned & (1u << s.a)) && !w->ranged) { snprintf(msg, msgLen, "You already own the %s.", w->name); return false; }
            if (!pay(s.price, msg, msgLen)) return false;
            player_give_weapon(s.a, s.b);
            snprintf(msg, msgLen, "%s added. Switch with the D-pad.", w->name);
            return true;
        }
        case FX_AMMO: {
            const WeaponDef* w = weapon_def(s.a);
            if (!(pl->owned & (1u << s.a))) { snprintf(msg, msgLen, "Buy the %s first.", w->name); return false; }
            if (!pay(s.price, msg, msgLen)) return false;
            player_give_weapon(s.a, s.b);
            pl->weapon = s.a;
            snprintf(msg, msgLen, "+%d %s ammo.", s.b, w->name);
            return true;
        }
        case FX_BUYCAR: {
            if (!pay(s.price, msg, msgLen)) return false;
            float oz = floorf(p->pos.z / CELL) * CELL;
            spawn_owned_car(s.a, v3(p->pos.x, 0, oz + LANE_OFF), -PI_F * 0.5f);
            g.garageVeh = (u8)s.a;
            if (!mission_active()) game_save();
            snprintf(msg, msgLen, "The %s %s is yours. It's out front.", veh_def(s.a)->brand, veh_def(s.a)->model);
            hud_big("NEW RIDE", msg, 2.5f, kCat[PC_CARS].color);
            audio_sfx(SFX_PASS, 0.8f, 0);
            *closeMenu = true;
            return true;
        }
        case FX_TUNE: case FX_PAINT: case FX_REPAIR: case FX_WASH: {
            Vehicle* v = service_vehicle();
            if (!v) { snprintf(msg, msgLen, "Drive your car in, or park it right outside."); return false; }
            const VehDef* d = veh_def(v->type);
            if (s.fx == FX_TUNE && v->tuned) { snprintf(msg, msgLen, "This car is already tuned."); return false; }
            if ((s.fx == FX_REPAIR || s.fx == FX_WASH) && v->health >= d->health - 0.5f) { snprintf(msg, msgLen, "Not a scratch on it."); return false; }
            if (s.fx == FX_PAINT && d->fixedPaint) { snprintf(msg, msgLen, "That paint job is part of the deal. Can't change it."); return false; }
            if (!pay(s.price, msg, msgLen)) return false;
            if (s.fx == FX_TUNE) { v->tuned = 1; snprintf(msg, msgLen, "Tuned! Feel that extra pull."); }
            else if (s.fx == FX_PAINT) { v->paint = kPaintC[clampi(s.a, 0, 4)]; snprintf(msg, msgLen, "%s. Gorgeous.", kPaintN[clampi(s.a, 0, 4)]); }
            else if (s.fx == FX_REPAIR) { v->health = minf(d->health, v->health + d->health * s.a / 100.0f); snprintf(msg, msgLen, "Fixed up."); }
            else { v->health = minf(d->health, v->health + d->health * 0.25f); snprintf(msg, msgLen, "Squeaky clean."); }
            particles_spawn(P_STAR, v3(v->pos.x, v->pos.y + 1.5f, v->pos.z), 6);
            return true;
        }
        case FX_PAWN:
            if (s_prog.pawnAt != 0 && g.playSeconds < s_prog.pawnAt + 600) {
                snprintf(msg, msgLen, "\"Come back in %d min.\"", (int)((s_prog.pawnAt + 600 - g.playSeconds) / 60) + 1);
                return false;
            }
            s_prog.pawnAt = g.playSeconds ? g.playSeconds : 1;
            game_add_cash(s.a, true);
            audio_sfx(SFX_COIN, 1.0f, 0);
            snprintf(msg, msgLen, "\"Nice watch. Here's $%d.\"", s.a);
            return true;
        case FX_DEPOSIT: {
            int amt = s.a > 0 ? s.a : pl->cash - s.b;
            if (amt <= 0 || pl->cash < amt + s.b) { snprintf(msg, msgLen, "Not enough cash on you."); return false; }
            game_add_cash(-(amt + s.b), false);
            s_prog.bank += amt;
            audio_sfx(SFX_COIN, 0.8f, 0);
            snprintf(msg, msgLen, "Deposited $%d. Balance $%ld.", amt, (long)s_prog.bank);
            return true;
        }
        case FX_WITHDRAW: {
            int amt = s.a > 0 ? s.a : s_prog.bank;
            if (s_prog.bank <= 0) { snprintf(msg, msgLen, "Your account is empty."); return false; }
            if (amt > s_prog.bank) amt = s_prog.bank;
            if (amt <= s.b) { snprintf(msg, msgLen, "That wouldn't even cover the fee."); return false; }
            s_prog.bank -= amt;
            game_add_cash(amt - s.b, false);
            audio_sfx(SFX_COIN, 0.8f, 0);
            snprintf(msg, msgLen, "Withdrew $%d. Balance $%ld.", amt - s.b, (long)s_prog.bank);
            return true;
        }
        case FX_RENTBOAT: {
            V3 e = city_pier_end();
            for (int vi = 0; vi < MAX_VEH; vi++)
                if (g.veh[vi].active && !g.veh[vi].wrecked && g.veh[vi].type == VT_BOAT && dist2d(g.veh[vi].pos, e) < 25.0f) {
                    snprintf(msg, msgLen, "Your boat is waiting at the end of the pier.");
                    return false;
                }
            if (!pay(s.price, msg, msgLen)) return false;
            spawn_owned_car(VT_BOAT, v3(e.x, 0, e.z - 3.0f), PI_F);
            snprintf(msg, msgLen, "The Skipper is tied up at the end of the pier.");
            return true;
        }
        case FX_FLIGHT:
            if (busy(msg, msgLen)) return false;
            if (wanted_stars() > 0) { snprintf(msg, msgLen, "Not while the cops are after you."); return false; }
            if (!pay(s.price, msg, msgLen)) return false;
            camera_tour(16.0f);
            snprintf(msg, msgLen, "Enjoy the view!");
            *closeMenu = true;
            return true;
        case FX_CLEARHEAT: {
            int stars = wanted_stars();
            if (stars <= 0) { snprintf(msg, msgLen, "You're not wanted. Relax."); return false; }
            if (!pay(s.price * stars, msg, msgLen)) return false;
            wanted_clear();
            snprintf(msg, msgLen, "Fine paid. Your record is clean.");
            return true;
        }
        case FX_BUYHOME:
            if ((s_prog.homes >> s.a) & 1) { snprintf(msg, msgLen, "You already own it."); return false; }
            if (!pay(s.price, msg, msgLen)) return false;
            s_prog.homes |= (u8)(1u << s.a);
            if (!mission_active()) game_save();
            snprintf(msg, msgLen, "Welcome home! Save, heal and sleep here now.");
            hud_big("NEW HOME", p->name, 2.5f, kCat[PC_HOME].color);
            audio_sfx(SFX_PASS, 0.8f, 0);
            return true;
        case FX_SAVE: case FX_SLEEP:
            if (!place_owned(i)) { snprintf(msg, msgLen, "Buy the place first."); return false; }
            if (busy(msg, msgLen)) return false;
            pl->hp = pl->maxHp;
            if (s.fx == FX_SAVE) {
                game_save();
                hud_big("GAME SAVED", p->name, 2.0f, kCat[PC_HOME].color);
            } else {
                g.timeOfDay = 8.0f;
                wanted_clear();
                hud_big("GOOD MORNING", "08:00 - rested and ready.", 2.0f, kCat[PC_HOME].color);
            }
            *closeMenu = true;
            return true;
        case FX_ARCADE:
            if (!pay(s.price, msg, msgLen)) return false;
            snprintf(msg, msgLen, "Wait for green...");
            return true;
        case FX_GIG:
            if (busy(msg, msgLen)) return false;
            if (side_active()) { snprintf(msg, msgLen, "Finish your current side job first."); return false; }
            side_start_gig(s.a);
            *closeMenu = true;
            return true;
        case FX_MISSIONINFO: {
            int next = mission_next();
            if (next < 0) { snprintf(msg, msgLen, "\"No more jobs. You run this town now.\""); return true; }
            if (p->cat == PC_CONTACT && p->ref >= 0 && place_locked(i)) { snprintf(msg, msgLen, "\"We haven't met yet. Come back later.\""); return true; }
            snprintf(msg, msgLen, "Next: %s (from %s). %s", g_missions[next].name, g_missions[next].giver, g_missions[next].blurb);
            return true;
        }
        case FX_GARAGECAR: {
            if (g.garageVeh == 0xFF || g.garageVeh >= VT_COUNT) {
                snprintf(msg, msgLen, "Empty. Stop a car in the safehouse marker to store it.");
                return false;
            }
            for (int vi = 0; vi < MAX_VEH; vi++)
                if (g.veh[vi].active && g.veh[vi].type == g.garageVeh && dist2d(g.veh[vi].pos, p->pos) < 30.0f) {
                    snprintf(msg, msgLen, "It's already parked right here.");
                    return false;
                }
            spawn_owned_car(g.garageVeh, p->pos, 0.0f);
            snprintf(msg, msgLen, "Your %s %s rolls out.", veh_def(g.garageVeh)->brand, veh_def(g.garageVeh)->model);
            *closeMenu = true;
            return true;
        }
        case FX_TAXI:
            snprintf(msg, msgLen, "Pick a place you've been to.");
            return true;
        case FX_BUSTO: {
            const Place* d = place_get(s.a);
            if (!d) return false;
            if (busy(msg, msgLen)) return false;
            if (wanted_stars() > 0) { snprintf(msg, msgLen, "The bus won't stop for you while you're wanted."); return false; }
            if (!pay(s.price, msg, msgLen)) return false;
            gps_travel(d->pos, 0, d->name);
            *closeMenu = true;
            return true;
        }
        default: break;
    }
    return false;
}
