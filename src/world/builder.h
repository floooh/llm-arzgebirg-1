// LLM maintained
#pragma once
// Puts buildings on the ground: checks if there's enough space, and levels the ground below them. Also has the parts
// which towns and villages have in common.
#include "world/settlement.h"

typedef struct {
    building_t b;           // without height
    float margin;           // free space around the building
    float road, stream;     // smallest distance
    float max_slope;        // height difference
    bool no_pad, force;
} site_t;

// starts new random numbers, so that a place doesn't depend on the ones before
void builder_begin(uint32_t seed);
float builder_rnd(float lo, float hi);
// returns 0 if there is no space
building_t* builder_add(const site_t* site);
void builder_prop(building_type_t type, vec2_t pos, float yaw, float w, float d, float h);
void builder_tree(vec2_t pos, float scale, bool fruit);
// removes trees which would grow into a building, some buildings are added after the trees
void builder_finish(void);

typedef struct {
    float height, thickness;
    building_style_t style;
    const vec2_t* gaps;     // for gates
    int num_gaps;
    float gap;              // radius
} wall_t;
// the outside is on the right side
void builder_wall(const vec2_t* points, int num, const wall_t* wall);

typedef struct {
    vec2_t pos, street;
    float size;             // 1.0: 26 m long
    float yard;             // radius of the wall around it, or 0
    bool tower;
} church_t;
// at this position, or at the next one with enough space
bool builder_church(const church_t* church);
// small houses on both sides of a street
void builder_cottages(const vec2_t* points, int num, float spacing);

// polylines
int line_from_utm(const utm_line_t* line, vec2_t* out, int max);
// 'dir' is optional
vec2_t line_at(const vec2_t* points, int num, float dist, vec2_t* dir);
float line_length(const vec2_t* points, int num);
// distance along the line to the point which is closest to p
float line_closest(const vec2_t* points, int num, vec2_t p);

static inline vec3_t flat(vec2_t p) {
    return vec3(p.x, 0.0f, p.y);
}

// so that the front (+z) looks into this direction
static inline float yaw_from_dir(vec2_t dir) {
    return atan2f(dir.x, dir.y);
}

static inline vec2_t offset(vec2_t p, vec2_t dir, float along, vec2_t side, float across) {
    return vec2(p.x + dir.x * along + side.x * across, p.y + dir.y * along + side.y * across);
}
