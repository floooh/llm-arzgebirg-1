// LLM maintained
#pragma once
// The real elevation data, see tools/elevation.py
#include "world/world.h"

#define HEIGHTMAP_SIZE (1024)
#define HEIGHTMAP_CELL (WORLD_SIZE / HEIGHTMAP_SIZE)

void heightmap_init(void);
// meters above the lowest point of the map
float* heightmap_data(void);
// Smooth interpolation. Outside of the map, this is data with a much lower resolution (100 m), up to OUTER_HALF.
float heightmap_sample(float x, float z);
// height above sea level for a world space y coordinate
float heightmap_altitude(float y);

// center of a sample
static inline float heightmap_pos(int i) {
    return ((float)i + 0.5f) * HEIGHTMAP_CELL - WORLD_HALF;
}
