// LLM maintained
#pragma once
// Adds small things to the list of a building or a prop.
#include "procgen/detail.h"

// The frame is the position and rotation without a scale, in the local coordinates of the mesh. Returns the new item,
// so that the caller can change it.
detail_t* detail_list_add(detail_list_t* list, const mesh_t* mesh, detail_type_t type, mat44_t frame, vec3_t scale,
                          uint32_t tint, float variation);
