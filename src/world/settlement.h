// LLM maintained
#pragma once
// Places towns, villages and everything which was built by people. This only creates a list of buildings, see building.h
// for their shape.
#include "world/building.h"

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
