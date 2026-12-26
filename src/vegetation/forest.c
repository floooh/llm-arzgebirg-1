// LLM maintained
#include <stdlib.h>
#include <math.h>
#include "vegetation/forest.h"
#include "base/noise.h"
#include "base/rng.h"
#include "world/ground.h"
#include "world/landcover.h"
#include "world/settlement.h"

#define CELLS (28)
#define CELL (FOREST_TILE / CELLS)

// A mixed mountain forest: beech and fir in the lower parts, spruce on the heights. See docs/spec/history.md
static int choose_species(rng_t* rng, float x, float z, float height, float edge, float stream) {
    const float r = rng_float(rng);
    if (stream < 7.0f && r < 0.8f) {
        if (r < 0.52f && height < 420.0f) {
            return r < 0.35f ? TREE_ALDER : TREE_WILLOW;
        }
        return r < 0.60f ? TREE_SALLOW : (r < 0.66f ? TREE_MAPLE : (r < 0.72f ? TREE_ROWAN : TREE_HAZEL));
    }
    // the first ones which grow where the forest was cut, and on poor soil
    const float poor = noise2(x * 0.006f, z * 0.006f, 331);
    const float pioneers = 0.13f + 0.60f * smooth(0.45f, 0.95f, edge) + 0.40f * smooth(0.25f, 0.50f, poor);
    const float p = rng_float(rng);
    if (p < pioneers) {
        // pine needs the least
        const float q = p / pioneers, pine = 0.12f + 0.20f * smooth(0.0f, 0.5f, poor);
        if (q < pine) {
            return TREE_PINE;
        }
        return q < pine + 0.18f ? TREE_ASPEN : (q < pine + 0.28f ? TREE_SALLOW : TREE_BIRCH + rng_int(rng, 2));
    }
    if (edge > 0.3f && r < 0.30f * edge) {
        return r < 0.10f * edge ? TREE_ROWAN : (r < 0.24f * edge ? TREE_HAZEL : TREE_OAK + 1);
    }
    const float spruce = landcover_spruce(x, z, height);
    const float k = rng_float(rng);
    // some stands were killed by storms and beetles
    if (k < 0.03f + 0.45f * smooth(0.30f, 0.55f, noise2(x * 0.012f, z * 0.012f, 330))) {
        return TREE_DEAD;
    }
    if (rng_float(rng) < spruce) {
        const float s = rng_float(rng);
        return s < 0.32f ? TREE_FIR + rng_int(rng, 2) : TREE_SPRUCE + rng_int(rng, 3);
    }
    const float b = rng_float(rng);
    if (b < 0.32f) {
        return TREE_FIR + rng_int(rng, 2);
    }
    if (b < 0.39f) {
        return TREE_MAPLE;
    }
    if (b < 0.45f && height < 170.0f) {
        return TREE_OAK + rng_int(rng, 2);
    }
    return TREE_BEECH + rng_int(rng, 3);
}

// single trees on pastures and in clearings
static const uint8_t open_land[16] = {
    TREE_OAK,        TREE_OAK + 1,    TREE_BIRCH,     TREE_BIRCH,     TREE_BIRCH + 1, TREE_BIRCH + 1,
    TREE_SPRUCE + 2, TREE_SPRUCE + 2, TREE_ROWAN,     TREE_PINE,      TREE_ASPEN,     TREE_MAPLE,
    TREE_DEAD,       TREE_HAZEL,      TREE_SALLOW,    TREE_BEECH + 1,
};

static void add(forest_tree_t* out, int* num, rng_t* rng, float x, float y, float z, int variant, float scale) {
    if (*num < FOREST_MAX_TREES) {
        out[(*num)++] = (forest_tree_t){
            .pos = { x, y, z },
            .variant = (uint8_t)variant,
            .turn = (uint8_t)rng_int(rng, 256),
            .scale = (uint8_t)clampi((int)(scale * 127.5f), 1, 255),
            .rank = (uint8_t)rng_int(rng, 256),
        };
    }
}

static int compare_rank(const void* a, const void* b) {
    return (int)((const forest_tree_t*)a)->rank - (int)((const forest_tree_t*)b)->rank;
}

