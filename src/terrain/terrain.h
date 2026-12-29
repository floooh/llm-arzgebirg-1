// LLM maintained
#pragma once
// Draws the ground as a quadtree of chunks, with more detail close to the camera, and the large rocks.
#include "render/render.h"

void terrain_init(void);
// The number of chunks and rocks which are created in a frame is limited, unless 'all' is set. Returns what is still
// missing.
int terrain_update(vec3_t eye, bool all);
// Only rocks have a shadow in the shadow maps, and RENDER_SOIL is without them. 'plant_range': how far the plants are
// drawn, the terrain has the height of the grain behind them
void terrain_draw(render_stage_t stage, float plant_range);
int terrain_num_drawn(void);

// Shadows of the mountains, for each frame. Only does something when the sun or the moon has moved.
void terrain_update_sun(vec3_t sun_dir);
