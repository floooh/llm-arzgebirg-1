// LLM maintained
#pragma once
// Draws the small things in the fields, see world/scatter.h. The meshes only exist close to the camera.
#include "render/render.h"

void props_init(void);
// creates up to 'budget' meshes, returns the number of missing meshes
int props_update(vec3_t eye, int budget);
// the small parts of all props which are close, call it between details_begin() and details_end()
void props_add_details(void);
void props_draw(render_stage_t stage);