int forest_build_tile(int tx, int tz, forest_tree_t* out) {
    rng_t rng = rng_init(hash2(tx, tz));
    const float x0 = (float)tx * FOREST_TILE, z0 = (float)tz * FOREST_TILE;
    int num = 0;
    for (int i = 0; i < CELLS * CELLS; i++) {
        const float x = x0 + ((float)(i % CELLS) + rng_range(&rng, 0.08f, 0.92f)) * CELL;
        const float z = z0 + ((float)(i / CELLS) + rng_range(&rng, 0.08f, 0.92f)) * CELL;
        const float chance = rng_float(&rng);
        const float forest = landcover_forest(x, z);
        const float hedge = landcover_hedge(x, z);
        const land_type_t type = landcover_type(x, z);
        // most cells are empty, so check the cheap things first
        const bool rough = forest > 0.3f || type == LAND_WILD || type == LAND_PASTURE;
        const bool boulder = chance > 0.950f && rough;
        // the forest was used for mines and charcoal: stumps where it's open, and fallen trees inside
        const bool wood = !boulder && rough && chance > (forest > 0.75f ? 0.930f : 0.915f);
        float density = smooth(0.2f, 0.75f, forest) * 0.88f;
        if (forest < 0.2f) {
            density = hedge > 0.4f ? 0.75f : 0.0f;
            if (type == LAND_PASTURE || type == LAND_MEADOW || type == LAND_WILD) {
                density = fmaxf(density, type == LAND_MEADOW ? 0.05f : 0.018f);
            }
        }
        if (chance > density && !boulder && !wood) {
            continue;
        }
        const ground_info_t g = ground_info(x, z);
        if (g.road < 1.3f || g.pad < 2.5f || g.stream < 0.5f) {
            continue;
        }
        if (boulder) {
            const float s = rng_float(&rng);
            add(out, &num, &rng, x, g.height - 0.1f, z, TREE_BOULDER, 0.25f + 0.8f * s * s + 0.9f * powf(s, 9.0f));
            continue;
        }
        if (wood && chance > density) {
            if (rng_float(&rng) < (forest > 0.75f ? 0.65f : 0.15f)) {
                // along the slope, so that both ends are on the ground
                const float dx = ground_height(x + 2.0f, z) - ground_height(x - 2.0f, z);
                const float dz = ground_height(x, z + 2.0f) - ground_height(x, z - 2.0f);
                add(out, &num, &rng, x, g.height - 0.1f, z, TREE_LOG, rng_range(&rng, 0.7f, 1.3f));
                const float turn = atan2f(-dx, -dz) / (2.0f * VECMATH_PI);
                out[num - 1].turn = (uint8_t)((int)floorf((turn + 1.0f) * 256.0f) & 255);
            } else {
                add(out, &num, &rng, x, g.height - 0.05f, z, TREE_STUMP, rng_range(&rng, 0.7f, 1.4f));
            }
            continue;
        }
        int variant;
        float scale = rng_range(&rng, 0.72f, 1.12f);
        if (forest >= 0.2f) {
            variant = choose_species(&rng, x, z, g.height, smooth(0.95f, 0.4f, forest), g.stream);
            // young trees, most of them where the forest grows back
            if (rng_float(&rng) < (forest < 0.6f ? 0.75f : 0.22f)) {
                scale *= rng_range(&rng, 0.35f, 0.7f);
            }
            // the trees get smaller in the cold and windy places
            scale *= 1.0f - 0.38f * smooth(300.0f, 540.0f, g.height);
        } else if (hedge > 0.4f) {
            const float r = rng_float(&rng);
            variant = r < 0.60f ? TREE_HAZEL : (r < 0.72f ? TREE_SALLOW : (r < 0.84f ? TREE_ROWAN : TREE_BIRCH + 1));
            scale *= 0.85f;
        } else {
            const float r = rng_float(&rng);
            variant =
                type == LAND_MEADOW
                    ? (r < 0.35f ? TREE_ALDER : (r < 0.6f ? TREE_WILLOW : TREE_SALLOW))
                    : open_land[(int)(r * COUNTOF(open_land))];
        }
        add(out, &num, &rng, x, g.height - 0.05f, z, variant, scale);
    }
    for (int i = 0; i < settlement_num_trees(); i++) {
        const village_tree_t* t = settlement_tree(i);
        const float x = t->pos.x, z = t->pos.y;
        if (x >= x0 && z >= z0 && x < x0 + FOREST_TILE && z < z0 + FOREST_TILE) {
            add(out, &num, &rng, x, ground_height(x, z) - 0.05f, z,
                t->fruit ? TREE_APPLE + rng_int(&rng, 2) : TREE_LINDEN, t->scale);
        }
    }
    qsort(out, (size_t)num, sizeof(forest_tree_t), compare_rank);
    return num;
}
