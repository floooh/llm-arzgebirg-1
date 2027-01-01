// LLM maintained
#pragma once
// The final height of the ground: real elevation data, changed by roads, stream beds and leveled building sites, plus
// small bumps. Everything uses the same functions: terrain meshes, plants, buildings and the player.
#include "base/common.h"

// What lies on the ground at a mine or a charcoal kiln. The stones are red at an iron mine, and grey at a tin mine. Old
// pits and heaps are covered with grass and trees.
typedef enum { SPOIL_STONE, SPOIL_RED, SPOIL_GREY, SPOIL_COAL, SPOIL_SLAG, SPOIL_OLD } spoil_t;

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

float ground_height(float x, float z);
ground_info_t ground_info(float x, float z);
// ground_info() for many points with the same 'z', faster
#define GROUND_MAX_ROW (2048)
void ground_row(const float* x, float z, int num, ground_info_t* out);
vec3_t ground_normal(float x, float z, float step);
