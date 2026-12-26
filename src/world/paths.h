// LLM maintained
#pragma once
// Finds paths over the terrain. The cost depends on the slope, streams are expensive to cross, and existing
// paths are used again.
#include "world/world.h"

#define PATHS_MAX_POINTS (2048)

typedef struct {
    vec2_t pos;
    float height;
} path_point_t;

typedef struct {
    int first, num;
    float width;
    bool is_street;     // in the middle of a village
} path_t;

typedef struct {
    vec2_t from, to;
    float width;
    float valley;       // prefers low ground: 0 (off) to 1
    bool is_street;
} path_desc_t;

void paths_init(void);
// Only the parts which don't exist yet are added. Returns the full path in 'out'.
int paths_find(const path_desc_t* desc, vec2_t* out);
// adds a path without searching
void paths_add(const vec2_t* points, int num, float width, bool is_street);
// new paths go around this area
void paths_block(vec2_t center, float radius);
// changes the ground, must be called once after all paths were added
void paths_finish(void);
int paths_num(void);
const path_t* paths_get(int index);
const path_point_t* paths_points(void);

typedef struct {
    vec2_t pos, dir;    // direction of the path
    float height, span, width;
} bridge_t;
int paths_num_bridges(void);
const bridge_t* paths_bridge(int index);

void paths_free_temp(void);
