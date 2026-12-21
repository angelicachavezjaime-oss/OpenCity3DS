// side.h - side content: hidden tapes (collectibles), stunt jumps, street race
// with rubber-banding AI, gigs (courier, taxi, neighborhood watch), and
// point-of-interest interactions (shops, clinic, paint shop, safehouse).
#pragma once
#include "game.h"

enum { GIG_COURIER, GIG_TAXI, GIG_WATCH, GIG_COUNT };
#define NUM_TAPES 20

void  side_init(void);
void  side_update(float dt);
void  side_draw(void);
bool  side_active(void);
const char* side_objective(void);
float side_timer(void);
void  side_cancel(void);
bool  side_marker(V3* pos, u32* color);
void  side_jump_takeoff(int ramp, V3 pos);
void  side_jump_land(V3 pos, float airTime);
int   side_race_player_cp(void);
int   side_race_rank(void);
bool  side_racing(void);
void  side_start_race(void);
void  side_start_gig(int kind);
const char* side_gig_name(int kind);
V3    side_tape_pos(int i);
bool  side_tape_taken(int i);
int   side_tapes_found(void);
int   side_poi_request(void);   // POI the player pressed A at this frame (-1 = none); consumed
