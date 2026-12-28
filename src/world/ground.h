// LLM maintained
#pragma once
// The final height of the ground: real elevation data, changed by roads, stream beds and leveled building sites, plus
// small bumps. Everything uses the same function: terrain meshes, plants, buildings and the player.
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

// What lies on the ground at a mine or a charcoal kiln. Old pits and heaps are covered with grass and trees.
typedef enum { SPOIL_STONE, SPOIL_RED, SPOIL_COAL, SPOIL_SLAG, SPOIL_OLD } spoil_t;

typedef struct {
    ground_feature_type_t type;
    vec2_t a, b;
    float ha, hb;       // height at a and b, or how much it changes
    float radius;       // half of the width
    float wear;         // roads, 0 to 1: how much carts and rain have changed them
    float falloff;      // distance until the original terrain is reached
    spoil_t spoil;
} ground_feature_t;

typedef struct {
    float height;
    // The part of the height which needs vertices with a small distance: ruts, and the banks of streams. Terrain which
    // is drawn with less detail leaves it out.
    float fine;
    float worn;         // 0: grass, 1: bare earth in a rut
    float shore;        // like 'stream', but with the irregular line of the real shore
    float road;         // distance to the edge of the next road or pad, negative inside, at most GROUND_FAR
    float stream;       // the same for the next stream
    float pad;
    float spoil;        // 0 to 1: bare stones
    spoil_t spoil_type;
} ground_info_t;

#define GROUND_FAR (12.0f)
// 'fine' is 0 further away than this from the edge of a road, and from the shore. Terrain with more detail can end here
// without a step.
#define GROUND_FINE_ROAD (1.5f)
#define GROUND_FINE_SHORE (2.5f)

// the feature is visible immediately in the functions below
void ground_add(const ground_feature_t* feature);
float ground_height(float x, float z);
ground_info_t ground_info(float x, float z);
// the same for many points with the same 'z', faster
#define GROUND_MAX_ROW (2048)
void ground_row(const float* x, float z, int num, ground_info_t* out);
vec3_t ground_normal(float x, float z, float step);
