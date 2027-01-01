// LLM maintained
#pragma once
// Draws the ground as a quadtree of chunks, with more detail close to the camera, and the large rocks.
#include "render/render.h"

typedef struct {
    render_quality_t quality;
} terrain_init_t;

void terrain_init(const terrain_init_t* desc);
// how far away roads and the banks of streams have their details
void terrain_set_quality(render_quality_t quality);
// The number of chunks and rocks which are created in a frame is limited, unless 'all' is set. Returns what is still
// missing. Also prepares horizon_is_hidden() for the current view.
int terrain_update(vec3_t eye, bool all);
// True: in the last update, the ground in the area of the soil map has got more detail, because missing chunks were
// created. Not when the detail only changes with the distance.
bool terrain_near_changed(void);
// Only rocks have a shadow in the shadow maps, and RENDER_SOIL is without them. 'plant_range': how far the plants are
// drawn, the terrain has the height of the grain behind them
void terrain_draw(render_stage_t stage, int cascade, float plant_range);
int terrain_num_drawn(void);

// Shadows of the mountains, for each frame and outside of a pass. They follow the sun or the moon with a delay of
// about 10 seconds, but not when it jumps to another position.
void terrain_update_sun(vec3_t sun_dir);
