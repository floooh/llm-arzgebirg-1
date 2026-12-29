// LLM maintained
#pragma once
// The real elevation data, see tools/elevation.py. The final ground is in ground.h.
#include "base/common.h"

#define HEIGHTMAP_SIZE (2048)

// meters above the lowest point of the map
const float* heightmap_data(void);
// Smooth interpolation. Outside of the map, this is data with a much lower resolution (100 m), up to OUTER_HALF.
float heightmap_sample(float x, float z);
// height above sea level for a world space y coordinate
float heightmap_altitude(float y);
