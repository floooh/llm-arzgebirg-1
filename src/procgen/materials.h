// LLM maintained
#pragma once
// Procedural textures for the ground and the buildings, as an array texture.
#include "procgen/pixels.h"

// the numbers are also used in the shaders
typedef enum {
    MATERIAL_GRASS = 0,
    MATERIAL_FOREST = 1,
    MATERIAL_SOIL = 2,
    MATERIAL_ROAD = 3,
    MATERIAL_ROCK = 4,
    MATERIAL_STRAW = 5,
    MATERIAL_COBBLE = 6,
    MATERIAL_MASONRY = 7,
    MATERIAL_PLASTER = 8,
    MATERIAL_PLANKS = 9,
    MATERIAL_LOGS = 10,
    MATERIAL_FRAMEWORK = 11,    // half-timbered wall
    MATERIAL_SHINGLES = 12,
    MATERIAL_THATCH = 13,
    // bark
    MATERIAL_SPRUCE = 14,
    MATERIAL_BEECH = 15,        // smooth
    MATERIAL_FIR = 16,
    MATERIAL_OAK = 17,
    MATERIAL_BIRCH = 18,
    MATERIAL_PINE = 19,
    MATERIAL_MAPLE = 20,
    MATERIAL_ASPEN = 21,        // also for goat willows
    MATERIAL_PEBBLES = 22,      // bed of a stream
    MATERIAL_DRYSTONE = 23,     // without mortar
    MATERIAL_GNEISS = 24,       // the surface of a single stone
    MATERIAL_DUNG = 25,         // with straw
    MATERIAL_FIREWOOD = 26,     // the ends of split logs
    MATERIAL_NEEDLES = 27,      // forest floor below conifers
    MATERIAL_LEAVES = 28,       // and below other trees
    MATERIAL_MOSS = 29,
    NUM_MATERIALS,
} material_t;

// size of the texture in meters
#define MATERIAL_TILE (2.5f)

// Paints one of the textures, it takes a few milliseconds. All of them must be painted before the pixels are complete.
void materials_paint(material_t material);
const char* materials_name(material_t material);
// one layer for each material, the alpha channel is the height
const pixels_t* materials_color(void);
// XY: normal, Z: ambient occlusion
const pixels_t* materials_normal(void);
void materials_free(void);
