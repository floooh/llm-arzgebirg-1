// LLM maintained
#pragma once
// A single building: its type and size, and the parts of its shape which both the mesh (src/buildings/) and the
// collision need. The rooms of houses are in house.h.
#include "world/world.h"

typedef enum {
    BUILDING_FARMHOUSE,         // STYLE_PLAIN: small, STYLE_TIMBER: rich, with two storeys
    BUILDING_BARN,
    BUILDING_SHED,
    BUILDING_GRANARY,
    BUILDING_SMITHY,
    BUILDING_OVEN,              // for bread, away from the house
    BUILDING_TOWNHOUSE,         // the gable at -x is at the street, with STYLE_PLAIN the long side at +z
    BUILDING_CHURCH,            // small turret on the roof, or STYLE_TOWER. STYLE_TIMBER: with a storey of logs
    BUILDING_ABBEY,             // big church without a tower
    BUILDING_HALL,              // stone building, or STYLE_TIMBER
    BUILDING_KEEP,
    BUILDING_TOWER,
    BUILDING_GATE,
    BUILDING_WALL,              // with battlements, or STYLE_PLAIN. STYLE_ROUGH: field stones without mortar
    BUILDING_MILL,              // wheel at the -z side, STYLE_TIMBER: with a hammer
    BUILDING_BRIDGE,
    BUILDING_WEIR,              // logs across a river, x is along the weir, +z is downstream
    BUILDING_KILN,              // charcoal: STYLE_DEFAULT burns, STYLE_TIMBER is only half finished
    BUILDING_MINE,              // roof above a shaft, STYLE_TIMBER: hut of boards, STYLE_TOWER: cone of wood
    BUILDING_ORE,               // a pile of it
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
} building_style_t;

// The ridge of the roof is along the local x axis, the front is at +z. A road over a bridge is also along x.
typedef struct {
    building_type_t type;
    building_style_t style;
    vec3_t pos;
    float yaw;
    float w, d, h;              // size of the walls in x and z direction, height up to the roof, see building_height()
    float drop;                 // walls: height difference between the two ends, bridges: height above the water
    bool simple;                // town houses: in a small town, looks more like a farm house
    bool mirrored;              // houses: the parlour is at +x instead of -x, bridges: the river comes from -z
    uint32_t seed;
} building_t;

static inline vec2_t building_to_world(const building_t* b, float x, float z) {
    const float c = cosf(b->yaw), s = sinf(b->yaw);
    return vec2(b->pos.x + x * c + z * s, b->pos.z - x * s + z * c);
}

#define STOREY_HEIGHT (2.65f)

// 'h' of a town house is the number of storeys
static inline int townhouse_storeys(const building_t* b) {
    return (int)b->h + (b->h > 2.4f ? 1 : 0);
}

// height of the walls in meters
static inline float building_height(const building_t* b) {
    return b->type == BUILDING_TOWNHOUSE ? (float)townhouse_storeys(b) * STOREY_HEIGHT + 0.2f : b->h;
}

// A solid part of a building in local coordinates, nobody can walk through it.
typedef struct {
    vec2_t lo, hi;
    float bottom, top;          // relative to the position of the building, or to the road on a bridge
} building_box_t;
#define BUILDING_MAX_BOXES (16)
// Returns 0 if a building isn't solid.
int building_boxes(const building_t* b, building_box_t* boxes);

//=== shapes ===================================================================
#define GATE_WIDTH (3.8f)           // of the passage

// Height of the road above both ends, the stone bridge is higher in the middle.
float bridge_height(const building_t* b, float x);
bool bridge_has_rails(const building_t* b);
#define STONE_PARAPET (0.42f)
#define STONE_PIER (2.3f)           // in the middle of the river
#define STONE_CUTWATER (2.0f)       // in front of the pier, on the side where the river comes from
// distance from the middle to the wall which holds the arch on the bank
float stone_bridge_bank(const building_t* b);

// What is left of the walls of a ruin, in local coordinates.
#define RUIN_THICKNESS (0.65f)
#define RUIN_MAX_WALLS (8)
typedef struct {
    vec2_t a, b;
    float height;
    float door;                 // position from a to b, 0 to 1. Negative: there's none
    int windows;
    bool gable;
} ruin_wall_t;
#define RUIN_DOOR (1.7f)        // width of the gap
int ruin_walls(const building_t* b, ruin_wall_t* walls);

// the posts of the gallows in local coordinates, the first two are in the front
#define GALLOWS_POSTS (3)
static inline vec2_t gallows_post(const building_t* b, int i) {
    return i == 2 ? vec2(0.0f, -0.4f * b->d) : vec2(i == 0 ? -0.42f * b->w : 0.42f * b->w, 0.36f * b->d);
}

#define CLOISTER_WALK (3.2f)        // width
#define CLOISTER_WALL (0.45f)       // thickness of the wall with the arches
#define CLOISTER_BAYS (7)           // on each side, the one in the middle is a door
#define CLOISTER_PIER (0.55f)       // between two arches
#define CLOISTER_FOUNTAIN (4.4f)    // size of the fountain house
#define CLOISTER_BASIN (1.05f)      // radius
