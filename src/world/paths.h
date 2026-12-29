// LLM maintained
#pragma once
// Roads and paths.
#include "base/common.h"

typedef struct {
    vec2_t pos;
    float height;
} path_point_t;

typedef struct {
    int first, num;
    float width;
    float hollow;       // how deep it's worn into the ground on slopes
    bool is_street;     // in the middle of a village
    bool tracks;        // several tracks side by side on slopes
    bool is_track;      // one of the additional tracks
} path_t;

int paths_num(void);
const path_t* paths_get(int index);
const path_point_t* paths_points(void);
