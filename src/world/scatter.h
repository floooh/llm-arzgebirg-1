// LLM maintained
#pragma once
// Small things in the fields: sheaves, haycocks, stones, firewood. Only a list of positions, src/buildings/props.c
// draws them.
#include "world/world.h"

typedef enum {
    SCATTER_SHOCK,      // sheaves which dry in the field
    SCATTER_HAYCOCK,
    SCATTER_STONES,     // collected from the fields
    SCATTER_DUNG,
    SCATTER_RUBBLE,     // on the heaps of a mine
    SCATTER_WOOD,       // logs, stacked up at a path. The long side is along x
    SCATTER_BRUSHWOOD,  // bundles of twigs, the same
    NUM_SCATTER_TYPES,
} scatter_type_t;

typedef struct {
    float x, z;
    float yaw;          // direction of the furrows, or random
    uint16_t seed;
    uint8_t type;
} scatter_t;

// after landcover_init(), before settlement_free_temp()
void scatter_init(void);
int scatter_num(void);
const scatter_t* scatter_get(int index);
