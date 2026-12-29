// LLM maintained
#pragma once
// The rest of render.c, only for other files in src/render/.
#include <stdint.h>

// counts the calls of render_begin_frame()
uint32_t render_frame_index(void);
