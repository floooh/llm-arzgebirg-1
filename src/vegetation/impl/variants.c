// LLM maintained
#include "vegetation/impl/variants.h"

static stone_variant_t stone(variant_t v) {
    return (stone_variant_t)(v - VARIANT_STONE);
}

float variant_extent(variant_t v) {
    if (variant_is_tree(v)) {
        return tree_extent((tree_variant_t)v);
    }
    // wider than high
    return 2.0f * variant_crown(v) + 0.3f;
}

float variant_crown(variant_t v) {
    if (variant_is_tree(v)) {
        return tree_crown((tree_variant_t)v);
    }
    return v == VARIANT_STUMP ? TREE_STUMP_ROOTS : stone_radius(stone(v));
}

float variant_trunk(variant_t v) {
    if (variant_is_tree(v)) {
        return tree_trunk((tree_variant_t)v);
    }
    return v == VARIANT_STUMP ? TREE_STUMP_RADIUS : stone_solid_radius(stone(v));
}

bool variant_is_solid(variant_t v, float scale) {
    if (variant_is_tree(v)) {
        return tree_is_solid((tree_variant_t)v);
    }
    return v != VARIANT_STUMP && stone_is_solid(stone(v), scale);
}

bool variant_is_from_forest(variant_t v) {
    return variant_is_tree(v) && tree_is_from_forest((tree_variant_t)v);
}

void variant_build(mesh_t* m, variant_t v, int lod) {
    if (variant_is_tree(v)) {
        tree_build(m, (tree_variant_t)v, lod);
    } else if (v == VARIANT_STUMP) {
        tree_build_stump(m, lod);
    } else {
        stone_build(m, stone(v), lod == 0);
    }
}

const char* variant_name(variant_t v) {
    if (variant_is_tree(v)) {
        return tree_name((tree_variant_t)v);
    }
    return v == VARIANT_STUMP ? "stump" : stone_name(stone(v));
}
