// LLM maintained
#pragma once
// Finds the pieces of the terrain which are hidden behind other terrain.
#include "render/render.h"

#define HORIZON_PARTS (4)           // of a piece, in both directions

// The lowest and highest point of each part. The highest one must include everything which is drawn with the terrain.
typedef struct {
    float lo[HORIZON_PARTS * HORIZON_PARTS], hi[HORIZON_PARTS * HORIZON_PARTS];
} horizon_heights_t;

// a square piece
typedef struct {
    float x, z, size;               // of the corner
    const horizon_heights_t* heights;
    bool hidden;                    // the result
} horizon_item_t;

// For the current view. Pieces which are outside of the picture aren't needed, but may be in the list.
void horizon_find_hidden(horizon_item_t* items, int num);
