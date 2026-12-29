// LLM maintained
#pragma once
// Puts buildings on the ground: checks if there's enough space, and levels the ground below them. Also has the parts
// which towns and villages have in common.
#include "world/building.h"
#include "world/internal/coords.h"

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
// returns false if there is no space
bool builder_tree(vec2_t pos, float scale, bool fruit);
// Nothing is plowed here, and no trees grow except the ones from builder_tree(). For orchards and graveyards.
void builder_garden(vec2_t center, float yaw, float hw, float hd);
// A meadow with apple trees in rows and a fence, the gate is on the side of 'dir'. Returns false if there is no space.
bool builder_orchard(vec2_t center, vec2_t dir, float width, float depth);
// Hops in rows, each plant has its own pole.
void builder_hops(vec2_t center, vec2_t dir, float width, float depth);
// a famous linden, with a text on the map
void builder_named_tree(vec2_t pos, float scale, const char* name);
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

// Around the yard of a farm: a fence or a low wall. Leaves out the parts where something else is.
typedef struct {
    building_type_t type;
    building_style_t style;
    float height, thickness;
    vec2_t gate;
    float gap;              // radius of the gate
} enclosure_t;
void builder_enclosure(const vec2_t* points, int num, const enclosure_t* e);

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
