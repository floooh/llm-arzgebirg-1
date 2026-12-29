// LLM maintained
#pragma once
// Creates the small things in the fields, a step of worldgen.c.
#include "base/common.h"

// after landcover_init(), before settlement_free_temp()
void scatter_init(void);
