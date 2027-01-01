// LLM maintained
#pragma once
// Places towns, villages and everything which was built by people. This only creates a list of buildings, their
// meshes are in src/buildings/.
#include "world/settlement.h"
#include "world/impl/coords.h"

#define SETTLEMENT_MAX_PLACES (64)

typedef struct town_t town_t;       // see layout.h

// where the farms of a village are, seen along its street
typedef enum {
    SIDES_BOTH,
    SIDES_LEFT,
} sides_t;

// pits along a vein of ore, or a group of them when it's short and wide
typedef struct {
    utm_line_t line;
    float width;                // half of it
    bool is_worked;             // otherwise the pits are old and overgrown
} vein_t;

// What a place is made from, place_t only has the result.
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
    sides_t sides;
    utm_t church;               // villages: optional, without it there was none in the 15th century
    float church_size;          // 1.0: 26 m long
    float churchyard;           // radius of a round wall, or 0
    utm_t mill;                 // optional for towns, villages always have one
    const town_t* town;
    const vein_t* veins;        // mines: optional, where the single pits are known
    int num_veins;
    vec2_t pos;                 // filled in at runtime
} place_plan_t;

const place_plan_t* settlement_plan(int index);

// a farm with large fields of its own
bool settlement_is_estate(const place_plan_t* place);

// Must be called in this order: places, all streets, all roads, farmland, all buildings. They are separate steps, so
// that the loading screen can show what is going on.
void settlement_init_places(void);
void settlement_init_streets(int place);
void settlement_init_road(int road);        // see layout_road()
void settlement_init_bridges(void);
void settlement_init_buildings(int place);
void settlement_init_landmarks(void);       // needs all other buildings
void settlement_init_kilns(void);
// an orchard or a graveyard
bool settlement_in_garden(float x, float z);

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
// Height of the bank of stones on the border between two strips, 0 to 1. Not all borders have one, and it has gaps.
float farmland_bank(const farmland_t* farm, int border);
void settlement_init_farmland(int place);
farmland_t settlement_farmland(float x, float z);
// The large mining fields: 0 at a vein, 1 at the border of the pits, larger outside. At least OLD_MINING at veins where
// nobody works anymore.
float settlement_mining(float x, float z);
#define MINING_FAR (10.0f)
#define OLD_MINING (0.5f)
void settlement_free_temp(void);
