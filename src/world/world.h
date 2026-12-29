// LLM maintained
#pragma once
// Coordinates: x is east, y is up, z is south, in meters. The origin is the center of the map.
#include "base/common.h"

#define WORLD_SIZE (10240.0f)
#define WORLD_HALF (0.5f * WORLD_SIZE)
// The surroundings are only for the view, 20 km in each direction.
#define OUTER_HALF (5.0f * WORLD_HALF)

// a real position in ETRS89 / UTM zone 33 in full meters, E 3xxxxx, N 5xxxxxx
vec2_t world_from_utm(int e, int n);
