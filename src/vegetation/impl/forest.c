// LLM maintained
#include <stdlib.h>
#include <math.h>
#include "vegetation/impl/forest.h"
#include "vegetation/impl/habitat.h"
#include "base/noise.h"
#include "base/rng.h"
#include "world/ground.h"
#include "world/streams.h"
#include "world/settlement.h"
#include "world/landcover.h"
#include "world/crags.h"

#define CELLS (28)
#define CELL (FOREST_TILE / CELLS)
#define MIN_SPACE (4.8f)            // distance between old trees in a forest
#define BORDER (0.45f)              // of land_info_t.forest. Cleared land which grows back is below, with 0.42
#define THICKET (0.30f)             // the lower limit for this cleared land
#define FIRST_ROW (9.0f)            // width of the row of full trees at the edge
#define SHRUB_BELT (5.0f)           // bushes on both sides of the border
#define FOREST_PASSES (3)
#define MAX_SPACE (9.0f)
#define OLD_SCALE (0.55f)           // see forest_scale()

static bool is_spruce_or_fir(variant_t variant) {
    return variant < variant_from_tree(TREE_BEECH);
}

// The branches of a wide spruce or fir reach down to the ground, nobody could pass if they hang into a road. Beside a
// road through a forest, there's also no space for the low branches of other trees, and for shrubs.
#define WIDEST (1.4f)               // some trees are wider than others, see add()
static bool hangs_into_road(tree_variant_t variant, float scale, float road, bool in_forest) {
    const bool conifer = variant == TREE_SPRUCE || variant == TREE_FIR;
    const bool low = in_forest && variant != TREE_DEAD && variant != TREE_PINE && !tree_is_from_forest(variant);
    return (conifer || low) && road < WIDEST * tree_crown(variant) * scale;
}

// The differences between single trees, and slow changes between the stands. Conifers all have about the same color.
static vec3_t leaf_tint(rng_t* rng, float x, float z, variant_t variant) {
    const bool conifer = is_spruce_or_fir(variant) || variant == variant_from_tree(TREE_PINE);
    const float stand = 0.5f + 0.5f * noise2(x * 0.010f, z * 0.010f, 370);
    const float random = rng_float(rng), hue = sat(mix(random, stand, 0.35f));
    const float light = rng_range(rng, 0.76f, 1.24f) * mix(1.10f, 0.90f, stand);
    const vec3_t c = vm_lerp(vec3(0.58f, 0.68f, 0.70f), vec3(0.87f, 0.87f, 0.61f), conifer ? 0.50f + 0.4f * hue : hue);
    if (conifer) {
        return vm_mul(c, 1.12f * mix(1.0f, light, 0.6f));
    }
    // the wind turns the leaves of some trees over, their lower side is pale and grey
    const float pale = 0.60f * smooth(0.70f, 0.95f, 7.0f * random - floorf(7.0f * random));
    return vm_mul(vm_lerp(c, vec3(1.00f, 0.98f, 1.15f), pale), 0.72f * light);
}

#define MAX_WIDTH (1.22f)           // see forest_width(), only young conifers are wider

static uint8_t encode(float v, float lo, float hi) {
    return (uint8_t)clampi((int)((v - lo) / (hi - lo) * 255.0f + 0.5f), 0, 255);
}

static void add(
    forest_tree_t* out, int* num, rng_t* rng, float x, float y, float z, variant_t variant, float scale
) {
    if (*num < FOREST_MAX_TREES) {
        const vec3_t tint = leaf_tint(rng, x, z, variant);
        const float mirror = rng_float(rng) < 0.5f ? -1.0f : 1.0f;
        // a young spruce or fir isn't a small copy of an old one, it's much wider in relation to its height
        const float bushy = is_spruce_or_fir(variant) ? 1.08f + 0.50f * (1.0f - smooth(0.25f, 0.65f, scale)) : 1.0f;
        const float width = rng_range(rng, 0.84f, MAX_WIDTH) * bushy * mirror;
        out[(*num)++] = (forest_tree_t){
            .pos = { x, y, z },
            .variant = (uint8_t)variant,
            .turn = (uint8_t)rng_int(rng, 256),
            .scale = (uint8_t)clampi((int)(scale * 127.5f), 1, 255),
            .rank = (uint8_t)rng_int(rng, 256),
            .tint = { encode(tint.x, 0.0f, 1.5f), encode(tint.y, 0.0f, 1.5f), encode(tint.z, 0.0f, 1.5f) },
            .width = encode(width, -FOREST_MAX_WIDTH, FOREST_MAX_WIDTH),
        };
    }
}

