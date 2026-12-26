// LLM maintained
#pragma once
// Development helper, only works with Metal.
#include "sokol_gfx.h"

// An offscreen pass with the size and format of the window. Returns 0 if it isn't supported.
const sg_pass* screenshot_pass(void);
// writes the image as TGA file, must be called after sg_commit()
void screenshot_write(const char* path);
