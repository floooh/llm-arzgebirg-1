// LLM maintained
#pragma once
// A texture atlas with twigs, leaves and grass, and a second one with the direction of each leaf.
#include "sokol_gfx.h"
#include "base/common.h"

#define FOLIAGE_COLUMNS (4)
#define FOLIAGE_ROWS (7)              // also in vegetation.glsl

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
    FOLIAGE_KNAPWEED,           // these four bloom in late summer, see "Flowers" in docs/spec/history.md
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
    FOLIAGE_THORN,              // blackthorn and hawthorn
    FOLIAGE_HOP,
    FOLIAGE_HAREBELL,
    FOLIAGE_YARROW,
    FOLIAGE_GOLDENROD,
    NUM_FOLIAGE_CELLS,
} foliage_cell_t;

// call with 0 to FOLIAGE_NUM_STEPS-1
void foliage_init(int step);
const char* foliage_step_name(int step);
#define FOLIAGE_NUM_STEPS (NUM_FOLIAGE_CELLS + 1)
// the normal map is optional, its slot can be -1
void foliage_bind(sg_bindings* bind, int color_slot, int normal_slot, int sampler_slot);
// texture coordinates in a cell, u and v are 0 to 1, v is 0 at the bottom
vec2_t foliage_uv(foliage_cell_t cell, float u, float v);
// How wide a card must be so that nothing is cut off, 1 is the whole cell. Transparent pixels cost time, too.
typedef struct {
    float two[3];           // for a card with two parts, at the bottom, in the middle and at the top
    float one[2];           // for a single part
} foliage_shape_t;
const foliage_shape_t* foliage_shape(foliage_cell_t cell);
