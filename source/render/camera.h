// camera.h - third-person chase camera (spring arm with building collision),
// D-pad / C-stick orbit, lock-on framing, first-person aim, vehicle FOV kick,
// cinematic shots for missions and the title flyover, and a debug free camera.
#pragma once
#include "render/gfx3d.h"

enum { CAM_FOLLOW, CAM_AIM, CAM_CINE, CAM_FREE, CAM_ORBIT };

void camera_reset(void);
void camera_update(float dt);
void camera_get(Cam* out);
void camera_shake(float amount);
void camera_impulse(float down);       // kick the vertical spring (landings, bumps)
void camera_recenter(void);
void camera_cinematic(V3 pos, V3 target, float seconds);
void camera_orbit(V3 center, float radius, float height, float speed);  // title flyover
void camera_tour(float seconds);       // helicopter loop over the city, then back to the player
bool camera_touring(void);
int  camera_mode(void);
float camera_yaw(void);      // horizontal look direction (for movement relative to camera)
