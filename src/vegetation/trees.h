// LLM maintained
#pragma once
// Builds the meshes of the trees. They are about as high as in reality, each instance is scaled.
#include "procgen/mesh.h"

// each species has several variants, each variant is a separate mesh
typedef enum {
    TREE_SPRUCE,
    TREE_FIR = TREE_SPRUCE + 3,
    TREE_BEECH = TREE_FIR + 2,
    TREE_OAK = TREE_BEECH + 3,
    TREE_LINDEN = TREE_OAK + 2,
    TREE_ROWAN = TREE_LINDEN + 1,
    TREE_APPLE = TREE_ROWAN + 1,
    TREE_THORN,                         // blackthorn and hawthorn, shrubs
    TREE_HAZEL,
    TREE_DEAD,
    TREE_MAPLE,                         // sycamore maple
    TREE_BIRCH,
    TREE_PINE = TREE_BIRCH + 2,
    TREE_ALDER,
    TREE_WILLOW,                        // crack willow, at streams
    TREE_SALLOW,                        // goat willow, a large shrub
    TREE_ASPEN,
    // not trees, but they are placed in the same way
    TREE_ROCK,                          // low outcrop, loose stones
    TREE_LOG = TREE_ROCK + 2,                           // along the x axis
    TREE_STUMP,
    NUM_TREE_VARIANTS,
} tree_variant_t;

// these are too small for an impostor
#define TREE_NUM_IMPOSTORS (TREE_ROCK)

#define TREE_NUM_LODS (2)

// 'extent' is the width and height of a square which contains the tree
float tree_extent(int variant);
// radius of the trunk
float tree_trunk(int variant);
// radius of the crown, with the leaves
float tree_crown(int variant);
void tree_build(mesh_t* m, int variant, int lod);
const char* tree_name(int variant);
