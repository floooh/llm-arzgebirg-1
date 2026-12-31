// LLM maintained
#pragma once
// Draws the large rocks, see world/crags.h. The meshes only exist close to the camera.
#include "render/render.h"

void rocks_init(void);
// creates up to 'budget' meshes, returns the number of missing meshes
int rocks_update(vec3_t eye, int budget);
void rocks_draw(render_stage_t stage, int cascade);
