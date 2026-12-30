// LLM maintained
#pragma once
// Large rocks: they cover all steep slopes of the elevation data, and some of them have a name today. In stony parts of
// the forest, flat slabs stick out of the ground. Their shape is in procgen/rock.h, and rocks.c in src/terrain/ draws
// them.
#include "procgen/rock.h"

// a group of rocks
typedef struct {
    const char* name;               // can be NULL
    bool is_low;                    // slabs in the forest, nobody sees them from far away
    int first_gneiss, num_gneiss;
    int first_basalt, num_basalt;
    vec3_t center;
    float radius;
} crag_t;

int crags_num(void);
const crag_t* crags_get(int index);
const rock_gneiss_t* crags_gneiss(int index);
const rock_basalt_t* crags_basalt(int index);
// Distance to the next rock, negative inside, at most 10. Can be too small, but never too large.
float crags_distance(vec3_t pos);
// top of the rock at this position, or 'height' if there's none, or only one which is higher than 'max_y'
float crags_top(float x, float z, float height, float max_y);
// moves a person out of the rocks, returns true if the position has changed
bool crags_push(vec3_t* pos, float radius);
