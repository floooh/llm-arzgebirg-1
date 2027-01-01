// LLM maintained
#pragma once
// Builds a single building: its type and size, its mesh, and the solid parts of its shape for the collision. It doesn't
// know where the building stands, everything is in local coordinates.
#include "base/common.h"
#include "procgen/detail.h"
#include "procgen/mesh.h"

typedef enum {
    BUILDING_FARMHOUSE,         // STYLE_PLAIN: small, STYLE_TIMBER: rich, with two storeys
    BUILDING_BARN,
    BUILDING_SHED,
    BUILDING_GRANARY,
    BUILDING_SMITHY,
    BUILDING_OVEN,              // for bread, away from the house
    BUILDING_TOWNHOUSE,         // the gable at -x is at the street, with STYLE_PLAIN the long side at +z
    BUILDING_CHURCH,            // small turret on the roof, or STYLE_TOWER. STYLE_TIMBER: with a storey of logs
    BUILDING_ABBEY,             // church of a monastery: no tower, rows of chapels behind the choir
    BUILDING_HALL,              // stone building, or STYLE_TIMBER. STYLE_RANGE and STYLE_PASSAGE: of a monastery
    BUILDING_KEEP,
    BUILDING_TOWER,
    BUILDING_GATE,
    BUILDING_WALL,              // with battlements, or STYLE_PLAIN. STYLE_ROUGH: field stones without mortar
    BUILDING_MILL,              // wheel at the -z side, STYLE_TIMBER: with a hammer
    BUILDING_BRIDGE,
    BUILDING_WEIR,              // logs across a river, x is along the weir, +z is downstream
    BUILDING_KILN,              // charcoal: STYLE_DEFAULT burns, STYLE_TIMBER is only half finished
    BUILDING_MINE,              // roof above a shaft, STYLE_TIMBER: hut of boards, STYLE_TOWER: cone of wood
    BUILDING_ORE,               // a pile of iron ore, STYLE_PLAIN: grey, with tin
    BUILDING_CONE_HUT,          // of the charcoal burners: poles covered with bark and turf
    BUILDING_RUIN,              // walls of a farm house, STYLE_PLAIN: only the foundation, STYLE_TOWER: a chapel
    BUILDING_MONUMENT,          // a column of white marble with an urn
    BUILDING_HEART,             // a large stone in the river
    BUILDING_WELL,
    BUILDING_CROSS,             // of stone at a road, STYLE_TIMBER: large and of wood, in a graveyard
    BUILDING_GRAVE,             // west to east, the head is at -x. See graveyard_mesh.c for the styles
    BUILDING_CHARNEL,           // a small house for the bones from old graves
    BUILDING_GALLOWS,           // the court is at +z. See gallows_mesh.h for the styles
    BUILDING_FENCE,             // two poles, STYLE_PLAIN: pales, STYLE_TIMBER: woven
    BUILDING_STALL,
    BUILDING_WOODPILE,
    BUILDING_HAYSTACK,
    BUILDING_DUNGHEAP,
    BUILDING_GARDEN,            // beds with vegetables and a fence, the gate is at +z. STYLE_PLAIN: herbs
    BUILDING_CLOISTER,          // the walk around the garth. The halls around it are separate, the fountain is at +z
    BUILDING_BREWHOUSE,         // with a malt kiln
    BUILDING_BARRELS,
    BUILDING_BEEHIVES,          // of straw, below a small roof
    BUILDING_CART,
    NUM_BUILDING_TYPES,
} building_type_t;

typedef enum {
    STYLE_DEFAULT,
    STYLE_TOWER,
    STYLE_TIMBER,               // the upper storey is half-timbered
    STYLE_PLAIN,
    STYLE_ROUGH,
    STYLE_STONE,                // the bridge below the castle
    STYLE_RANGE,                // a hall beside a cloister: plastered, with gables, and doors on both sides
    STYLE_PASSAGE,              // the same, with an open passage at HALL_PASSAGE
} building_style_t;

// The ridge of the roof is along the local x axis, the front is at +z. A road over a bridge is also along x.
typedef struct {
    building_type_t type;
    building_style_t style;
    float w, d, h;              // size of the walls, 'h' isn't always in meters, see building_height()
    float drop;                 // walls: height difference between the two ends, bridges: height above the water
    bool simple;                // town houses: in a small town, looks more like a farm house
    bool mirrored;              // houses: the parlour is at +x instead of -x, bridges: the river comes from -z
    uint32_t seed;
} building_t;

