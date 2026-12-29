// LLM maintained
#pragma once
// Changes the ground while the world is created. The functions for reading it are in world.h.
#include "world/world.h"

typedef enum {
    GROUND_ROAD,        // follows the height of its end points
    GROUND_STREAM,      // the heights are the water level
    GROUND_PAD,         // leveled rectangle, a to b is the center line
    GROUND_DAM,         // the same behind the end of a bridge, the bank of the river doesn't change it
    GROUND_DIG,         // changes the height by ha: ditches and banks with grass
    GROUND_SPOIL,       // the same with bare stones: pits and heaps of a mine
    GROUND_RIDGE,       // a long line on old farm land, higher by ha. Parts of the same line don't add up
} ground_feature_type_t;

typedef struct {
    ground_feature_type_t type;
    vec2_t a, b;
    float ha, hb;       // height at a and b, or how much it changes
    float radius;       // half of the width
    float wear;         // roads, 0 to 1: how much carts and rain have changed them
    float falloff;      // distance until the original terrain is reached
    spoil_t spoil;
} ground_feature_t;

// world_ground_height() and world_ground_info() include the feature immediately
void ground_add(const ground_feature_t* feature);
// world_ground_info() for many points with the same 'z', faster
#define GROUND_MAX_ROW (2048)
void ground_row(const float* x, float z, int num, ground_info_t* out);
