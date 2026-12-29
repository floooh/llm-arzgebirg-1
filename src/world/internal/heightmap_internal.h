// LLM maintained
#pragma once
// Decodes the elevation data, and the position of its samples.
#include "world/world.h"
#include "world/heightmap.h"

#define HEIGHTMAP_CELL (WORLD_SIZE / HEIGHTMAP_SIZE)

void heightmap_init(void);
// center of a sample
static inline float heightmap_pos(int i) {
    return ((float)i + 0.5f) * HEIGHTMAP_CELL - WORLD_HALF;
}
