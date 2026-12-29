// LLM maintained
#pragma once
// Decides which tree grows where. Trees are created in square tiles.
#include "vegetation/impl/variants.h"

#define FOREST_TILE (160.0f)
#define FOREST_MAX_TREES (1536)     // per tile
#define FOREST_MAX_WIDTH (2.0f)     // also in tree_width() in the shader

// also the layout of the instance buffer
typedef struct {
    float pos[3];
    uint8_t variant, turn, scale;   // see variant_t and forest_scale()
    uint8_t rank;                   // trees with a high rank disappear first
    // No two trees next to each other look the same. The shaders decode this in tree_width() and tree_tint().
    uint8_t tint[3];                // of the leaves
    uint8_t width;                  // see forest_width()
} forest_tree_t;

// sorted by rank
int forest_build_tile(int tx, int tz, forest_tree_t* out);

static inline float forest_scale(const forest_tree_t* t) {
    return (float)t->scale * (2.0f / 255.0f);
}

// relative to the height, negative values are mirrored
static inline float forest_width(const forest_tree_t* t) {
    return (float)t->width * (2.0f * FOREST_MAX_WIDTH / 255.0f) - FOREST_MAX_WIDTH;
}
