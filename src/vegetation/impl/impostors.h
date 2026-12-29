// LLM maintained
#pragma once
// Images of all trees from four sides, horizontal and from above. They are rendered once at the start.
#include "procgen/tree.h"
#include "render/gfx_mesh.h"

// the variants behind it are too small for an impostor
#define IMPOSTORS_NUM_TREES (TREE_ROCK)

// 'stride' is the distance between two meshes, there's one for each tree with an impostor. 'widths' are the sizes of
// the images in meters, the heights are the ones from tree_extent().
void impostors_init(const gfx_mesh_t* meshes, int stride, const float* widths);
// 'normal_slot' can be -1
void impostors_bind(sg_bindings* bind, int color_slot, int normal_slot, int sampler_slot);