// the crown also needs some space
static bool in_crag(float x, float y, float z) {
    return crags_distance(vec3(x, y + 0.5f, z)) < 0.8f || crags_distance(vec3(x, y + 6.0f, z)) < 1.8f;
}

// Low outcrops of the bedrock and loose stones. The large rocks are in world/impl/crags.c
static void add_rock(forest_tree_t* out, int* num, rng_t* rng, float x, float z) {
    if (*num == FOREST_MAX_TREES) {
        return;
    }
    const float s = rng_float(rng);
    const stone_variant_t stone = rng_float(rng) < 0.55f ? STONE_OUTCROP : STONE_LOOSE;
    add(out, num, rng, x, ground_height(x, z) - 0.05f, z, variant_from_stone(stone), 0.45f + 0.75f * s * s);
    forest_tree_t* rock = &out[*num - 1];
    // the layers have the same direction in the whole area
    rock->turn = (uint8_t)((int)(60.0f * noise2(x * 0.002f, z * 0.002f, 372)) + rng_int(rng, 24));
    // not mirrored, this would change the direction of the layers
    rock->width = encode(fabsf(forest_width(rock)), -FOREST_MAX_WIDTH, FOREST_MAX_WIDTH);
}

// Old trees need space for their crowns. The ones in 'out' which come before are already there. With an 'overlap' of
// 0.5, two crowns only touch.
static bool has_space(
    const forest_tree_t* out, int num, float x, float z, tree_variant_t variant, float scale, float overlap
) {
    const float crown = tree_crown(variant) * scale;
    for (int i = 0; i < num; i++) {
        const forest_tree_t* t = &out[i];
        const float dx = t->pos[0] - x, dz = t->pos[2] - z, dist2 = dx * dx + dz * dz;
        // young trees and shrubs can be below the crown
        if (dist2 < MAX_SPACE * MAX_SPACE && variant_is_tree(t->variant) && forest_scale(t) > OLD_SCALE) {
            const float space = overlap * (crown + variant_crown(t->variant) * forest_scale(t));
            if (dist2 < vm_clamp(space * space, MIN_SPACE * MIN_SPACE, MAX_SPACE * MAX_SPACE)) {
                return false;
            }
        }
    }
    return true;
}

static int compare_rank(const void* a, const void* b) {
    return (int)((const forest_tree_t*)a)->rank - (int)((const forest_tree_t*)b)->rank;
}

// Trees and shrubs at the side of a road, with long gaps.
static float roadside_density(float x, float z, const land_info_t* land) {
    const land_type_t type = land->type;
    if (land->road < 0.8f || land->road > 5.5f || type == LAND_YARD || type == LAND_GARDEN || type >= LAND_SPOIL) {
        return 0.0f;
    }
    const float stretch = noise2(x * 0.009f, z * 0.009f, 360) + 0.3f * noise2(x * 0.05f, z * 0.05f, 361);
    return 0.75f * smooth(-0.05f, 0.20f, stretch);
}

// Alders and willows hold the banks of the streams.
static float bank_density(float x, float z, const land_info_t* land) {
    if (land->stream < 0.0f || land->stream > 4.5f || land->type == LAND_GARDEN) {
        return 0.0f;
    }
    const float stretch = noise2(x * 0.010f, z * 0.010f, 364) + 0.3f * noise2(x * 0.06f, z * 0.06f, 365);
    // people cut them in the village
    return (land->type == LAND_YARD ? 0.25f : 0.60f) * smooth(-0.20f, 0.10f, stretch);
}

