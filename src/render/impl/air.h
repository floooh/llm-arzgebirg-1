// LLM maintained
#pragma once
// Sunlight and shadows in the air, for apply_air() in common.glsl.
#include "render/render.h"

void air_init(void);
// Before the scene pass. 'columns' and 'rows' are the size of a slice. 'all': don't use the light of the last frame
void air_draw(int columns, int rows, int slices, bool all);
sg_view air_texture(void);
