// LLM maintained
#pragma once
// The real elevation data, see tools/elevation.py
#include "world/world.h"

#define HEIGHTMAP_CELL (WORLD_SIZE / HEIGHTMAP_SIZE)

void heightmap_init(void);
// center of a sample
static inline float heightmap_pos(int i) {
    return ((float)i + 0.5f) * HEIGHTMAP_CELL - WORLD_HALF;
}
