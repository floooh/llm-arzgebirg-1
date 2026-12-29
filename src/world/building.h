// LLM maintained
#pragma once
// Private parts of a single building, the rest is in world.h.
#include "world/world.h"

#define STOREY_HEIGHT (2.65f)

// 'h' of a town house is the number of storeys
static inline int townhouse_storeys(const building_t* b) {
    return (int)b->h + (b->h > 2.4f ? 1 : 0);
}