// Animals keep the pasture open. Thickets grow where thorns or stones protect the young trees, and a few old trees
// stay as a shelter.
#define OLD_TREES (0.004f)
static float pasture_density(float x, float z, land_type_t type) {
    if (type == LAND_MEADOW) {
        return 0.02f;
    }
    if (type == LAND_CLEARED) {
        // seedlings of birches between the stumps
        return 0.10f * smooth(-0.1f, 0.4f, noise2(x * 0.03f, z * 0.03f, 366));
    }
    if (type != LAND_PASTURE && type != LAND_WILD) {
        return 0.0f;
    }
    const float patch = noise2(x * 0.013f, z * 0.013f, 362) + 0.35f * noise2(x * 0.05f, z * 0.05f, 363);
    // more of them next to a forest, so that it doesn't end like a wall
    float forest = 0.0f;
    for (int i = 0; i < 4; i++) {
        const float r = 13.0f;
        forest += 0.25f * landcover_forest(x + (i < 2 ? r : -r), z + ((i & 1) ? r : -r));
    }
    return OLD_TREES + 0.45f * smooth(0.36f, 0.62f, patch + 0.55f * smooth(0.0f, 0.5f, forest));
}

// Bushes and thickets of young trees grow on the old heaps and pits of a mine.
static float regrowth_density(float x, float z, const land_info_t* land) {
    if (land->type != LAND_CLEARED || land->forest > BORDER) {
        return 0.0f;
    }
    return 0.04f + 0.32f * smooth(-0.10f, 0.40f, noise2(x * 0.028f, z * 0.028f, 368));
}

// If this is beside a road through a forest, and not at the real edge of the forest: all open places around are close
// to the road. Without this check, a closed row of wide trees and bushes would grow on both sides, like a tunnel.
#define ROADSIDE (6.5f)             // where the forest starts, see the strips beside the roads in landcover.c
static bool is_forest_road(float x, float z, const land_info_t* land) {
    if (land->road > ROADSIDE + 5.0f) {
        return false;
    }
    int num_open = 0;
    for (int i = 0; i < 8; i++) {
        const float a = step_angle(i, 8), r = 14.0f;
        const land_info_t side = landcover_info(x + r * cosf(a), z + r * sinf(a));
        num_open += side.forest < BORDER && side.road > ROADSIDE ? 1 : 0;
    }
    return num_open < 3;
}

// A forest ends with a closed row of wide trees and with bushes, not with the trunks of high trees.
static bool is_forest_edge(float x, float z, float forest, float r) {
    const bool inside = forest > BORDER;
    for (int i = 0; i < 8; i++) {
        const float a = 0.25f * VECMATH_PI * (float)i;
        if ((landcover_forest(x + r * cosf(a), z + r * sinf(a)) > BORDER) != inside) {
            return true;
        }
    }
    return false;
}

// Hedges and the edges of forests need more plants than there are cells. They are only shrubs and small trees, so
// there's always enough space.
#define LINE_PASSES (2)
static void add_lines(forest_tree_t* out, int* num, rng_t* rng, float x0, float z0) {
    for (int i = 0; i < CELLS * CELLS * LINE_PASSES; i++) {
        const float x = x0 + ((float)(i % CELLS) + rng_float(rng)) * CELL;
        const float z = z0 + ((float)((i / CELLS) % CELLS) + rng_float(rng)) * CELL;
        const float chance = rng_float(rng);
        const land_info_t land = landcover_info(x, z);
        const bool inside = land.forest > BORDER;
        // farmers don't leave any space for bushes in their fields
        const bool rough = inside || land.type == LAND_WILD || land.type == LAND_PASTURE;
        const bool belt = rough && chance < 0.80f && is_forest_edge(x, z, land.forest, SHRUB_BELT);
        if (chance > 0.85f || (inside && !belt) || is_forest_road(x, z, &land)) {
            continue;
        }
        const bool hedge = land.hedge > 0.4f;
        const float roadside = roadside_density(x, z, &land), bank = bank_density(x, z, &land);
        const float regrowth = regrowth_density(x, z, &land);
        if (!belt && !hedge && chance > fmaxf(fmaxf(0.8f * roadside, 0.4f * bank), regrowth)) {
            continue;
        }
        const ground_info_t g = ground_info(x, z);
        if (g.road < 1.3f || g.pad < 2.5f || g.stream < 0.5f || in_crag(x, g.height, z)) {
            continue;
        }
        if (hedge && rng_float(rng) < 0.25f) {
            // the farmers put the stones of their fields here
            add(out, num, rng, x, g.height - 0.1f, z, variant_from_stone(STONE_LOOSE), rng_range(rng, 0.45f, 1.0f));
            continue;
        }
        habitat_site_t site = habitat_site(x, z, &g, &land);
        if (site.habitat != HABITAT_BROOK) {
            site.habitat = belt ? HABITAT_MANTLE : (hedge ? HABITAT_HEDGE : HABITAT_ROADSIDE);
            site.habitat = regrowth > 0.0f && !belt ? HABITAT_PIONEER : site.habitat;
            site.light = 1.0f;
        }
        const tree_variant_t variant = habitat_choose_tree(rng, &site, x, z, GROWTH_YOUNG);
        const bool shrub = tree_trunk(variant) < 0.08f;
        const float size = belt ? 1.25f : 1.0f;
        const float scale = size * (shrub ? rng_range(rng, 0.45f, 0.95f) : rng_range(rng, 0.25f, 0.5f));
        if (belt && hangs_into_road(variant, scale, g.road, true)) {
            continue;
        }
        add(out, num, rng, x, g.height - 0.05f, z, variant_from_tree(variant), scale);
    }
}

