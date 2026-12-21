// combat.h - player attacks (melee arcs, ranged with aim assist), projectiles
// (water blaster, net gun, lobbed confetti launcher), explosions of confetti.
#pragma once
#include "game.h"

void combat_clear(void);
void combat_player_attack(void);
void combat_fire(int weapon, V3 from, V3 dir, int owner);   // owner 0 = player, 1 = enemy
void combat_update(float dt);
void combat_draw(void);
