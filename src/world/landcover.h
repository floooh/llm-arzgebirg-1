// LLM maintained
#pragma once
// What grows where: forest, fields, meadows. Also has the maps which are used for drawing the terrain.
#include "world/world.h"

#define LANDMAP_SIZE (2048)
#define LANDMAP_CELL (WORLD_SIZE / LANDMAP_SIZE)
// the surroundings, this also contains the area of the world itself
#define OUTERMAP_SIZE (1024)
#define CANOPY_MAX (32.0f)          // height of the trees for the value 255
#define ROAD_DIST_MIN (-4.0f)       // range of the distances
#define ROAD_DIST_MAX (12.0f)

// the numbers are also used in terrain.glsl
typedef enum {
    LAND_WILD = 0,      // forest floor or natural grass
    LAND_MEADOW = 1,
    LAND_PASTURE = 2,
    LAND_RYE = 3,
    LAND_OATS = 4,
    LAND_STUBBLE = 5,   // harvested
    LAND_PLOWED = 6,
    LAND_FALLOW = 7,
    LAND_GARDEN = 8,
    LAND_YARD = 9,
    LAND_SPOIL = 10,    // bare stones and mud at a mine, black earth at a charcoal kiln
    LAND_CLEARED = 11,  // stumps, weeds and young birches
    NUM_LAND_TYPES,
} land_type_t;

typedef struct {
    // R: forest density, G: land type (low 4 bits), and the share of conifers (LAND_WILD) or the direction of the
    // furrows (all others), B: distance to roads, A: distance to streams
    uint8_t* control;
    uint8_t* albedo;    // sRGB color seen from far away, A: height of the trees
    uint8_t* normal;    // XZ: normal, Y: brightness of the ambient light, A: distance to buildings
    float* height;      // of the ground
} landmaps_t;

// from the maps, for one position
typedef struct {
    land_type_t type;
    float forest;       // density, 0 to 1
    float hedge;        // 0 to 1
    float canopy;       // height of the trees or hedges, seen from far away
    float road, stream; // distances, from ROAD_DIST_MIN to ROAD_DIST_MAX
    float slope;
    float sun;          // 1: the slope looks to the south or south-west, -1: to the north
    vec3_t color;       // linear, seen from far away
} land_info_t;

const landmaps_t* landcover_maps(void);
const landmaps_t* landcover_outer_maps(void);
land_info_t landcover_info(float x, float z);
// The type without the pixels of the map at the borders of rye and oats. They are high, so one would see the steps.
land_type_t landcover_exact_type(float x, float z);
// Height of the plants in a field, with a smooth border.
float landcover_crop_height(float x, float z);
// Only the density of the forest. Faster, for looking at many positions around a tree.
float landcover_forest(float x, float z);
// The share of conifers in a forest, 0 to 1. Mountains have more of them, so it needs the height of the ground.
float landcover_conifers(float x, float z, float height);