// The animals of the town graze on the slopes around Schwarzenberg. They don't eat thorns, and young trees grow between
// them: groups of bushes with a few birches, and open grass in between. The random numbers are separate from the ones of
// the other trees, so this doesn't move them.
#define SCRUB_CELLS (40)
#define SCRUB_RANGE (1700.0f)
#define SCRUB_COTTAGES (330.0f)
static void add_scrub(forest_tree_t* out, int* num, rng_t* rng, float x0, float z0) {
    const vec2_t town = settlement_place(0)->pos;
    const float half = 0.5f * FOREST_TILE, cell = FOREST_TILE / SCRUB_CELLS;
    if (vm_distance(vec2(x0 + half, z0 + half), town) > SCRUB_RANGE + FOREST_TILE) {
        return;
    }
    for (int i = 0; i < SCRUB_CELLS * SCRUB_CELLS; i++) {
        const float x = x0 + ((float)(i % SCRUB_CELLS) + rng_float(rng)) * cell;
        const float z = z0 + ((float)(i / SCRUB_CELLS) + rng_float(rng)) * cell;
        const float chance = rng_float(rng), kind = rng_float(rng), size = rng_float(rng);
        const float group = noise2(x * 0.016f, z * 0.016f, 374) + 0.45f * noise2(x * 0.06f, z * 0.06f, 375);
        const float near = smooth(SCRUB_RANGE, 0.8f * SCRUB_RANGE, vm_distance(vec2(x, z), town));
        if (chance > near * (0.018f + 0.42f * smooth(0.05f, 0.45f, group))) {
            continue;
        }
        const land_info_t land = landcover_info(x, z);
        // also next to the cottages below the town wall, but not between the garden beds behind it
        const bool cottages = land.type == LAND_GARDEN && vm_distance(vec2(x, z), town) < SCRUB_COTTAGES;
        const bool grazed = land.type == LAND_PASTURE || land.type == LAND_WILD || cottages;
        if (!grazed || land.forest > THICKET || land.hedge > 0.4f || settlement_in_wall(x, z)) {
            continue;
        }
        const ground_info_t g = ground_info(x, z);
        if (g.road < 2.0f || g.pad < 3.0f || g.stream < 0.5f || in_crag(x, g.height, z)) {
            continue;
        }
        if (kind < 0.22f && !cottages) {
            const tree_variant_t birch = kind < 0.14f ? TREE_BIRCH + 1 : TREE_BIRCH;
            const float scale = mix(0.55f, 1.0f, size);
            if (has_space(out, *num, x, z, birch, scale, 0.40f)) {
                add(out, num, rng, x, g.height - 0.05f, z, variant_from_tree(birch), scale);
            }
            continue;
        }
        const tree_variant_t shrub = kind < 0.62f ? TREE_THORN : (kind < 0.85f ? TREE_HAZEL :
            (kind < 0.94f ? TREE_SALLOW : TREE_ROWAN));
        add(out, num, rng, x, g.height - 0.05f, z, variant_from_tree(shrub), mix(0.45f, 1.05f, size * size));
    }
}

typedef struct { float lo, hi; } range_t;

// the height of the ground below a stone, or below a group of them
static range_t ground_below(float x, float z, float height, float radius) {
    range_t res = { height, height };
    for (int i = 0; i < 10; i++) {
        const float a = step_angle(i, 5) + (i < 5 ? 0.0f : 0.6f), r = i < 5 ? radius : 0.55f * radius;
        const float h = ground_height(x + r * cosf(a), z + r * sinf(a));
        res.lo = fminf(res.lo, h);
        res.hi = fmaxf(res.hi, h);
    }
    return res;
}

