// LLM maintained
#pragma once
// Draws the small things in the fields, see scatter_t in world.h. The meshes only exist close to the camera.
#include "render/render.h"

void props_init(void);
// creates up to 'budget' meshes, returns the number of missing meshes
int props_update(vec3_t eye, int budget);
void props_draw(render_stage_t stage);
