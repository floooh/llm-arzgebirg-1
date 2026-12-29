// LLM maintained
#pragma once
// The atlas from procgen/foliage.h as textures.
#include "sokol_gfx.h"
#include "procgen/pixels.h"

void foliage_map_init(const pixels_t* color, const pixels_t* normal);
// the normal map is optional, its slot can be -1
void foliage_map_bind(sg_bindings* bind, int color_slot, int normal_slot, int sampler_slot);
