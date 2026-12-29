// LLM maintained
#pragma once
// The surface of the rivers and streams.
#include "render/render.h"

void water_init(void);
// The number of detailed sections which are created in a frame is limited, unless 'all' is set. Returns what is still
// missing.
int water_update(vec3_t eye, bool all);
void water_draw(void);
