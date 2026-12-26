// LLM maintained
#pragma once
// Creates the meshes of the buildings in world space.
#include "procgen/mesh.h"
#include "world/settlement.h"

// detail: with doors, windows, beams. Small things only exist with detail.
void building_mesh(mesh_t* m, const building_t* b, bool detail);
