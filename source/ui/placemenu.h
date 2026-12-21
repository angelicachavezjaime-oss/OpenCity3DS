// placemenu.h - the menu you get when you walk up to a place and press A (or drive into a
// garage / repair shop / gas station): its services and prices from the places database,
// what each one does, open hours, and the Quick Draw arcade game.
#pragma once
#include <stdbool.h>

void placemenu_open(int place);
bool placemenu_update(float dt);       // false = leave
void placemenu_draw_bottom(void);
const char* placemenu_title(void);     // shown on the top screen
bool placemenu_wants_map(void);        // "hail a cab" picked: open the map in travel mode (consumed)
