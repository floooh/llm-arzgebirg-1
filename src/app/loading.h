// LLM maintained
#pragma once
// Creates everything at the start, and shows what is going on.
#include "base/common.h"

// Works for a few milliseconds. Returns false if there was nothing left to do.
bool loading_update(void);
void loading_draw(float text_scale);
