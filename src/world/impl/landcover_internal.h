// LLM maintained
#pragma once
// Decides what grows where, and creates the maps for landcover.h.
#include "world/world.h"
#include "world/landcover.h"

#define OUTERMAP_CELL (2.0f * OUTER_HALF / OUTERMAP_SIZE)
// Fields and forests at the border are mirrored in a small strip, so that the border isn't visible.
#define MIRROR_START (20.0f)
#define MIRROR_END (120.0f)

// the first half reads the ground, the second half decides what grows there
#define LANDCOVER_NUM_STEPS (128)
void landcover_init(int step);
#define LANDCOVER_NUM_OUTER_STEPS (32)
void landcover_init_outer(int step);
// only the slope from landcover_info(), faster for many positions
float landcover_slope(float x, float z);
