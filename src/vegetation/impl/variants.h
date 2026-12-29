// LLM maintained
#pragma once
// Everything which is placed and drawn like a tree: the trees themselves, stumps and small stones. Each variant is a
// mesh with many instances.
#include "procgen/stone.h"
#include "procgen/tree.h"

// the first ones are the variants of the trees
typedef enum {
    VARIANT_STUMP = NUM_TREE_VARIANTS,
    VARIANT_STONE,                              // the first one of the stones
    NUM_VARIANTS = VARIANT_STONE + NUM_STONE_VARIANTS,
} variant_t;

#define VARIANT_NUM_LODS (TREE_NUM_LODS)

// see the functions with the same names in tree.h
float variant_extent(variant_t v);
float variant_crown(variant_t v);
float variant_trunk(variant_t v);
bool variant_is_solid(variant_t v, float scale);
bool variant_is_from_forest(variant_t v);
void variant_build(mesh_t* m, variant_t v, int lod);
const char* variant_name(variant_t v);

static inline variant_t variant_from_tree(tree_variant_t tree) {
    return (variant_t)tree;
}

static inline variant_t variant_from_stone(stone_variant_t stone) {
    return (variant_t)(VARIANT_STONE + (int)stone);
}

static inline bool variant_is_tree(variant_t v) {
    return v < VARIANT_STUMP;
}
