// LLM maintained
#include "vegetation/habitat.h"
#include "base/noise.h"
#include "world/heightmap.h"
#include "world/landcover.h"

typedef struct {
    uint8_t forest, num_forest, open, young;    // see growth_t, there can be several ones for the forest
    float need;         // light demand: 0.1 is a tree which grows in deep shadow, 1.0 needs the full sun
    float highest;      // where it ends, in meters above the sea
    uint8_t share[NUM_HABITATS];
} habit_t;

static const habit_t habits[] = {
    //                                                                   BRO RAV ROC BEE SPR PIO MAN HED ROA PAS
    { TREE_SPRUCE_FOREST, 2, TREE_SPRUCE, TREE_SPRUCE + 1, 0.45f, 1400, {  8,  6,  6, 26, 90, 14,  5,  1,  4, 12 } },
    { TREE_FIR_FOREST,    1, TREE_FIR,    TREE_FIR,        0.10f,  900, {  2, 10,  3, 24,  8,  1,  1,  0,  0,  1 } },
    { TREE_BEECH_FOREST,  2, TREE_BEECH,  TREE_BEECH + 1,  0.10f,  920, {  2, 14,  8, 48,  4,  2,  4,  1,  1,  7 } },
    { TREE_OAK_FOREST,    1, TREE_OAK,    TREE_OAK,        0.80f,  640, {  1,  2, 30,  8,  0,  5, 10,  5,  5, 14 } },
    { TREE_LINDEN_FOREST, 1, TREE_LINDEN, TREE_LINDEN,     0.40f,  620, {  0, 12,  4,  1,  0,  0,  1,  2,  5,  3 } },
    { TREE_MAPLE_FOREST,  1, TREE_MAPLE,  TREE_MAPLE,      0.40f,  900, {  6, 30,  1,  5,  1,  3,  6, 10, 12,  5 } },
    { TREE_ROWAN,         1, TREE_ROWAN,  TREE_ROWAN,      0.55f, 1400, {  3,  4,  6,  2,  7,  9, 16, 18, 16, 10 } },
    { TREE_HAZEL,         1, TREE_HAZEL,  TREE_HAZEL,      0.50f,  720, {  5, 14,  8,  2,  0,  4, 28, 26, 12,  7 } },
    { TREE_THORN,         1, TREE_THORN,  TREE_THORN,      0.90f,  740, {  0,  0,  3,  0,  0,  2, 14, 24, 14, 16 } },
    { TREE_BIRCH_FOREST,  1, TREE_BIRCH,  TREE_BIRCH + 1,  0.90f, 1400, {  3,  1, 16,  3,  2, 34, 12,  8, 16, 14 } },
    { TREE_PINE,          1, TREE_PINE,   TREE_PINE,       1.00f,  860, {  0,  0, 24,  1,  1,  9,  2,  0,  2,  5 } },
    { TREE_ASPEN_FOREST,  1, TREE_ASPEN,  TREE_ASPEN,      0.80f,  900, {  3,  1,  2,  1,  0, 16,  6,  5,  8,  4 } },
    { TREE_SALLOW,        1, TREE_SALLOW, TREE_SALLOW,     0.80f, 1400, {  8,  1,  1,  0,  1, 12, 10,  6,  6,  4 } },
    { TREE_ALDER,         1, TREE_ALDER,  TREE_ALDER,      0.60f,  680, { 45,  3,  0,  0,  0,  0,  0,  0,  0,  0 } },
    { TREE_WILLOW,        1, TREE_WILLOW, TREE_WILLOW,     1.00f,  580, { 14,  0,  0,  0,  0,  0,  0,  0,  0,  0 } },
    // the wild one
    { TREE_APPLE,         1, TREE_APPLE,  TREE_APPLE,      0.90f,  620, {  0,  0,  0,  0,  0,  0,  1,  2,  2,  2 } },
};

habitat_site_t habitat_site(float x, float z, const ground_info_t* g) {
    // Look around: how much is open land, and how much is high forest?
    float light = 0.0f, dense = 0.0f;
    for (int i = 0; i < 16; i++) {
        const float a = VECMATH_PI * (float)i / 8.0f, r = (i & 1) ? 20.0f : 9.0f;
        const float forest = landcover_forest(x + r * cosf(a), z + r * sinf(a));
        light += smooth(0.65f, 0.25f, forest) / 16.0f;
        dense += smooth(0.55f, 0.80f, forest) / 16.0f;
    }
    const float jitter = noise2(x * 0.03f, z * 0.03f, 340);
    habitat_site_t s = {
        .altitude = heightmap_altitude(g->height),
        .light = light,
        .conifers = landcover_spruce(x, z, g->height),
    };
    const land_shape_t shape = landcover_shape(x, z);
    const float poor = noise2(x * 0.006f, z * 0.006f, 331) + 0.15f * jitter;
    s.forest = s.altitude + 50.0f * jitter > 860.0f ? HABITAT_SPRUCE : HABITAT_BEECH;
    if (g->stream < 7.0f + 4.0f * jitter) {
        s.habitat = HABITAT_BROOK;
    } else if (dense < 0.12f || (poor > 0.40f && light < 0.25f)) {
        s.habitat = HABITAT_PIONEER;
    } else if (light > 0.30f) {
        s.habitat = HABITAT_MANTLE;
    } else if (shape.slope + 0.10f * jitter > 0.52f && s.altitude < 820.0f) {
        s.habitat = shape.sun + 0.2f * jitter > 0.1f ? HABITAT_ROCKY : HABITAT_RAVINE;
    } else {
        s.habitat = s.forest;
    }
    return s;
}

static bool is_shrub(int variant) {
    return variant == TREE_HAZEL || variant == TREE_THORN || variant == TREE_SALLOW;
}

tree_variant_t habitat_choose_tree(rng_t* rng, const habitat_site_t* site, float x, float z, growth_t growth) {
    float weights[COUNTOF(habits)], sum = 0.0f;
    const float light = sat(3.0f * site->light);
    const bool young = growth == GROWTH_YOUNG;
    for (int i = 0; i < COUNTOF(habits); i++) {
        const habit_t* h = &habits[i];
        float w = (float)h->share[site->habitat];
        if (w > 0.0f) {
            w *= smooth(h->highest + 40.0f, h->highest - 60.0f, site->altitude);
            // below a closed canopy the ones which need light are missing, first the young ones
            w *= mix(young ? sat(1.0f - 1.7f * h->need) : 1.0f - 0.6f * h->need, 1.0f, light);
            if (site->habitat == HABITAT_BEECH) {
                // the same as in the colors which are seen from far away
                const bool conifer = h->open < TREE_BEECH || h->open == TREE_PINE;
                w *= 0.04f + 2.0f * (conifer ? site->conifers : 1.0f - site->conifers);
            }
            if (site->habitat == HABITAT_MANTLE && is_shrub(h->open)) {
                // they are in front of the trees
                w *= 0.5f + 5.0f * smooth(0.25f, 0.55f, site->light);
            }
            // a species grows in groups
            w *= expf(2.4f * noise2(x * 0.03f + 17.3f * (float)i, z * 0.03f, 350 + i));
        }
        weights[i] = w;
        sum += w;
    }
    float r = rng_float(rng) * sum;
    int i = 0;
    while (i < COUNTOF(habits) - 1 && r >= weights[i]) {
        r -= weights[i++];
    }
    const habit_t* h = &habits[i];
    if (growth == GROWTH_FOREST) {
        return (tree_variant_t)(h->forest + rng_int(rng, h->num_forest));
    }
    return (tree_variant_t)(young ? h->young : h->open);
}
