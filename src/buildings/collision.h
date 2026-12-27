// LLM maintained
#pragma once
// Keeps the player out of the buildings and rocks.
#include "base/common.h"

void collision_init(void);
// returns false if there's no free place nearby
bool collision_push(vec3_t* pos, float radius);
// Distance to the closest building or rock, but not more than COLLISION_MAX_DISTANCE. Can be too small, but never too large.
#define COLLISION_MAX_DISTANCE (10.0f)
float collision_distance(vec3_t pos);
// height of the ground, a bridge or a rock, but not higher than 'max_y'
float collision_floor(float x, float z, float max_y);
