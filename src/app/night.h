// LLM maintained
#pragma once
// Only around midnight, and only at one place.
#include "base/common.h"

typedef struct {
    vec3_t eye;
    float yaw;              // where the player looks
    float hour;
    bool is_walking;        // not for somebody who flies
} night_input_t;

void night_init(void);
void night_update(const night_input_t* in, float dt);
// in the scene pass, after everything else
void night_draw(float time);
