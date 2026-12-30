// LLM maintained
#pragma once
// Builds the small things which lie or grow on the ground: grass, twigs, leaves, stones. They have few triangles,
// because there are thousands of them around the player.
#include "procgen/mesh.h"

typedef enum {
    CLUTTER_GRASS,              // a tuft, 1 m high
    // the size of all others is 1 m in their longest direction
    CLUTTER_TWIG,
    CLUTTER_LEAVES,             // a group of fallen leaves
    CLUTTER_CONE,               // of a spruce
    CLUTTER_PEBBLE,             // round, from a stream
    CLUTTER_STONE,              // with sharp edges
    CLUTTER_MOSSY_STONE,        // the same, but moss grows on the sides which look up
    CLUTTER_MUSHROOM,           // one to three of them, the highest one is 1 m high
    CLUTTER_BRANCH,             // thicker than a twig, and crooked
    CLUTTER_PATH_HERB,          // greater plantain and knotgrass, they grow where people walk
    CLUTTER_FIELD_HERB,         // ribwort plantain, broad-leaved dock, creeping thistle and sheep's sorrel, 1 m high
    CLUTTER_VERGE_HERB,         // beside roads: stinging nettle, mugwort, lesser burdock and creeping thistle
    CLUTTER_VERGE_FLOWER,       // the same: tansy, toadflax, field scabious and autumn hawkbit, the highest is 1 m high
    CLUTTER_CLOD,               // of earth, turned up by the plow
    CLUTTER_STUBBLE,            // what the sickle leaves of the grain, 1 m high
    CLUTTER_STRAW,              // some loose stalks
    CLUTTER_HORSE_DROPPINGS,
    CLUTTER_COW_DUNG,           // a flat, round one
    NUM_CLUTTER_TYPES,
} clutter_type_t;

#define CLUTTER_NUM_VARIANTS (4)
#define CLUTTER_NUM_LODS (3)

// The foot is at 0. 'lod' 0 is for the shortest distance. Adds to the mesh, and changes its tint and material.
void clutter_mesh(mesh_t* m, clutter_type_t type, int variant, int lod);
