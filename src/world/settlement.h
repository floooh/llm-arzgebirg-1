// LLM maintained
#pragma once
// Places towns, villages and everything which was built by people. This only creates a list of buildings, their
// meshes are in src/buildings/.
#include "world/world.h"

typedef enum {
    PLACE_TOWN,
    PLACE_VILLAGE,      // farms in a row along a street, with long strips of land behind them
    PLACE_MONASTERY,
    PLACE_FARM,         // large farm of a castle, with fields all around
    PLACE_DESERTED,     // village without people, the forest takes the fields back
    PLACE_HAMMER,       // iron works or smelter with a water wheel
    PLACE_MINE,
    PLACE_MOUNTAIN,     // only a name, and maybe a clearing
} place_type_t;

typedef struct town_t town_t;       // see layout.h

typedef struct {
    const char* name;
    place_type_t type;
    // village: the street, town: the main street, mine: pits along this line, otherwise only the position
    utm_line_t line;
    // optional: length of the strips of land behind the farms, or radius of a clearing on a mountain
    float fields;
    float core;                 // towns: half width of the area with buildings
    int farms;
    utm_t church;               // villages: optional, without it there was none in the 15th century
    float church_size;          // 1.0: 26 m long
    float churchyard;           // radius of a round wall, or 0
    utm_t mill;                 // optional for towns, villages always have one
    const town_t* town;
    vec2_t pos;                 // filled in at runtime
} place_t;

typedef enum {
    BUILDING_FARMHOUSE,
    BUILDING_BARN,
    BUILDING_SHED,
    BUILDING_TOWNHOUSE,
    BUILDING_CHURCH,            // small turret on the roof, or STYLE_TOWER
    BUILDING_ABBEY,             // big church without a tower
    BUILDING_HALL,              // stone building, or STYLE_TIMBER
    BUILDING_KEEP,
    BUILDING_TOWER,
    BUILDING_GATE,
    BUILDING_WALL,              // with battlements, or STYLE_PLAIN
    BUILDING_MILL,              // wheel at the -z side
    BUILDING_BRIDGE,
    BUILDING_KILN,              // charcoal
    BUILDING_MINE,
    BUILDING_WELL,
    BUILDING_CROSS,
    BUILDING_FENCE,             // two poles, or STYLE_PLAIN: pales
    BUILDING_STALL,
    BUILDING_WOODPILE,
    BUILDING_HAYSTACK,
    BUILDING_CART,
    NUM_BUILDING_TYPES,
} building_type_t;

typedef enum {
    STYLE_DEFAULT,
    STYLE_TOWER,
    STYLE_TIMBER,               // the upper storey is half-timbered
    STYLE_PLAIN,
} building_style_t;

// The ridge of the roof is along the local x axis, the front is at +z.
typedef struct {
    building_type_t type;
    building_style_t style;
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

// Must be called in this order: places, all streets, all roads, farmland, all buildings. They are separate steps, so
// that the loading screen can show what is going on.
void settlement_init_places(void);
void settlement_init_streets(int place);
void settlement_init_road(int road);        // see layout_road()
void settlement_init_bridges(void);
void settlement_init_buildings(int place);
void settlement_init_kilns(void);
int settlement_num_places(void);
const place_t* settlement_place(int index);
int settlement_num_buildings(void);
const building_t* settlement_building(int index);
int settlement_num_trees(void);
const village_tree_t* settlement_tree(int index);

// The farm land of a village is divided into parallel strips which start at the street. Towns have strips on all sides.
#define FARM_WIDTH (46.0f)  // of a strip, also the smallest distance between two farms on the same side of the street
typedef struct {
    int place;          // -1: no farm land
    float along;        // position along the street in meters, the first strip starts at 0
    float dist;         // distance to the street
    float across;       // the same in the direction of the strips
    float depth;        // length of the strips
    int side;
    int num_strips;     // behind the last one there's no farm land, 0 for towns
    vec2_t dir;         // of the strips, away from the street
} farmland_t;
void settlement_init_farmland(int place);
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
