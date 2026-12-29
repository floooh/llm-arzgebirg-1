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
    TREE_HOP,                           // not a tree, but the plant climbs up a high pole
    NUM_TREE_VARIANTS,
} tree_variant_t;

#define TREE_NUM_LODS (2)

// 'extent' is the width and height of a square which contains the tree
float tree_extent(tree_variant_t variant);
// radius of the trunk
float tree_trunk(tree_variant_t variant);
// radius of the crown, with the leaves
float tree_crown(tree_variant_t variant);
// The cards for the leaves are as wide as the painted twigs, so foliage_paint() must be called before.
void tree_build(mesh_t* m, tree_variant_t variant, int lod);
// false: nobody has to walk around it, it's a shrub
bool tree_is_solid(tree_variant_t variant);
// has grown up between other trees, the crown is high above the ground
bool tree_is_from_forest(tree_variant_t variant);
const char* tree_name(tree_variant_t variant);

// what is left after a tree was cut
#define TREE_STUMP_RADIUS (0.25f)
#define TREE_STUMP_ROOTS (0.6f)         // radius with the roots
void tree_build_stump(mesh_t* m, int lod);