// instead of a group where the ground is too steep for it
static void add_small_stones(forest_tree_t* out, int* num, rng_t* rng, float x0, float z0, float level) {
    for (int i = 0; i < 4; i++) {
        const float x = x0 + rng_range(rng, -0.8f, 0.8f), z = z0 + rng_range(rng, -0.8f, 0.8f);
        const float scale = rng_range(rng, 0.25f, 0.65f);
        const ground_info_t g = ground_info(x, z);
        if (g.shore < 0.25f && g.road > 1.0f && g.pad > 0.3f && level - g.height < 0.25f) {
            const range_t below = ground_below(x, z, g.height, 0.8f * stone_radius(STONE_ROUND) * scale);
            add(out, num, rng, x, below.lo + 0.05f * scale, z, variant_from_stone(STONE_ROUND), scale);
        }
    }
}

// the water washed the earth away and left the stones, most of them where it's steep
static void add_stones(forest_tree_t* out, int* num, rng_t* rng, float x0, float z0) {
    const stream_point_t* points = streams_points();
    for (int k = 0; k < streams_num(); k++) {
        const stream_t* s = streams_get(k);
        for (int i = s->first; i < s->first + s->num - 1; i++) {
            const stream_point_t *a = &points[i], *b = &points[i + 1];
            if (a->pos.x < x0 || a->pos.x >= x0 + FOREST_TILE || a->pos.y < z0 || a->pos.y >= z0 + FOREST_TILE) {
                continue;
            }
            const vec2_t dir = vm_sub(b->pos, a->pos);
            const float len = fmaxf(vm_length(dir), 0.1f), steep = sat(12.0f * (b->level - a->level) / len);
            const float many = 0.9f + 1.1f * noise2(a->pos.x * 0.02f, a->pos.y * 0.02f, 380);
            const float per_meter = (0.6f + 0.2f * a->width) * (0.6f + steep) * vm_clamp(many, 0.25f, 1.6f);
            const int count = (int)(per_meter * len + rng_float(rng));
            for (int j = 0; j < count; j++) {
                const float t = rng_float(rng), side = rng_range(rng, -1.0f, 1.0f) * (0.5f * a->width + 0.25f) / len;
                const float x = a->pos.x + dir.x * t - dir.y * side, z = a->pos.y + dir.y * t + dir.x * side;
                const float size = rng_float(rng);
                const bool large = rng_float(rng) < 0.35f + 0.25f * steep;
                const ground_info_t g = ground_info(x, z);
                if (g.shore > 0.25f || g.road < 1.0f || g.pad < 0.3f) {
                    continue;
                }
                const float level = mix(a->level, b->level, t);
                if (!large && level - g.height > 0.35f) {
                    // nobody would see it
                    continue;
                }
                if (!large) {
                    // the stones of a group have the same height, so it must be smaller where the ground isn't flat
                    float scale = 0.7f + 0.8f * size;
                    range_t below = ground_below(x, z, g.height, MAX_WIDTH * stone_radius(STONE_PEBBLES) * scale);
                    for (int k = 0; k < 3 && below.hi - below.lo > 0.17f * scale; k++) {
                        scale *= 0.65f;
                        below = ground_below(x, z, g.height, MAX_WIDTH * stone_radius(STONE_PEBBLES) * scale);
                    }
                    if (below.hi - below.lo < 0.22f * scale) {
                        add(out, num, rng, x, below.lo + 0.03f * scale, z, variant_from_stone(STONE_PEBBLES), scale);
                    } else {
                        add_small_stones(out, num, rng, x, z, level);
                    }
                    continue;
                }
                // at the lower side of a slope, it would hang in the air
                const float low = ground_below(x, z, g.height, 0.25f + 0.1f * size).lo;
                const float depth = fmaxf(level - low, 0.0f);
                // most of them are high enough to be seen above the water
                const float above = (depth + 0.06f + 0.30f * size * size) / stone_height(STONE_ROUND);
                const float max = 0.45f + 0.35f * a->width;
                const bool visible = rng_float(rng) < 0.75f && above < max;
                const float scale = visible ? above : (0.3f + 0.5f * size) * fminf(max, 1.0f);
                const range_t below = ground_below(x, z, low, 0.8f * stone_radius(STONE_ROUND) * scale);
                add(out, num, rng, x, below.lo, z, variant_from_stone(STONE_ROUND), scale);
            }
        }
    }
}

