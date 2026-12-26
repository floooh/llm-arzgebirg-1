// LLM maintained
#pragma once
// Places towns, villages and everything which was built by people. This only creates a list of buildings, their
// meshes are in src/buildings/.
#include "world/world.h"

typedef enum {
    PLACE_TOWN,
    PLACE_VILLAGE,      // farms in a row along a street, with long strips of land behind them
    PLACE_MONASTERY,
    PLACE_HAMMER,       // iron works with a water wheel
    PLACE_MINE,
    PLACE_MOUNTAIN,     // only a name, and maybe a clearing
} place_type_t;

typedef struct {
    const char* name;
    place_type_t type;
    float e0, n0, e1, n1;       // start and end in UTM kilometers, see world_from_utm()
    float rx, rz;               // size of a town in meters
    float e_bend, n_bend;       // optional: the street of a village goes through this point
    // optional: length of the strips of land behind the farms, or radius of a clearing on a mountain
    float fields;
    vec2_t pos;                 // filled in at runtime
} place_t;

typedef enum {
    BUILDING_FARMHOUSE,
    BUILDING_BARN,
    BUILDING_SHED,
    BUILDING_TOWNHOUSE,
    BUILDING_CHURCH,
    BUILDING_ABBEY,             // big church without a tower
    BUILDING_HALL,              // stone building
    BUILDING_KEEP,
    BUILDING_TOWER,
    BUILDING_GATE,
    BUILDING_WALL,
    BUILDING_MILL,              // wheel at the -z side
    BUILDING_BRIDGE,
    BUILDING_KILN,              // charcoal
    BUILDING_MINE,
    BUILDING_WELL,
    BUILDING_CROSS,
    BUILDING_FENCE,
    BUILDING_STALL,
    BUILDING_WOODPILE,
    BUILDING_HAYSTACK,
    BUILDING_CART,
    NUM_BUILDING_TYPES,
} building_type_t;

// The ridge of the roof is along the local x axis, the front is at +z.
typedef struct {
    building_type_t type;
    vec3_t pos;
    float yaw;
    float w, d, h;              // size of the walls in x and z direction, height up to the roof, see building_height()
    float drop;                 // walls: height difference between the two ends
    uint32_t seed;
} building_t;

// Trees which belong to a village: linden in front of the church, fruit trees, ...
typedef struct {
    vec2_t pos;
    float scale;
    bool fruit;
} village_tree_t;

void settlement_init_roads(int step);       // step: 0 to SETTLEMENT_NUM_ROAD_STEPS - 1
#define SETTLEMENT_NUM_ROAD_STEPS (8)
void settlement_init_buildings(void);
int settlement_num_places(void);
const place_t* settlement_place(int index);
int settlement_num_buildings(void);
const building_t* settlement_building(int index);
int settlement_num_trees(void);
const village_tree_t* settlement_tree(int index);

// the farm land of a village is divided into strips which start at the street
typedef struct {
    int place;          // -1: no farm land
    float along;        // position along the street in meters
    float dist;         // distance to the street
    float depth;        // length of the strips
    int side;
    vec2_t dir;         // away from the street
} farmland_t;
void settlement_init_farmland(void);
farmland_t settlement_farmland(float x, float z);
void settlement_free_temp(void);

#define STOREY_HEIGHT (2.65f)
#define GATE_WIDTH (3.8f)           // of the passage

// 'h' of a town house is the number of storeys
static inline int townhouse_storeys(const building_t* b) {
    return (int)b->h + (b->h > 2.4f ? 1 : 0);
}

// height of the walls in meters
static inline float building_height(const building_t* b) {
    return b->type == BUILDING_TOWNHOUSE ? (float)townhouse_storeys(b) * STOREY_HEIGHT + 0.2f : b->h;
}

static inline vec2_t building_to_world(const building_t* b, float x, float z) {
    const float c = cosf(b->yaw), s = sinf(b->yaw);
    return vec2(b->pos.x + x * c + z * s, b->pos.z - x * s + z * c);
}