// A solid part of a building in local coordinates, nobody can walk through it.
#define BUILDING_MAX_BOXES (16)
typedef struct {
    vec2_t lo, hi;
    float bottom, top;          // relative to the floor of the building, or to the road on a bridge
} building_box_t;

// What is left of the walls of a ruin, in local coordinates.
#define RUIN_THICKNESS (0.65f)
#define RUIN_MAX_WALLS (8)
#define RUIN_DOOR (1.7f)            // width of the gap
typedef struct {
    vec2_t a, b;
    float height;
    float door;                 // position from a to b, 0 to 1. Negative: there's none
    int windows;
    bool gable;
} ruin_wall_t;

// Sizes which the meshes and the solid parts have in common.
#define GATE_WIDTH (3.8f)           // of the passage
#define HALL_PASSAGE (0.14f)        // its position along x, as a part of the length
#define HALL_PASSAGE_WIDTH (2.6f)
#define CHURCH_TOWER (0.52f)        // width of the tower, as a part of the depth of the church
#define ABBEY_TRANSEPT (0.75f)      // half of its length, as a part of the depth of the church
#define ABBEY_NAVE (0.27f)          // half of the width of the high part, also of the transept
#define ABBEY_CHAPELS (3.2f)        // depth of the low row at the east end
#define STONE_PARAPET (0.42f)       // of the stone bridge
#define STONE_BANK (5.2f)           // the bridge is this much longer than the river is wide, on each side
#define STONE_PIER (2.3f)           // in the middle of the river
#define STONE_CUTWATER (2.0f)       // in front of the pier, on the side where the river comes from
#define STONE_BUTTRESS (1.1f)       // the same on the other side, where the pier is as high as the walls
#define GALLOWS_POSTS (3)
#define MILL_WHEEL_X (-0.15f)       // position of the wheel along the wall, as a part of its length
#define MILL_WHEEL_DIST (1.25f)     // from the wall to the middle of the wheel
#define CLOISTER_WALK (3.2f)        // width
#define CLOISTER_WALL (0.45f)       // thickness of the wall with the arches
#define CLOISTER_BAYS (7)           // on each side, the one in the middle is a door
#define CLOISTER_PIER (0.55f)       // between two arches
#define CLOISTER_FOUNTAIN_BAYS (3)  // size of the fountain house
#define CLOISTER_BASIN (1.05f)      // radius

// Adds the building to the mesh, m->transform is its position. With 'details', it has doors, windows and beams, and
// the list gets the small things around it. Everything which is flat on a wall is added to 'flat', because it doesn't
// need a shadow. Both NULL: a simple mesh for the distance.
void building_mesh(mesh_t* m, mesh_t* flat, detail_list_t* details, const building_t* b, mesh_ground_t ground);
// height of the walls in meters
float building_height(const building_t* b);
// Returns 0 if a building isn't solid. 'boxes' needs space for BUILDING_MAX_BOXES.
int building_boxes(const building_t* b, building_box_t* boxes);
// 'walls' needs space for RUIN_MAX_WALLS
int ruin_walls(const building_t* b, ruin_wall_t* walls);
// Height of the road above both ends, the stone bridge is slightly higher in the middle.
float bridge_height(const building_t* b, float x);
bool bridge_has_rails(const building_t* b);
// distance from the middle to the wall which holds the arch on the bank
float stone_bridge_bank(const building_t* b);

// The door of a church in the south, in local coordinates: in the tower, or at the western end of the nave.
static inline vec2_t church_door(const building_t* b) {
    const float half = 0.5f * CHURCH_TOWER * b->d;
    return b->style == STYLE_TOWER ? vec2(-0.5f * b->w + half, half) : vec2(-0.5f * b->w + 2.0f, 0.5f * b->d);
}

// Size of the fountain house in meters. Its walls end at piers of the walk, not in the middle of a window.
static inline float cloister_fountain(const building_t* b) {
    return (float)CLOISTER_FOUNTAIN_BAYS * (b->w - 2.0f * CLOISTER_WALK) / (float)CLOISTER_BAYS;
}

// the posts of the gallows in local coordinates, the first two are in the front
static inline vec2_t gallows_post(const building_t* b, int i) {
    return i == 2 ? vec2(0.0f, -0.4f * b->d) : vec2(i == 0 ? -0.42f * b->w : 0.42f * b->w, 0.36f * b->d);
}
