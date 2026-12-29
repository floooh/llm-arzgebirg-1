// LLM maintained
#pragma once
// Large rocks: they cover all steep slopes of the elevation data, and some of them have a name today. Only the shape,
// src/terrain/rocks.c draws them.
#include "world/world.h"

// after landcover_init(), before settlement_free_temp()
void crags_init(void);
