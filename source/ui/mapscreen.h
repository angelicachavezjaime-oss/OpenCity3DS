// mapscreen.h - the full map (SELECT, the bottom-screen MAP button, the phone, taxi stands).
//
// Default layout: the top screen is the map; the bottom screen holds five tabs:
//   INFO     details of the place under the cursor / selected (hours, prices, distance,
//            travel time) with Set Waypoint, Fast Travel and Details, plus zoom / center /
//            swap / pin buttons; dragging on the panel pans the map like a trackpad
//   PLACES   searchable directory of every place, sorted by distance, name or category
//   FILTERS  show or hide each category, fog of war, hidden collectibles
//   LEGEND   every icon shape and color, and what it means
//   PINS     ten named, colored markers of your own (saved)
// "Swap" moves the map to the touch screen (tap icons, drag with momentum) and the
// details to the top.
#pragma once
#include <stdbool.h>

enum { MS_INFO, MS_PLACES, MS_FILTERS, MS_LEGEND, MS_PINS, MS_TABS };

void mapscreen_open(int tab, bool travelMode);
bool mapscreen_update(float dt);            // false = close the map
void mapscreen_draw_top(void);
void mapscreen_draw_bottom(void);
bool mapscreen_covers_top(void);            // the top screen is fully covered (skip the 3D world)

// phone MAP app: a live preview of the same map (A opens the full map)
void mapscreen_phone_update(float dt);
void mapscreen_phone_draw(float x, float y, float w, float h);
