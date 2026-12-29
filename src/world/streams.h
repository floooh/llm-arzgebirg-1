// LLM maintained
#pragma once
// Finds the rivers and streams from the shape of the terrain.
#include "world/world.h"

// A weir of logs lifts the water of a river, so that it flows into a ditch for the wheels of a hammer.
typedef struct {
    int river, point;   // stream and point of the crest, the next lower point is at its foot
    int ditch;          // stream
    int tail;           // point of the ditch where the water falls back to the level of the river
    float drop;
} weir_t;
int streams_num_weirs(void);
const weir_t* streams_weir(int index);

void streams_init(void);
// catchment area in square kilometers at a heightmap sample
float streams_area(int x, int y);
// frees what is only needed while the world is created
void streams_free_temp(void);
