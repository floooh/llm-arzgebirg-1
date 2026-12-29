// LLM maintained
#pragma once
// Everything which was built by people: places, landmarks, the list of all buildings, and trees in the villages.
#include "procgen/building.h"

// A settlement, a mine or a mountain, used to say where something is: "1.2 km north of Raschau".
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

typedef struct {
    const char* name;
    place_type_t type;
    vec2_t pos;
} place_t;

// A single spot which is famous, or where a legend happened. It has a symbol on the map.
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
    vec2_t pos;
} landmark_t;

// Plants with a fixed position: linden in front of the church, fruit trees, hops, ...
typedef struct {
    vec2_t pos;
    float scale;
    bool fruit, hop;
    const char* name;           // only for famous ones
} village_tree_t;

int settlement_num_places(void);
const place_t* settlement_place(int index);
int settlement_num_landmarks(void);
const landmark_t* settlement_landmark(int index);
int settlement_num_trees(void);
const village_tree_t* settlement_tree(int index);

int settlement_num_buildings(void);
const building_t* settlement_building(int index);
