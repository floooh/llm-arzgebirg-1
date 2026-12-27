// LLM maintained
#pragma once
// The Scheibenberg: the rest of a lava flow. When the lava cooled down it split into columns with 5 to 7 sides, the
// "Orgelpfeifen" (organ pipes). Only used by crags.c.
#include "world/crags.h"

// 1 on the mountain, 0 where the rock is gneiss. The numbers are also in terrain/rock.glsl
float basalt_area(float x, float z);
// The cliff, and broken columns below it. The columns of one section are next to each other in the result.
int basalt_cliff(crag_column_t* columns, int max);
// part of a broken column which lies on the ground
crag_column_t basalt_block(float x, float z, float size, uint32_t seed);
