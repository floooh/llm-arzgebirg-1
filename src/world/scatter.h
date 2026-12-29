// LLM maintained
#pragma once
// Small things in the fields: sheaves, haycocks, stones, firewood. Only a list of positions, src/buildings/props.c
// draws them.
#include "world/world.h"

// after landcover_init(), before settlement_free_temp()
void scatter_init(void);
