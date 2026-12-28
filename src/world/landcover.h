// LLM maintained
#pragma once
// What grows where: forest, fields, meadows. Also creates the maps which are used for drawing the terrain.
#include "world/world.h"

#define LANDMAP_SIZE (2048)
#define LANDMAP_CELL (WORLD_SIZE / LANDMAP_SIZE)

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
    land_type_t type;
    float forest;       // density, 0 to 1
    float hedge;        // 1: on the border between two strips of farm land
    float furrow;       // direction of the rows in the fields, as an angle from 0 to PI
    float balk;         // how much of this area is the strip of grass between two fields
    float shade;        // brightness, each field is a bit different
} landcover_t;

typedef struct {
    // R: forest density, G: land type (low 4 bits) and furrow direction, B: distance to roads, A: distance to streams
    uint8_t* control;
    uint8_t* albedo;    // sRGB color seen from far away, A: height of the trees
    uint8_t* normal;    // XZ: normal, Y: brightness of the ambient light, A: distance to buildings
    float* height;      // of the ground
} landmaps_t;

// The surroundings have the same maps with a low resolution, they also contain the area of the world itself.
#define OUTERMAP_SIZE (1024)
#define OUTERMAP_CELL (OUTER_SIZE / OUTERMAP_SIZE)
// Fields and forests at the border are mirrored in a small strip, so that the border isn't visible.
#define MIRROR_START (20.0f)
#define MIRROR_END (120.0f)

#define CANOPY_MAX (32.0f)          // height of the trees for the value 255
#define ROAD_DIST_MIN (-4.0f)       // range of the distances
#define ROAD_DIST_MAX (12.0f)

// the first half reads the ground, the second half decides what grows there
#define LANDCOVER_NUM_STEPS (128)
void landcover_init(int step);
const landmaps_t* landcover_maps(void);
#define LANDCOVER_NUM_OUTER_STEPS (32)
void landcover_init_outer(int step);
const landmaps_t* landcover_outer_maps(void);
// exact, only while the world is created
landcover_t landcover_compute(float x, float z, float height, float slope, float stream);
// from the maps
float landcover_forest(float x, float z);
float landcover_hedge(float x, float z);
vec3_t landcover_color(float x, float z);
// height of the trees from far away, 255 is CANOPY_MAX
uint8_t landcover_canopy(float x, float z);
land_type_t landcover_type(float x, float z);
float landcover_crop_height(land_type_t type);
// distances to the next road and stream, from ROAD_DIST_MIN to ROAD_DIST_MAX
float landcover_road(float x, float z);
float landcover_stream(float x, float z);
typedef struct {
    float slope;
    float sun;          // 1: the slope looks to the south or south-west, -1: to the north
} land_shape_t;
land_shape_t landcover_shape(float x, float z);
// 0: only broadleaf trees, 1: only conifers
float landcover_spruce(float x, float z, float height);
