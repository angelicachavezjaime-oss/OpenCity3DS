// strings.h - localizable string table.
//
// Every user-facing string of the boot / loading / title flow lives in
// STRING_LIST below (English defaults). strings_load("xx") overrides entries
// from romfs:/lang/xx.txt or sdmc:/3ds/OpenCity3DS/lang/xx.txt, one
// "KEY=Text" per line (KEY = the name without STR_, UTF-8, # starts a comment).
#pragma once
#include <stdbool.h>

#define STRING_LIST(X) \
    X(STUDIO_NAME,   "NOODLE LANTERN") \
    X(STUDIO_SUB,    "G A M E S") \
    X(LEGAL_1,       "Original work. All characters, places and brands are fictional.") \
    X(LEGAL_2,       "Any resemblance to real snow globes is purely coincidental.") \
    X(LEGAL_3,       "Built with devkitPro, libctru, citro3d and citro2d.") \
    X(LEGAL_4,       "Fonts: Bebas Neue, Lato and Barlow Condensed (SIL Open Font License).") \
    X(HEALTH_1,      "Play nice with your eyes:") \
    X(HEALTH_2,      "take a short break every hour, and lower the 3D slider if it feels uncomfortable.") \
    X(PRESS_START,   "PRESS START") \
    X(TOUCH_BEGIN,   "or touch the screen to begin") \
    X(VERSION,       "v1.1  -  R1 text & intro update") \
    X(GAME_TITLE,    "OPEN CITY") \
    X(GAME_BADGE,    "3DS") \
    X(GAME_SUB,      "PORT VESPER") \
    X(GAME_TAGLINE,  "a crime comedy on a very small island") \
    X(SKIP_HINT,     "Press any button to skip") \
    X(LOAD_TITLE,    "LOADING PORT VESPER") \
    X(LOAD_DONE,     "Port Vesper is ready.") \
    X(LOAD_SLOW,     "This is taking longer than usual - is the SD card slow?") \
    X(STAGE_0,       "Renderer") \
    X(STAGE_1,       "Fonts & models") \
    X(STAGE_2,       "City layout") \
    X(STAGE_3,       "Audio") \
    X(STAGE_4,       "Streaming the city") \
    X(STAGE_5,       "Actors") \
    X(LINE_00,       "Warming up the engines...") \
    X(LINE_01,       "Polishing the PICA200 until it squeaks...") \
    X(LINE_02,       "Teaching triangles to behave...") \
    X(LINE_03,       "Calibrating the 3D slider...") \
    X(LINE_04,       "Waxing the vertex buffers...") \
    X(LINE_05,       "Kerning the neon signs...") \
    X(LINE_06,       "Ironing the subtitles...") \
    X(LINE_07,       "Bolting on bumpers...") \
    X(LINE_08,       "Inflating 48 tires...") \
    X(LINE_09,       "Stitching jackets...") \
    X(LINE_10,       "Assembling suspiciously shiny sports cars...") \
    X(LINE_11,       "Surveying 1,024 city blocks...") \
    X(LINE_12,       "Painting the skyline...") \
    X(LINE_13,       "Pouring fresh asphalt...") \
    X(LINE_14,       "Planting palm trees (artificially)...") \
    X(LINE_15,       "Stacking shipping containers...") \
    X(LINE_16,       "Digging the Old Canal...") \
    X(LINE_17,       "Hanging traffic lights...") \
    X(LINE_18,       "Recording honks, poofs and zaps...") \
    X(LINE_19,       "Tuning the radio stations...") \
    X(LINE_20,       "Teaching the DJ when to stop talking...") \
    X(LINE_21,       "Composing synthwave at 118 BPM...") \
    X(LINE_22,       "Bribing the seagulls for silence...") \
    X(LINE_23,       "Streaming downtown...") \
    X(LINE_24,       "Turning on ten thousand windows...") \
    X(LINE_25,       "Sweeping the boardwalk...") \
    X(LINE_26,       "Teaching pedestrians to jaywalk...") \
    X(LINE_27,       "Hiring extras...") \
    X(LINE_28,       "Briefing the police (they're very excited)...") \
    X(LINE_29,       "Feeding the pigeons...") \
    X(LINE_30,       "Hiding mixtapes around town...") \
    X(LINE_31,       "Charging Lenny's phone...") \
    X(LINE_32,       "Reheating Auntie Pearl's broth...") \
    X(LINE_33,       "Rehearsing dramatic dialogue...") \
    X(LINE_34,       "Double-checking the snow globes...") \
    X(LINE_35,       "Sharpening every single letter...") \
    X(LINE_36,       "Convincing the bus to stop at red lights...") \
    X(LINE_37,       "Filing the Chrome Gulls' paperwork...") \
    X(LINE_38,       "Inflating the stunt ramps' egos...") \
    X(LINE_39,       "Folding 200 tiny paper maps...") \
    X(LINE_40,       "Rounding up runaway shopping carts...") \
    X(LINE_41,       "Practicing cartoon pratfalls...") \
    X(LINE_42,       "Negotiating with the lighthouse...") \
    X(LINE_43,       "Giving the sun a pep talk...") \
    X(TIP_00,        "Tap [B] to jump. Hold [B] to sprint - watch the blue stamina bar.") \
    X(TIP_01,        "[DPAD] Left/Right turns the camera. Tap [R] to snap it behind you.") \
    X(TIP_02,        "Hold [R] on foot to aim over your shoulder. Gyro aim is in Options.") \
    X(TIP_03,        "Stop your car in the Spray Away marker to clear your heat.") \
    X(TIP_04,        "Hold [L] to lock on. Tap it again while holding to switch targets.") \
    X(TIP_05,        "Changing cars while nobody is watching knocks off a heat star.") \
    X(TIP_06,        "Twenty pink mixtapes are hidden around Port Vesper.") \
    X(TIP_07,        "Six orange ramps hide stunt jumps. Hit them at full speed.") \
    X(TIP_08,        "Tap PHONE on the [TOUCH] screen for the map, gigs and options.") \
    X(TIP_09,        "In a car, [DPAD] Up/Down changes the radio station.") \
    X(TIP_10,        "[Y] dodge-rolls on foot - perfect against charging bosses.") \
    X(TIP_11,        "Push the 3D slider up for depth; detail drops a little to keep it smooth.") \
    X(TIP_12,        "[START] pauses and opens your phone. [SELECT] opens the map.") \
    X(TIP_13,        "Text too small? Options > Text size.") \
    X(MENU_CONTINUE, "Continue") \
    X(MENU_NEW,      "New Game") \
    X(MENU_OPTIONS,  "Options") \
    X(MENU_CREDITS,  "Credits") \
    X(MISSION_FMT,   "MISSION %02d") \
    X(MISSION_FINAL, "FINAL MISSION") \
    X(GIVER_FMT,     "a job from %s")

#define STR_ENUM(name, text) STR_##name,
typedef enum { STRING_LIST(STR_ENUM) STR_COUNT } StrId;
#undef STR_ENUM

#define STR_LINE_COUNT 44
#define STR_TIP_COUNT  14

const char* S(StrId id);
bool strings_load(const char* lang);
const char* strings_language(void);
