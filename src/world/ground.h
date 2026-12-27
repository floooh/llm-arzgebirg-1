// LLM maintained
#pragma once
// The final height of the ground: real elevation data, changed by roads, stream beds and leveled building sites, plus
// small bumps. Everything uses the same function: terrain meshes, plants, buildings and the player.
#include "world/world.h"

typedef enum {
    GROUND_ROAD,        // follows the height of its end points
    GROUND_STREAM,      // the heights are the water level
    GROUND_PAD,         // leveled rectangle, a to b is the center line
    GROUND_DIG,         // changes the height by ha: ditches and banks with grass
    GROUND_SPOIL,       // the same with bare stones: pits and heaps of a mine
} ground_feature_type_t;

typedef struct {
    ground_feature_type_t type;
    vec2_t a, b;
    float ha, hb;       // height at a and b, or how much it changes
    float radius;       // half of the width
    float falloff;      // distance until the original terrain is reached
} ground_feature_t;

typedef struct {
    float height;
    float road;         // distance to the edge of the next road or pad, negative inside, at most GROUND_FAR
    float stream;       // the same for the next stream
    float pad;
    float spoil;        // 0 to 1: bare stones
} ground_info_t;

#define GROUND_FAR (12.0f)

// the feature is visible immediately in the functions below
void ground_add(const ground_feature_t* feature);
float ground_height(float x, float z);
ground_info_t ground_info(float x, float z);
vec3_t ground_normal(float x, float z, float step);
