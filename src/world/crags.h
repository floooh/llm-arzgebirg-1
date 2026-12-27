// LLM maintained
#pragma once
// Large rocks: they cover all steep slopes of the elevation data, and some of them have a name today. Only the shape,
// src/terrain/rocks.c draws them.
#include "world/world.h"

#define CRAG_BLOCKS (5)
#define CRAG_PLANES (10)

typedef struct { vec3_t normal; float dist; } crag_plane_t;

// Several blocks around the same center. Each of them is the space between planes, because rock breaks along its
// joints. A ray from the center only leaves the body once, this makes the mesh simple.
typedef struct {
    vec3_t center;
    vec3_t u, n, v;                 // downhill, up, along the slope
    vec3_t size;                    // half size in these directions
    int seed;
    crag_plane_t planes[CRAG_BLOCKS][CRAG_PLANES];
} crag_body_t;

typedef struct {
    const char* name;               // can be NULL
    int first, num;                 // bodies
    vec3_t center;
    float radius;
} crag_t;

// after landcover_init(), before settlement_free_temp()
void crags_init(void);
int crags_num(void);
const crag_t* crags_get(int index);
const crag_body_t* crags_body(int index);
// normal of the layers, it's the same everywhere. The number is also in terrain/rock.glsl
vec3_t crags_layers(void);
// Distance to the next rock, negative inside, at most 10. Can be too small, but never too large.
float crags_distance(vec3_t pos);
// top of the rock at this position, or 'height' if there's none, or only one which is higher than 'max_y'
float crags_top(float x, float z, float height, float max_y);
// moves a person out of the rocks, returns true if the position has changed
bool crags_push(vec3_t* pos, float radius);
