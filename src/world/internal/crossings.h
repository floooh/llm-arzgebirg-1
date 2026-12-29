// LLM maintained
#pragma once
// Where a road crosses a river: one straight bridge at a right angle, and no road runs in the water. Only for paths.c,
// before the final courses of the roads are known.
#include "base/common.h"

#define CROSSING_BANK (1.5f)        // a bridge ends this far behind the edge of the water

// a road, with points in the same distance
typedef struct {
    vec2_t* points;
    bool* fixed;                    // points at a bridge, which must not be moved anymore
    const float* width;             // of the road, for each point
    int num;
} course_t;

// after the streams are complete
void crossings_init(void);
void crossings_free(void);
// Moves the points and marks the ones at bridges.
void crossings_straighten(const course_t* course);
// the last part of a creek is inside of the river where it ends
bool crossings_is_mouth(int stream_point);
