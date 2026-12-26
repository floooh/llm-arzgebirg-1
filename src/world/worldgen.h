// LLM maintained
#pragma once
// Creates the world in many small steps, so that a progress bar can be drawn in between.
#include "world/world.h"

// returns false when done, 'progress' is from 0 to 1
bool worldgen_step(float* progress, const char** text);
