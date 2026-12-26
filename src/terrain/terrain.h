// LLM maintained
#pragma once
// Draws the ground as a quadtree of chunks, with more detail close to the camera.
#include "render/render.h"

void terrain_init(void);
// creates up to 'budget' missing chunks, returns the number of chunks which are still missing
int terrain_update(vec3_t eye, int budget);
void terrain_draw(void);
int terrain_num_drawn(void);
void terrain_bind_maps(sg_bindings* bind, int control_slot, int albedo_slot, int sampler_slot);

// must be called when the sun has moved
void sunmap_update(vec3_t sun_dir);
