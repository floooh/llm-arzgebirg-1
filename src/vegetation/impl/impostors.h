// LLM maintained
#pragma once
// Images of all trees from four sides, horizontal and from above. They are rendered once at the start.
#include "gfx/gfx_mesh.h"

// There's one mesh for each tree with an impostor, they aren't needed any more after it. 'widths' are the sizes of the
// images in meters, the heights are the ones from tree_extent(). 'cell_width' is the width of an image in pixels, its
// height is twice as much.
void impostors_init(const gfx_mesh_t* meshes, const float* widths, int cell_width);
// 'normal_slot' can be -1
void impostors_bind(sg_bindings* bind, int color_slot, int normal_slot, int sampler_slot);
