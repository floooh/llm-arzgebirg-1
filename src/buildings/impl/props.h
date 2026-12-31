// LLM maintained
#pragma once
// Places the small things in the fields, see world/scatter.h. Most of them are drawn by details.c.
#include "render/render.h"

void props_init(void);
// creates up to 'budget' tiles, returns the number of missing tiles
int props_update(vec3_t eye, int budget);
// everything which is an instance of a detail, call it between details_begin() and details_end()
void props_add_details(void);
// the few parts which are a mesh
void props_draw(render_stage_t stage);
