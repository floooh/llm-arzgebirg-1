// LLM maintained
#pragma once
// Grass, crops, ferns and flowers around the camera.
#include "render/render.h"

void plants_init(void);
// Creates up to 'budget' tiles, returns the number of missing tiles. The range can be changed at any time.
int plants_update(vec3_t eye, int budget, float range);
void plants_draw(void);
