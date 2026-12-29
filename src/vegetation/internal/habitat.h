// LLM maintained
#pragma once
// Small ecosystems: which trees and plants grow together, and where. It depends on the height above the sea, the
// slope, water, and how much light there is. See docs/spec/history.md for the sources.
#include "vegetation/internal/trees.h"
#include "base/rng.h"
#include "world/ground.h"
#include "world/landcover.h"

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
    habitat_t forest;   // of the closed forest at this height, also at its edge
    float altitude;     // in meters above the sea
    float light;        // 0: closed forest, 1: open land
    float conifers;     // 0 to 1
} habitat_site_t;

// Trees look different, depending on the space and the light they had.
typedef enum {
    GROWTH_FOREST,      // a long trunk, and a crown only at the top
    GROWTH_OPEN,        // wide and with low branches: single trees, and the first row of a forest
    GROWTH_YOUNG,       // below other trees, only the ones which can live in the shadow
} growth_t;

// what grows here if it isn't used by people
habitat_site_t habitat_site(float x, float z, const ground_info_t* g, const land_info_t* land);
tree_variant_t habitat_choose_tree(rng_t* rng, const habitat_site_t* site, float x, float z, growth_t growth);
