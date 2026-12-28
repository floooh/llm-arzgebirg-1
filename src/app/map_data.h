// LLM maintained
#pragma once
// Everything on the map which doesn't depend on the zoom: textures with the heights and the land use, lines of roads
// and streams, and numbers on the contour lines.
#include "sokol_gfx.h"
#include "world/settlement.h"

// The same vertex format for everything which is drawn with lines, see map.glsl.
typedef struct {
    vec2_t a, b;
    float width;
    float along;                // length of the line before this part
    uint32_t color;             // 0xAABBGGRR
} map_line_t;

// from the lowest to the highest layer
typedef enum {
    MAP_STREAMS,
    MAP_PATHS,                  // dashed
    MAP_WAYS,
    MAP_ROADS,
    MAP_MAIN_ROADS,
    MAP_BUILDINGS,
    MAP_NUM_LAYERS,
} map_layer_t;

typedef struct { int first, num; } map_range_t;

// a number on a contour line
typedef struct {
    vec2_t pos;
    float angle;
    int height;
} map_number_t;

#define MAP_TEXTURE_SIZE (1024)
#define MAP_TEXTURE_CELL (WORLD_SIZE / MAP_TEXTURE_SIZE)
#define MAP_MAX_NUMBERS (512)

typedef struct {
    sg_view heights;            // RG16F, the sum of both is the height above sea level
    sg_view land;               // R: forest, G: fields, B: gardens and yards
    sg_buffer lines;
    map_range_t layers[MAP_NUM_LAYERS];
    map_number_t numbers[MAP_MAX_NUMBERS];
    int num_numbers;
} map_data_t;

const map_data_t* map_data_init(void);
