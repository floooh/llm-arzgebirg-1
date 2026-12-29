// LLM maintained
#pragma once
// Rivers and streams.
#include "base/common.h"

typedef struct {
    vec2_t pos;
    float level;        // height of the water surface
    float width;
} stream_point_t;

typedef struct {
    int first, num;     // points, from the mouth upwards
    float area;         // catchment area at the mouth, in square kilometers of the real terrain
} stream_t;

int streams_num(void);
const stream_t* streams_get(int index);
const stream_point_t* streams_points(void);
int streams_num_points(void);
