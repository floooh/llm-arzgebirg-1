// LLM maintained
#pragma once
// Finds paths over the terrain, along the known course of a real road. The cost depends on the slope, streams are
// expensive to cross, and existing paths are used again.
#include "world/world.h"

#define PATHS_MAX_POINTS (2048)
// The stone bridge is this much longer than the river is wide, on each side.
#define STONE_BANK (5.2f)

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

typedef struct {
    const vec2_t* points;
    int num;
    float width, hollow;
    bool free;          // finds its own way between the points, otherwise it stays close to the lines between them
    bool join;          // the ends are moved to an existing path, if there is one
    bool is_street, tracks;
} path_desc_t;

void paths_init(void);
// Only the parts which don't exist yet are added. Returns the full path in 'out'.
int paths_find(const path_desc_t* desc, vec2_t* out);
// adds a street without searching
void paths_add_street(const vec2_t* points, int num, float width);
// The road which goes through this position gets this height there, for instance at a gate.
void paths_set_height(vec2_t pos, float height);
// new paths go around this polygon
void paths_block(const vec2_t* points, int num);
// changes the ground, must be called once after all paths were added
void paths_finish(void);
int paths_num(void);
const path_t* paths_get(int index);
const path_point_t* paths_points(void);

typedef struct {
    vec2_t pos, dir;    // direction of the path
    float height, span, width;
    float water;        // height of the river
    float upstream;     // 1: on the right side of 'dir', -1: on the left side
    bool is_stone;
} bridge_t;
// the bridge which is closest to this place is made of stone, must be called before paths_finish()
void paths_stone_bridge(vec2_t pos);
int paths_num_bridges(void);
const bridge_t* paths_bridge(int index);

void paths_free_temp(void);
