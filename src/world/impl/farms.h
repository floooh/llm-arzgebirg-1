// LLM maintained
#pragma once
// The farms of a village. The buildings of all farms come first, then their yards with fences and trees, otherwise the
// fence of a farm would be in the way of its neighbour.
#include "base/common.h"

typedef enum {
    FARM_DEFAULT,
    FARM_SMALL,
    FARM_RICH,          // of the judge, one in each village
} farm_kind_t;

// 'dir' is along the street, 'side' away from it, 'width' is the space up to the next farm
void farms_add(farm_kind_t kind, vec2_t street, vec2_t dir, vec2_t side, float width);
void farms_add_yards(void);
// next to the street, at the first place with enough space
void farms_add_smithy(const vec2_t* axis, int num, float start);
