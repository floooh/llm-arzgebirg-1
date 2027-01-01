// LLM maintained
#pragma once
// A texture atlas with twigs, leaves and grass, and a second one with the direction of each leaf.
#include "procgen/pixels.h"
#include "base/common.h"

#define FOLIAGE_COLUMNS (6)           // both are also in vegetation.glsl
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
    FOLIAGE_TANSY,              // these four grow beside the roads, see "Herbs" in docs/spec/history.md
    FOLIAGE_TOADFLAX,
    FOLIAGE_SCABIOUS,
    FOLIAGE_MUGWORT,
    FOLIAGE_MINT,               // these four grow beside the water, see "Plants beside the water" in the same file
    FOLIAGE_MEADOWSWEET,
    FOLIAGE_ANGELICA,
    FOLIAGE_BALSAM,
    NUM_FOLIAGE_CELLS,          // the texture has room for 36, and plant_t in plants.c for 64
} foliage_cell_t;

// Paints one of the cells. All of them must be painted before the pixels are complete.
void foliage_paint(foliage_cell_t cell);
const char* foliage_name(foliage_cell_t cell);
const pixels_t* foliage_color(void);
// XY: normal, Z: ambient occlusion. Has half of the size
const pixels_t* foliage_normal(void);
// the shapes stay valid
void foliage_free(void);
// texture coordinates in a cell, u and v are 0 to 1, v is 0 at the bottom
vec2_t foliage_uv(foliage_cell_t cell, float u, float v);
// How wide a card must be so that nothing is cut off, 1 is the whole cell. Transparent pixels cost time, too.
typedef struct {
    float two[3];           // for a card with two parts, at the bottom, in the middle and at the top
    float one[2];           // for a single part
} foliage_shape_t;
const foliage_shape_t* foliage_shape(foliage_cell_t cell);
