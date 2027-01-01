// LLM maintained
#pragma once
// Walls, roofs, windows and so on, in the local coordinates of a building. Only for the files which create meshes of
// buildings.
#include "procgen/building.h"
#include "procgen/materials.h"
#include "procgen/impl/wall_side.h"
#include "base/rng.h"

// what is currently built
typedef struct {
    mesh_t* m;                  // one of the next two
    mesh_t *solid, *flat;
    const building_t* b;
    mesh_ground_t ground;
    detail_list_t* details;     // NULL: simple mesh
    rng_t rng, detail_rng;
    bool detail;
} parts_ctx_t;
extern parts_ctx_t ctx;

float rnd(float lo, float hi);
bool chance(float p);
// Before and after random numbers for details: the simple mesh doesn't have them, but the rest must be the same.
void swap_rng(void);
// Between them, everything is flat on a wall, see building_mesh(). The material must be set again after each of them.
void begin_flat(void);
void end_flat(void);
// a material_t, MESH_PLAIN or MESH_WINDOW
void use(int material, uint32_t tint);
// a bit brighter or darker, each building is different
uint32_t shade(uint32_t tint, float range);
// boards and logs without paint get grey
uint32_t old_wood(void);

// Adds it to the list of small things. The frame is its position and rotation, without a scale. Returns the new item,
// so that the caller can change it.
detail_t* add_detail(detail_type_t type, mat44_t frame, vec3_t scale, uint32_t tint);

// height of the terrain below a point
float ground_at(float x, float z);

typedef struct { float x0, x1, y0, y1, z0, z1; } box_t;
#define WALL_AO (0.72f)         // brightness at the bottom of a wall
// four walls without top and bottom
void walls(box_t b);
// (x, y, z) is the middle of the bottom
void block(float x, float y, float z, float w, float h, float d);
// larger, worked stones at the corners, they were also visible when the wall was plastered
void quoins(box_t b);
// a woven fence, on the ground
void wattle(vec2_t from, vec2_t to, float height);
// goes into the ground, because the terrain isn't flat everywhere
void plinth(box_t b, float height);

typedef struct {
    float x0, x1, z0, z1;       // walls
    float y, rise;              // top of the walls, height of the roof above
    float eave, verge;          // how much it extends over the walls: at the sides, and at the gables
    float hip0, hip1;           // at x0 and x1. 0: gable, 1: the roof is sloped down to the walls
    float sag;                  // of the ridge
    float thick;
    material_t material;
    uint32_t tint;
} roof_t;
// the ridge is along x
void roof(const roof_t* r);
// the wall below the roof at both ends, 'ext' is how far it's in front of the wall
void gables(const roof_t* r, material_t material, uint32_t tint, float ext);
// the other side of them, only needed below a roof without walls
void gables_inside(const roof_t* r, material_t material, uint32_t tint);
// height of the surface
float roof_height(const roof_t* r, float z);
// a hole for the smoke with its own small roof, 't' is the position from the eaves (0) to the ridge (1)
void smoke_hole(const roof_t* r, float x, wall_side_t side, float t, float w);
void chimney(float x, float z, float y0, float y1);
// four sided, the ridge is a point
void pyramid(float x, float z, float w, float d, float y, float rise, float over, material_t material, uint32_t tint);

// Windows and doors are this far in front of the wall, but behind the front of their frame. With less, the depth buffer
// can't separate them from the wall in the distance.
#define WINDOW_OFFSET (0.045f)

// A rectangle on a wall. 'u' is the position along the wall, from the left to the right for somebody in front of it.
// (u, y) is the middle of the lower edge.
typedef struct { wall_side_t side; float wall; float u, y, w, h; } opening_t;

vec3_t on_wall(const opening_t* o, float u, float y, float out);
void panel(const opening_t* o, float out);
// a frame of beams around an opening
void frame(const opening_t* o, float size, material_t material, uint32_t tint);
// only with light in the evening if somebody lives there
void window(opening_t o, uint32_t timber, bool is_lit);
void door(opening_t o, uint32_t timber);
// round arch with a stone frame
void arch_door(opening_t o, uint32_t stone);
// two large leaves
void gate_door(opening_t o, uint32_t timber, bool is_open);
// with a pointed arch
void church_window(opening_t o);

// a flat beam on a wall, only the side and the position of 'o' are used
void timber(const opening_t* o, float u0, float y0, float u1, float y1, float size, float out);

// The beams of a half-timbered wall, without the wall behind them. The bits are the fields between two posts.
typedef struct {
    wall_side_t side;
    float wall, u0, u1, y0, y1;
    int fields;
    uint32_t windows, doors;
    float rail;                 // height above y0, windows start here
    float window_h;
    int pattern;                // of the braces, 0 to 2
    uint32_t tint;
} framework_t;
void framework(const framework_t* f);
