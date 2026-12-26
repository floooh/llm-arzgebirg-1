// LLM maintained
#pragma once
// Decides which tree grows where. Trees are created in square tiles.
#include "vegetation/trees.h"

#define FOREST_TILE (160.0f)
#define FOREST_MAX_TREES (1024)     // per tile

// also the layout of the instance buffer
typedef struct {
    float pos[3];
    uint8_t variant, turn, scale;   // see forest_scale()
    uint8_t rank;                   // trees with a high rank disappear first
} forest_tree_t;

// sorted by rank
int forest_build_tile(int tx, int tz, forest_tree_t* out);

static inline float forest_scale(const forest_tree_t* t) {
    return (float)t->scale * (2.0f / 255.0f);
}
