// LLM maintained
#pragma once
// Builds small stones. There are only a few variants, each instance is scaled and turned. The large rocks are in
// rock.h.
#include "procgen/mesh.h"

typedef enum {
    STONE_OUTCROP,          // of the bedrock, not higher than a person's knees
    STONE_LOOSE,            // a group with sharp edges, like the ones from the fields
    STONE_ROUND,            // a large one in a stream
    STONE_PEBBLES,          // a group of small, round ones
    NUM_STONE_VARIANTS,
} stone_variant_t;

float stone_height(stone_variant_t variant);
// of the whole group
float stone_radius(stone_variant_t variant);
// nobody can get closer to the middle than this
float stone_solid_radius(stone_variant_t variant);
// false: everybody can step on it. 'scale' is the one of the instance.
bool stone_is_solid(stone_variant_t variant, float scale);
void stone_build(mesh_t* m, stone_variant_t variant, bool detail);
const char* stone_name(stone_variant_t variant);
