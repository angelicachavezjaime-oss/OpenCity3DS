// gps.h - waypoint route guidance and fast travel.
//
// Routes run along the road grid (one node per intersection) with a penalty per turn,
// so directions stay simple. The polyline starts at the player, is drawn on the full
// map, the phone map and the radar, and drives the HUD's turn arrow and ETA. Leaving
// the route for a moment triggers a reroute.
#pragma once
#include "game.h"

enum { TURN_NONE, TURN_STRAIGHT, TURN_LEFT, TURN_RIGHT, TURN_ARRIVE };

void  gps_set(V3 dest, const char* name, u32 color);
void  gps_clear(void);
bool  gps_active(void);
V3    gps_dest(void);
const char* gps_dest_name(void);
u32   gps_color(void);
void  gps_update(float dt);                  // once per game step
int   gps_points(V3* out, int max);          // route from the player to the destination
float gps_remaining(void);                   // meters left
float gps_eta(void);                         // seconds left at the current pace
int   gps_turn(float* distToTurn);           // next maneuver and how far ahead it is
float gps_route_length(V3 from, V3 to);      // road distance, no guidance state touched

// fast travel: fade to black, move the player, fade back in
bool  gps_travel(V3 dest, int fare, const char* name);
bool  gps_traveling(void);                   // true while fading out (gameplay paused)
float gps_travel_veil(void);                 // 0..1 black overlay for both screens
bool  gps_travel_update(float dt);           // true on the frame the player should be moved
void  gps_travel_arrive(float streamRadius); // moves the player, streams the city, pays the fare
