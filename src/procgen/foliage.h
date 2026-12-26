// LLM maintained
#pragma once
// A texture atlas with twigs, leaves and grass.
#include "sokol_gfx.h"
#include "base/common.h"

#define FOLIAGE_COLUMNS (4)
#define FOLIAGE_ROWS (6)

// The cells of the atlas, everything grows from the middle of the lower edge.
typedef enum {
    FOLIAGE_SPRUCE,
    FOLIAGE_FIR,
    FOLIAGE_BEECH,
    FOLIAGE_OAK,
    FOLIAGE_LINDEN,
    FOLIAGE_ROWAN,
    FOLIAGE_APPLE,
    FOLIAGE_HAZEL,
    FOLIAGE_FERN,
    FOLIAGE_GRASS,
    FOLIAGE_FLOWERS,
    FOLIAGE_RYE,
    FOLIAGE_OATS,
    FOLIAGE_BLUEBERRY,
    FOLIAGE_SEDGE,
    FOLIAGE_DEAD,
    FOLIAGE_MAPLE,
    FOLIAGE_BIRCH,
    FOLIAGE_PINE,
    FOLIAGE_ALDER,
    FOLIAGE_WILLOW,
    FOLIAGE_SALLOW,             // goat willow
    FOLIAGE_ASPEN,
    NUM_FOLIAGE_CELLS,
} foliage_cell_t;

void foliage_init(void);
void foliage_bind(sg_bindings* bind, int view_slot, int sampler_slot);
// texture coordinates in a cell, u and v are 0 to 1, v is 0 at the bottom
vec2_t foliage_uv(foliage_cell_t cell, float u, float v);
