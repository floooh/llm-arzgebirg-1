// LLM maintained
#pragma once
// Builds small things which lie in the fields and at the paths: sheaves, haycocks, heaps of stones, stacks of wood.
#include "procgen/detail.h"
#include "procgen/mesh.h"

typedef enum {
    PROP_SHOCK,         // sheaves which dry in the field
    PROP_HAYCOCK,
    PROP_STONES,        // collected from the fields, the long side is along z
    PROP_BANK,          // many of them in a row are a long bank of stones between two fields, along z
    PROP_DUNG,
    PROP_RUBBLE,        // on the heaps of a mine
    PROP_RED_RUBBLE,    // with iron ore
    PROP_WOOD,          // logs, stacked up. The long side is along x
    PROP_BRUSHWOOD,     // bundles of twigs, the same
    NUM_PROP_TYPES,
} prop_type_t;

#define PROP_BANK_LENGTH (DETAIL_BANK_LENGTH)

// Adds it to the list 'details', m->transform is its position. Each seed is a bit different. Only a few parts go into
// the mesh. 'simple' is for the distance: without the parts which are too small there, and nothing in the mesh.
void prop_mesh(mesh_t* m, detail_list_t* details, prop_type_t type, uint32_t seed, mesh_ground_t ground, bool simple);
