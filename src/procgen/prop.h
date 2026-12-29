// LLM maintained
#pragma once
// Builds small things which lie in the fields and at the paths: sheaves, haycocks, heaps of stones, stacks of wood.
#include "procgen/mesh.h"

typedef enum {
    PROP_SHOCK,         // sheaves which dry in the field
    PROP_HAYCOCK,
    PROP_STONES,        // collected from the fields, the long side is along z
    PROP_DUNG,
    PROP_RUBBLE,        // on the heaps of a mine
    PROP_RED_RUBBLE,    // with iron ore
    PROP_WOOD,          // logs, stacked up. The long side is along x
    PROP_BRUSHWOOD,     // bundles of twigs, the same
    NUM_PROP_TYPES,
} prop_type_t;

// Adds it to the mesh, m->transform is its position. Each seed is a bit different.
void prop_mesh(mesh_t* m, prop_type_t type, uint32_t seed, mesh_ground_t ground, bool detail);
