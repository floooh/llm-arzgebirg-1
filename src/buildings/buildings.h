// LLM maintained
#pragma once
// Draws all buildings, and the small things in the fields. Buildings are combined into one mesh for each square of the
// map, with two levels of detail.
#include "render/render.h"

void buildings_init(int step);
#define BUILDINGS_NUM_STEPS (8)
// The number of meshes which are created in a frame is limited, unless 'all' is set. Returns what is still missing.
int buildings_update(vec3_t eye, bool all);
void buildings_draw(render_stage_t stage, int cascade);
