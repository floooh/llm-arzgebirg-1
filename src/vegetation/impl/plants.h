// LLM maintained
#pragma once
// Grass, crops, ferns and flowers around the camera.
#include "render/render.h"

void plants_init(void);
// Creates a few tiles or all of them, returns the number of missing tiles. The ranges can be changed at any time.
int plants_update(vec3_t eye, bool all, float range, float herb_range);
void plants_draw(void);
