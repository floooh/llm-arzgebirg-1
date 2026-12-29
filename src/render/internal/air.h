// LLM maintained
#pragma once
// Sunlight and shadows in the air, for apply_fog() in common.glsl.
#include "render/render.h"

void air_init(void);
// Before the scene pass. 'columns' and 'rows' are the size of a slice.
void air_draw(int columns, int rows, int slices);
sg_view air_texture(void);
