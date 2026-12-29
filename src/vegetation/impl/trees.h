// LLM maintained
#pragma once
// Builds the meshes of the trees. They are about as high as in reality, each instance is scaled.
#include "procgen/mesh.h"

// Each species has several variants, each variant is a separate mesh. The ones with "forest" have grown up between
// other trees: a long trunk, and a crown only at the top.
typedef enum {
    TREE_SPRUCE,                        // +1: young
    TREE_SPRUCE_FOREST = TREE_SPRUCE + 2,
    TREE_FIR = TREE_SPRUCE_FOREST + 2,
    TREE_FIR_FOREST,
    TREE_BEECH,                         // +1: young
    TREE_BEECH_FOREST = TREE_BEECH + 2,
    TREE_OAK = TREE_BEECH_FOREST + 2,
    TREE_OAK_FOREST,
    TREE_LINDEN,
    TREE_LINDEN_FOREST,
    TREE_ROWAN,
    TREE_APPLE = TREE_ROWAN + 1,
    TREE_THORN,                         // blackthorn and hawthorn, shrubs
    TREE_HAZEL,
    TREE_DEAD,
    TREE_MAPLE,                         // sycamore maple
    TREE_MAPLE_FOREST,
    TREE_BIRCH,                         // +1: young
    TREE_BIRCH_FOREST = TREE_BIRCH + 2,
    TREE_PINE,
    TREE_ALDER,
    TREE_WILLOW,                        // crack willow, at streams
    TREE_SALLOW,                        // goat willow, a large shrub
    TREE_ASPEN,
    TREE_ASPEN_FOREST,
    // not trees, but they are placed in the same way
    TREE_HOP,                           // with its pole
    TREE_ROCK,                          // low outcrop, loose stones
    TREE_STUMP = TREE_ROCK + 2,
    TREE_STONE,                         // round stones in streams: a large one, a group of small ones
    NUM_TREE_VARIANTS = TREE_STONE + 2,
} tree_variant_t;

// these are too small for an impostor
#define TREE_NUM_IMPOSTORS (TREE_ROCK)

#define TREE_NUM_LODS (2)

// 'extent' is the width and height of a square which contains the tree
float tree_extent(int variant);
float tree_height(int variant);
// radius of the trunk
float tree_trunk(int variant);
// radius of the crown, with the leaves
float tree_crown(int variant);
void tree_build(mesh_t* m, int variant, int lod);
// false: nobody has to walk around it, for instance shrubs. 'scale' is the one of the instance.
bool tree_is_solid(int variant, float scale);
// has grown up between other trees, the crown is high above the ground
bool tree_is_from_forest(int variant);
const char* tree_name(int variant);
