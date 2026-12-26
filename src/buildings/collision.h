// LLM maintained
#pragma once
// Keeps the player out of the buildings.
#include "base/common.h"

void collision_init(void);
// returns false if there's no free place nearby
bool collision_push(vec3_t* pos, float radius);
// height of the ground or a bridge, but not higher than 'max_y'
float collision_floor(float x, float z, float max_y);
