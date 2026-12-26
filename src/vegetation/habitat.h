// LLM maintained
#pragma once
// Small ecosystems: which trees and plants grow together, and where. It depends on the height above the sea, the
// slope, water, and how much light there is. See docs/spec/history.md for the sources.
#include "vegetation/trees.h"
#include "base/rng.h"
#include "world/ground.h"

typedef enum {
    HABITAT_BROOK,      // alder and willow at the water
    HABITAT_RAVINE,     // cool and steep, falling stones: maple and linden instead of beech
    HABITAT_ROCKY,      // steep and sunny, thin soil: oak, pine and birch
    HABITAT_BEECH,      // the normal mountain forest: beech, fir and spruce
    HABITAT_SPRUCE,     // on the heights
    HABITAT_PIONEER,    // grows back after the forest was cut
    HABITAT_MANTLE,     // the border of a forest: shrubs, and trees which need light
    HABITAT_HEDGE,      // between two fields
    HABITAT_ROADSIDE,
    HABITAT_PASTURE,    // what the animals left over
    NUM_HABITATS,
} habitat_t;

typedef struct {
    habitat_t habitat;
    float altitude;     // in meters above the sea
    float light;        // 0: closed forest, 1: open land
    float conifers;     // 0 to 1
} site_t;

// what grows here if it isn't used by people
site_t habitat_site(float x, float z, const ground_info_t* g);
// young trees below other ones only grow if they can live in the shadow
tree_variant_t habitat_choose_tree(rng_t* rng, const site_t* site, float x, float z, bool young);
