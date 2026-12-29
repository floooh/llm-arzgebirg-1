// LLM maintained
#pragma once
// The plan of a house: which rooms it has, what the walls are made of, and the shape of its roof. It only depends on
// the building_t. The rules are from "Houses" in docs/spec/places.md.
#include "procgen/building.h"
#include "procgen/impl/wall_side.h"

typedef enum {
    WALL_NONE,          // only posts
    WALL_LOGS,
    WALL_BOARDS,        // vertical
    WALL_CLAY,          // with straw, on a frame which isn't visible
    WALL_STONE,
    WALL_FRAME,         // half-timbered
} wall_type_t;

typedef enum {
    ROOM_PARLOUR,       // the only one with a stove and with good windows
    ROOM_HALL,          // with the main door, and the open fire for the kitchen
    ROOM_STABLE,
    ROOM_CHAMBER,
    ROOM_SHOP,          // of a craftsman, with a wide window to the street
    ROOM_BAY,           // for hay and sheaves
    ROOM_FLOOR,         // for threshing, a cart can go through
    ROOM_OPEN,          // no wall in the front
} room_t;

typedef struct {
    float x0, x1;
    room_t room;
    wall_type_t wall;
} zone_t;

#define HOUSE_MAX_ZONES (6)
#define HOUSE_BASE (0.30f)          // height of the stones below the walls
#define STOREY_HEIGHT (2.65f)

typedef struct {
    float x0, x1, z0, z1;           // ground floor
    float base;                     // the walls start here
    float top;                      // of the ground floor
    zone_t zones[HOUSE_MAX_ZONES];  // from x0 to x1
    int num_zones;
    wall_side_t front;              // where the main door is
    bool posts;                     // stands on posts, like a granary
    bool whitewash;                 // lime on stone and clay
    bool umgebinde;                 // posts around the parlour carry the roof
    int storeys;                    // above the ground floor
    float storey;                   // height
    wall_type_t upper;
    float jetty;                    // each one extends this far over the one below, at the front
    int braces;                     // pattern of a half-timbered wall, 0 to 2
    // roof, the ridge is along x
    bool thatch;
    float rise;
    float hip0, hip1;               // at x0 and x1. 0: gable, 1: the roof goes down to the walls
    float eave;
    float sag;                      // of the ridge, it's old
    wall_type_t gable;
    int smoke_holes;                // like small dormers
    bool chimney;
    // lower part along the back, below the same roof
    float aisle, aisle_x0, aisle_x1;
    wall_type_t aisle_wall;
} house_t;

// only for farmhouses, barns, sheds, granaries, smithies, town houses and mills
void house_plan(const building_t* b, house_t* h);
// farmhouse, barn, shed, granary, smithy, town house, mill
bool house_has_plan(building_type_t type);

// For building_boxes(): parts of the ground floor which nobody can walk through, without their height.
#define HOUSE_MAX_BOXES (HOUSE_MAX_ZONES + 5)
int house_boxes(const building_t* b, building_box_t* boxes);

// 'h' of a town house is the number of storeys
static inline int townhouse_storeys(const building_t* b) {
    return (int)b->h + (b->h > 2.4f ? 1 : 0);
}
