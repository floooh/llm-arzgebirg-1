// LLM maintained
#pragma once
// Grass, crops, ferns and flowers around the camera.
#include "render/render.h"

void plants_init(void);
void plants_set_quality(int quality);
// creates up to 'budget' tiles, returns the number of missing tiles
int plants_update(vec3_t eye, int budget);
void plants_draw(void);
