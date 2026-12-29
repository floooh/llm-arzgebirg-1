// LLM maintained
#pragma once
// Walking, running, jumping, and a flying mode.
#include "player/input.h"

typedef struct {
    vec3_t pos;             // of the feet
    vec3_t vel;
    float yaw, pitch;       // radians, yaw 0 is north
    float eye;              // smoothed height of the eyes
    float stride;           // for the movement of the head
    float bob;
    float speed;            // factor
    bool fly, on_ground;
} player_t;

void player_place(player_t* p, float x, float z, float height);
void player_toggle_fly(player_t* p);
void player_update(player_t* p, const input_state_t* in, float dt);
vec3_t player_eye(const player_t* p);