// People from the villages cut their firewood in small groups of trees next to the forest, and carried everything home,
// also the branches. Only the stumps are left.
static float stump_density(float x, float z, land_type_t type, float forest) {
    if (forest > BORDER) {
        return 0.006f;
    }
    const float patch = smooth(0.12f, 0.40f, noise2(x * 0.021f, z * 0.021f, 367));
    return type == LAND_CLEARED ? 0.03f + 0.14f * patch : 0.10f * patch;
}

static bool is_near_forest(float x, float z, float r) {
    for (int i = 0; i < 6; i++) {
        if (landcover_forest(x + r * cosf(step_angle(i, 6)), z + r * sinf(step_angle(i, 6))) > THICKET) {
            return true;
        }
    }
    return false;
}

int forest_build_tile(int tx, int tz, forest_tree_t* out) {
    rng_t rng = rng_init(hash2(tx, tz));
    const float x0 = (float)tx * FOREST_TILE, z0 = (float)tz * FOREST_TILE;
    int num = 0;
    for (int i = 0; i < settlement_num_trees(); i++) {
        const village_tree_t* t = settlement_tree(i);
        const float x = t->pos.x, z = t->pos.y;
        if (x >= x0 && z >= z0 && x < x0 + FOREST_TILE && z < z0 + FOREST_TILE) {
            const float size = t->scale * rng_range(&rng, 0.9f, 1.15f);
            const tree_variant_t variant = t->hop ? TREE_HOP : (t->fruit ? TREE_APPLE : TREE_LINDEN);
            add(out, &num, &rng, x, ground_height(x, z) - 0.05f, z, variant_from_tree(variant), size);
        }
    }
    for (int i = 0; i < CELLS * CELLS * FOREST_PASSES; i++) {
        const float x = x0 + ((float)(i % CELLS) + rng_range(&rng, 0.08f, 0.92f)) * CELL;
        const float z = z0 + ((float)((i / CELLS) % CELLS) + rng_range(&rng, 0.08f, 0.92f)) * CELL;
        const float chance = rng_float(&rng);
        const land_info_t land = landcover_info(x, z);
        const float forest = land.forest;
        // the other passes only fill the holes in the canopy
        const bool fill = i >= CELLS * CELLS;
        if (fill && (forest <= BORDER || !has_space(out, num, x, z, TREE_SPRUCE, 0.0f, 0.34f))) {
            continue;
        }
        const land_type_t type = land.type;
        // most cells are empty, so check the cheap things first
        const bool cleared = type == LAND_CLEARED;
        const bool rough = !fill && (forest > BORDER || type == LAND_WILD || type == LAND_PASTURE || cleared);
        const float hedge = forest < BORDER ? land.hedge : 0.0f;
        // many on steep slopes, but hardly any in the meadows, because people use the stones
        const float rocky = forest > BORDER ? 0.025f : 0.006f;
        const bool rock = rough && chance > 1.0f - fmaxf(rocky, 0.12f * smooth(0.50f, 0.95f, land.slope));
        const bool stump = !rock && rough && chance > 1.0f - stump_density(x, z, type, forest);
        const bool forest_road = is_forest_road(x, z, &land);
        const float roadside = forest < BORDER && !forest_road ? roadside_density(x, z, &land) : 0.0f;
        // no gaps in the first row
        const bool edge = forest > BORDER && !forest_road && is_forest_edge(x, z, forest, FIRST_ROW);
        float density = edge ? 1.0f : 0.90f;
        if (forest < BORDER) {
            density = fmaxf(fmaxf(pasture_density(x, z, type), roadside), hedge > 0.4f ? 0.80f : 0.0f);
            density = fmaxf(density, fmaxf(bank_density(x, z, &land), forest > THICKET ? 0.30f : 0.0f));
            // only a few bushes
            density = forest_road ? 0.04f : density;
        }
        if (chance > density && !rock && !stump) {
            continue;
        }
        const ground_info_t g = ground_info(x, z);
        if (g.road < 1.3f || g.pad < 2.5f || g.stream < 0.5f || in_crag(x, g.height, z)) {
            continue;
        }
        if (rock) {
            add_rock(out, &num, &rng, x, z);
            continue;
        }
        if (stump && chance > density) {
            if (is_near_forest(x, z, 26.0f)) {
                add(out, &num, &rng, x, g.height, z, VARIANT_STUMP, rng_range(&rng, 0.7f, 1.35f));
                // broadleaf trees grow again from the stump, conifers don't
                if (rng_float(&rng) < 0.45f) {
                    const variant_t shoots = variant_from_tree(TREE_HAZEL);
                    add(out, &num, &rng, x, g.height - 0.05f, z, shoots, rng_range(&rng, 0.26f, 0.55f));
                }
            }
            continue;
        }
        habitat_site_t site = habitat_site(x, z, &g, &land);
        float scale = rng_range(&rng, 0.72f, 1.12f);
        // Young trees, most of them where the forest grows back. Below old trees it's too dark.
        float young = site.habitat == HABITAT_PIONEER ? 0.35f : (site.habitat == HABITAT_MANTLE ? 0.30f : 0.04f);
        if (forest < BORDER && site.habitat != HABITAT_BROOK) {
            young = 0.55f;
            site.habitat = hedge > 0.4f ? HABITAT_HEDGE : (roadside > 0.0f ? HABITAT_ROADSIDE : HABITAT_PASTURE);
            if (site.habitat == HABITAT_PASTURE && (forest > THICKET || cleared)) {
                site.habitat = HABITAT_PIONEER;
            }
            if (site.habitat == HABITAT_PASTURE && chance < OLD_TREES) {
                young = 0.0f;
                scale = rng_range(&rng, 0.95f, 1.2f);
            }
        }
        // where old trees fell, the forest grows back
        const bool closed = forest > BORDER && !edge;
        if (edge) {
            site.habitat = site.habitat == HABITAT_BROOK ? HABITAT_BROOK : site.forest;
            young = 0.0f;
        }
        const float gap = noise2(x * 0.045f, z * 0.045f, 371);
        young = closed ? fmaxf(young, 0.60f * smooth(0.42f, 0.62f, gap)) : young;
        const bool is_young = !fill && rng_float(&rng) < young;
        const growth_t growth = is_young ? GROWTH_YOUNG : (closed ? GROWTH_FOREST : GROWTH_OPEN);
        tree_variant_t variant = habitat_choose_tree(&rng, &site, x, z, growth);
        if (is_young) {
            scale *= rng_range(&rng, 0.35f, 0.7f);
        }
        if (closed && !is_young) {
            // the wood was used, so not all stands are old
            const float age = noise2(x * 0.011f, z * 0.011f, 372) + 0.4f * noise2(x * 0.035f, z * 0.035f, 373);
            scale *= mix(0.76f, 1.12f, smooth(-0.45f, 0.30f, age));
        }
        // some stands of conifers were killed by storms and beetles
        const float dead = 0.02f + 0.55f * smooth(0.34f, 0.60f, noise2(x * 0.012f, z * 0.012f, 330));
        if (variant < TREE_BEECH && !is_young && !edge && rng_float(&rng) < dead) {
            variant = TREE_DEAD;
        }
        // the trees get smaller in the cold and windy places
        scale *= 1.0f - 0.38f * smooth(300.0f, 540.0f, g.height);
        if (hangs_into_road(variant, scale, g.road, forest_road || forest > THICKET)) {
            const bool conifer = variant == TREE_SPRUCE || variant == TREE_FIR;
            if (forest < BORDER || (!forest_road && site.light > 0.25f) || !conifer) {
                continue;
            }
            // a road inside of a forest is too narrow for wide trees
            variant = variant == TREE_FIR ? TREE_FIR_FOREST : TREE_SPRUCE_FOREST;
        }
        if (forest > THICKET && !is_young && !has_space(out, num, x, z, variant, scale, edge ? 0.34f : 0.42f)) {
            continue;
        }
        add(out, &num, &rng, x, g.height - 0.05f, z, variant_from_tree(variant), scale);
    }
    add_lines(out, &num, &rng, x0, z0);
    add_stones(out, &num, &rng, x0, z0);
    rng_t scrub_rng = rng_init(hash3(tx, tz, 376));
    add_scrub(out, &num, &scrub_rng, x0, z0);
    qsort(out, (size_t)num, sizeof(forest_tree_t), compare_rank);
    return num;
}
