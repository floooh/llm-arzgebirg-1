// LLM maintained
#pragma once
// The surface of the rivers and streams.
#include "render/render.h"

void water_init(void);
// creates up to 'budget' detailed sections near the camera, returns how many are still missing
int water_update(vec3_t eye, int budget);
void water_draw(void);
