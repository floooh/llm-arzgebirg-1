// LLM maintained
#pragma once
// Draws all buildings. They are combined into one mesh for each square of the map, with two levels of detail.
#include "render/render.h"

void buildings_init(int step);
#define BUILDINGS_NUM_STEPS (8)
// creates up to 'budget' detailed meshes, returns the number of missing meshes
int buildings_update(vec3_t eye, int budget);
void buildings_draw(render_stage_t stage);
