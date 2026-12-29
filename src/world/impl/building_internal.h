// LLM maintained
#pragma once
// The number of storeys, for house.c and building.c.
#include "world/building.h"

#define STOREY_HEIGHT (2.65f)

// 'h' of a town house is the number of storeys
static inline int townhouse_storeys(const building_t* b) {
    return (int)b->h + (b->h > 2.4f ? 1 : 0);
}
