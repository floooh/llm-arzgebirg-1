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

#define SETTLEMENT_MAX_PLACES (64)

typedef struct town_t town_t;       // see layout.h

typedef struct {
    const char* name;
    place_type_t type;
    // village: the street, town: the main street, mine: pits along this line, otherwise only the position
    utm_line_t line;
    // optional: length of the strips of land behind the farms, or radius of a clearing on a mountain, or half of the
    // width of a large mining field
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
// a farm with large fields of its own
bool settlement_is_estate(const place_t* place);

// Something famous, or the place of a legend. It has a symbol on the map.
typedef enum {
    LANDMARK_TREE,
    LANDMARK_MONUMENT,
    LANDMARK_CHAPEL,            // only the walls
    LANDMARK_KILN,
    LANDMARK_SHAFT,             // of a small mine
    LANDMARK_GALLOWS,
    LANDMARK_BRIDGE,            // the closest one
    LANDMARK_HEART,             // a stone in the river
    LANDMARK_POOL,              // also in the river, nothing is visible
    LANDMARK_LEGEND,            // only the position
} landmark_type_t;

typedef struct {
    const char* name;
    landmark_type_t type;
    utm_t utm;
    vec2_t pos;                 // filled in at runtime
} landmark_t;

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

// Plants with a fixed position: linden in front of the church, fruit trees, hops, ...
typedef struct {
    vec2_t pos;
    float scale;
    bool fruit, hop;
    const char* name;           // only for famous ones
} village_tree_t;

// Must be called in this order: places, all streets, all roads, farmland, all buildings. They are separate steps, so
// that the loading screen can show what is going on.
void settlement_init_places(void);
void settlement_init_streets(int place);
void settlement_init_road(int road);        // see layout_road()
void settlement_init_bridges(void);
// Height of the road above both ends, the stone bridge is higher in the middle.
float bridge_height(const building_t* b, float x);
bool bridge_has_rails(const building_t* b);
#define STONE_PARAPET (0.42f)
#define STONE_PIER (2.3f)           // in the middle of the river
#define STONE_CUTWATER (2.0f)       // in front of the pier, on the side where the river comes from
// distance from the middle to the wall which holds the arch on the bank
float stone_bridge_bank(const building_t* b);
void settlement_init_buildings(int place);
void settlement_init_landmarks(void);       // needs all other buildings
void settlement_init_kilns(void);
int settlement_num_places(void);
const place_t* settlement_place(int index);
int settlement_num_buildings(void);
const building_t* settlement_building(int index);
int settlement_num_trees(void);
const village_tree_t* settlement_tree(int index);
// an orchard or a graveyard
bool settlement_in_garden(float x, float z);
int settlement_num_landmarks(void);
const landmark_t* settlement_landmark(int index);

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
// Position in the direction of the street, a whole number is the border between two strips. Nobody plows in a perfectly
// straight line.
float farmland_strip(const farmland_t* farm, float x, float z);
void settlement_init_farmland(int place);
farmland_t settlement_farmland(float x, float z);
// The large mining field: 0 at the vein, 1 at the border of the pits, larger outside.
float settlement_mining(float x, float z);
#define MINING_FAR (10.0f)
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

static inline vec2_t building_to_world(const building_t* b, float x, float z) {
    const float c = cosf(b->yaw), s = sinf(b->yaw);
    return vec2(b->pos.x + x * c + z * s, b->pos.z - x * s + z * c);
}
