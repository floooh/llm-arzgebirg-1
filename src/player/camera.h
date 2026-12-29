// LLM maintained
#pragma once
// What is visible: the view of the player, or of the camera moves.
#include "player/player.h"
#include "app/settings.h"

typedef struct {
    vec3_t eye;
    float yaw, pitch;           // radians
    float day, hour, weather, fog;  // see settings.h
    const char* name;           // of the landmark in a camera move (UTF-8) in the current language, or 0
} camera_t;

// 'fade': 1 is a black screen
void camera_update(const player_t* p, const settings_t* s, float dt, float fade);
const camera_t* camera_get(void);
// the space around the eye without anything solid, see render_frame_t
float camera_clearance(void);
// how much brighter the picture is, because the eye gets used to a dark forest
float camera_adaptation(void);
