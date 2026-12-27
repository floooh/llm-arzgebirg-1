// LLM maintained
#pragma once
// Images of all trees from four sides, horizontal and from above. They are rendered once at the start.
#include "procgen/mesh.h"

// 'stride' is the distance between two meshes, there's one for each tree with an impostor
void impostors_init(const gpu_mesh_t* meshes, int stride);
// 'normal_slot' can be -1
void impostors_bind(sg_bindings* bind, int color_slot, int normal_slot, int sampler_slot);
