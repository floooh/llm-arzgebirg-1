// LLM maintained
#include <assert.h>
#include <stdlib.h>
#include "vegetation/impl/plants.h"
#include "vegetation/impl/foliage_map.h"
#include "vegetation/impl/habitat.h"
#include "render/culling.h"
#include "render/tiles.h"
#include "base/common.h"
#include "procgen/foliage.h"
#include "base/noise.h"
#include "base/rng.h"
#include "world/ground.h"
#include "world/landcover.h"
#include "world/crags.h"
#include "vegetation.glsl.h"

#define GRID (16)                       // tiles of a layer in the cache, in both directions
// LAYER_LOW
#define TILE (12.0f)
#define CELLS (30)                      // plants in a tile, in both directions
#define MAX_PLANTS (CELLS * CELLS)
#define NUM_SHORT (2)                   // tufts of short grass for each tuft of grass, only close to the camera
#define MAX_ITEMS ((1 + NUM_SHORT) * MAX_PLANTS)
#define SHORT_RANGE (0.42f)             // part of the range, all of it has disappeared there
#define SHORT_SPREAD (0.35f)            // distance from the tuft, so it can be outside of its tile
// LAYER_HERBS
#define HERB_TILE (24.0f)
#define HERB_PARTS (4)                  // parts of a tile, in both directions. Most of them have no road or stream
#define HERB_CELLS (15)                 // plants in a part, in both directions. The same distance as with CELLS
#define MAX_HERBS (512)

#define REACH_STEPS (32)
#define CROP_FULL (0.70f)               // also in common.glsl
#define NUM_PLANES (2)

// see TILES_ITEM_SIZE
typedef struct {
    float pos[3];
    // width and height are in 1/64 meters, the upper 2 bits of the cell are the shadow of a forest
    uint8_t cell, turn, width, height;
    uint8_t tint[3];                    // square root of the color
    uint8_t rank;                       // for herbs: pack_slope()
} plant_t;
static_assert(sizeof(plant_t) == TILES_ITEM_SIZE, "wrong size");

typedef struct {
    bool valid;
    int x, z;
    // How many plants, from the start of the tile, are still visible at this distance: 0 is at the camera, REACH_STEPS
    // would be the end of the range.
    int num[REACH_STEPS];
    vec3_t lo, hi;
} plant_tile_t;

// The high herbs beside roads and water are visible from much further away than everything else, but there are only a
// few of them. So they have their own, larger tiles.
typedef enum { LAYER_LOW, LAYER_HERBS, NUM_LAYERS } layer_id_t;

typedef struct {
    tiles_t* items;                     // the plants of all tiles
    plant_tile_t tiles[GRID * GRID];
    float range;
} layer_t;

typedef struct {
    plant_t items[MAX_ITEMS];
    int num;
} plant_list_t;
static_assert(MAX_HERBS <= MAX_ITEMS, "both layers use the same list");

static struct {
    sg_pipeline pip;
    layer_t layers[NUM_LAYERS];
} state;

static float tile_size(layer_id_t id) {
    return id == LAYER_HERBS ? HERB_TILE : TILE;
}

void plants_init(void) {
    // see shape_vertex() in the shader
    uint16_t indices[NUM_PLANES * 12];
    int num = 0;
    for (int i = 0; i < NUM_PLANES * 2; i++) {
        const int a = i / 2 * 6 + 2 * (i & 1);
        const int quad[6] = { a, a + 1, a + 3, a, a + 3, a + 2 };
        for (int k = 0; k < 6; k++) {
            indices[num++] = (uint16_t)quad[k];
        }
    }
    for (int i = 0; i < NUM_LAYERS; i++) {
        state.layers[i].items = tiles_create(&(tiles_desc_t){
            .max_tiles = GRID * GRID,
            .max_items = i == LAYER_HERBS ? MAX_HERBS : MAX_ITEMS,
            .shape_verts = NUM_PLANES * 6,
            .indices = indices,
            .num_indices = COUNTOF(indices),
            .label = i == LAYER_HERBS ? "herbs" : "plants",
        });
    }
    state.pip = tiles_make_pipeline(state.layers[LAYER_LOW].items, RENDER_SCENE, &(sg_pipeline_desc){
        .shader = sg_make_shader(plant_shader_desc(sg_query_backend())),
        .alpha_to_coverage_enabled = true,
        .label = "plant-pipeline",
    });
}

typedef struct { foliage_cell_t cell; float chance, width, height; } choice_t;

// What blooms in late summer. A species grows in patches, and not everywhere: see "Flowers" in docs/spec/history.md
static choice_t choose_flower(land_type_t type, float x, float z, choice_t c) {
    const float n = noise2(x * 0.055f, z * 0.055f, 405) + 0.45f * noise2(x * 0.35f, z * 0.35f, 406);
    switch (type) {
        case LAND_MEADOW:
            c.cell = n > -0.12f ? FOLIAGE_KNAPWEED : (n > -0.38f ? FOLIAGE_YARROW : FOLIAGE_HAREBELL);
            break;
        case LAND_PASTURE: case LAND_FALLOW:
            c.cell = n > 0.32f ? FOLIAGE_KNAPWEED : (n > -0.02f ? FOLIAGE_YARROW : FOLIAGE_HAREBELL);
            break;
        case LAND_GARDEN: case LAND_YARD: c.cell = n > -0.15f ? FOLIAGE_YARROW : FOLIAGE_HAREBELL; break;
        // at the edge of the forest and where it was cut, with gaps between the patches
        default:
            if (n > 0.10f) {
                c.cell = FOLIAGE_GOLDENROD;
            } else if (n < -0.25f) {
                c.cell = FOLIAGE_HAREBELL;
            }
            break;
    }
    const float size = c.cell == FOLIAGE_HAREBELL ? 0.85f : 1.05f;
    c.width *= size;
    c.height *= size;
    return c;
}

// The light decides how much grows below the trees. See "Forest" in docs/spec/history.md
static choice_t choose_in_forest(
    float x, float z, const ground_info_t* g, const land_info_t* land, float r, float clump, float fine
) {
    const habitat_site_t site = habitat_site(x, z, g, land);
    // the canopy is closed right behind the edge
    const float edge = smooth(0.60f, 0.45f, land->forest);
    switch (site.habitat) {
        case HABITAT_MANTLE:
        case HABITAT_PIONEER:
            // high herbs and grass, the only place in the forest with flowers
            if (r < edge * (0.10f + 0.12f * clump)) {
                return choose_flower(LAND_WILD, x, z, (choice_t){ FOLIAGE_GRASS, 0.9f, 0.70f, 0.62f });
            }
            return (choice_t){ clump > 0.25f ? FOLIAGE_BLUEBERRY : (r > 0.94f ? FOLIAGE_FERN : FOLIAGE_GRASS),
                               mix(0.14f, 0.80f, edge), 0.75f, 0.60f + 0.20f * fine };
        case HABITAT_BROOK:
        case HABITAT_RAVINE:
            // it's always wet
            return r < 0.65f ? (choice_t){ FOLIAGE_FERN, 0.42f + 0.5f * fine, 1.35f, 0.98f }
                             : (choice_t){ FOLIAGE_GRASS, 0.42f + 0.5f * fine, 1.20f, 0.80f };
        case HABITAT_ROCKY:
            return (choice_t){ clump > -0.05f ? FOLIAGE_BLUEBERRY : FOLIAGE_GRASS, 0.60f, 0.70f, 0.36f };
        default: break;
    }
    // Old trees take nearly all of the light, so the floor is bare. Only a few groups of blueberries below spruces, and
    // of ferns.
    const float open = smooth(0.25f, 0.75f, site.conifers + 0.4f * clump);
    if (clump > mix(0.65f, 0.42f, open)) {
        return (choice_t){ FOLIAGE_BLUEBERRY, 0.45f, 0.75f, 0.38f };
    }
    if (clump < -0.50f) {
        return (choice_t){ FOLIAGE_FERN, 0.18f, 1.40f, 0.95f };
    }
    return (choice_t){ FOLIAGE_GRASS, 0.05f * smooth(0.20f, 0.50f, fine) + 0.002f, 0.5f, 0.3f };
}

// open land, 'flowers' is only needed for the ones which can be something else than grass
static choice_t choose_in_open(land_type_t type, bool flowers, float clump, float fine) {
    switch (type) {
        case LAND_RYE: return (choice_t){ FOLIAGE_RYE, 1.0f, 0.95f, 1.45f };
        case LAND_OATS: return (choice_t){ FOLIAGE_OATS, 1.0f, 0.95f, 1.05f };
        case LAND_MEADOW: return (choice_t){ FOLIAGE_GRASS, 1.0f, 0.70f, 0.62f + 0.15f * clump };
        case LAND_PASTURE: return (choice_t){ FOLIAGE_GRASS, 0.92f, 0.50f, 0.30f + 0.16f * clump };
        case LAND_FALLOW: return (choice_t){ FOLIAGE_GRASS, 0.75f, 0.60f, 0.45f + 0.25f * clump };
        case LAND_GARDEN: return (choice_t){ FOLIAGE_GRASS, 0.9f, 0.55f, 0.38f + 0.1f * clump };
        case LAND_YARD: return (choice_t){ FOLIAGE_GRASS, 0.45f + 0.8f * clump, 0.42f, 0.24f + 0.1f * clump };
        case LAND_WILD:
            return (choice_t){ clump > 0.25f && !flowers ? FOLIAGE_BLUEBERRY : FOLIAGE_GRASS, 0.95f,
                               0.65f, 0.48f + 0.15f * fine };
        case LAND_SPOIL: return (choice_t){ FOLIAGE_GRASS, 0.03f + 0.25f * smooth(0.3f, 0.7f, clump), 0.45f, 0.22f };
        case LAND_CLEARED:
            return (choice_t){ clump < -0.3f && !flowers ? FOLIAGE_BLUEBERRY : FOLIAGE_GRASS,
                               0.8f, 0.65f, 0.42f + 0.2f * fine };
        case LAND_STUBBLE: return (choice_t){ FOLIAGE_RYE, 0.60f, 0.45f, 0.17f };
        default: return (choice_t){ FOLIAGE_GRASS, 0.05f, 0.5f, 0.2f };
    }
}

// Grain was sown by hand on poor soil, so it's nowhere the same: low and thin in the furrows and on bad ground, with
// weeds in the gaps, and not ripe everywhere at the same time. Changes the color of the plant, too.
static choice_t choose_grain(rng_t* rng, float x, float z, choice_t c, vec3_t* color) {
    // the same furrows as in draw_field() in terrain.glsl
    const int px = clampi((int)((x + WORLD_HALF) / LANDMAP_CELL), 0, LANDMAP_SIZE - 1);
    const int pz = clampi((int)((z + WORLD_HALF) / LANDMAP_CELL), 0, LANDMAP_SIZE - 1);
    const int bits = landcover_maps()->control[4 * (pz * LANDMAP_SIZE + px) + 1];
    const float angle = ((float)(bits >> 4) + 0.5f) / 16.0f * VECMATH_PI;
    const float furrow = smooth(0.45f, 1.0f, -sinf((z * cosf(angle) - x * sinf(angle)) * 1.05f));
    const float soil = noise2(x * 0.045f, z * 0.045f, 411), fine = noise2(x * 0.35f, z * 0.35f, 412);
    const float bad = smooth(0.22f, 0.65f, soil + 0.5f * fine), gap = fmaxf(0.65f * furrow, 0.60f * bad);
    if (rng_float(rng) < 0.60f * gap) {
        const float light = rng_range(rng, 0.8f, 1.2f);
        *color = vec3(0.091f * light, 0.127f * light, 0.044f * light);
        // higher than CROP_FLOOR in common.glsl, otherwise the raised terrain would hide them
        return (choice_t){ FOLIAGE_GRASS, 1.0f, 0.75f, c.height * (0.66f + 0.15f * fine) };
    }
    c.chance = 1.0f - 0.8f * gap;
    c.height *= 1.0f + 0.14f * noise2(x * 0.09f, z * 0.09f, 413) + 0.10f * fine - 0.28f * furrow - 0.18f * bad;
    // pale where it's dry, green where it's late
    const float ripe = noise2(x * 0.028f, z * 0.028f, 414) + 0.35f * fine + rng_range(rng, -0.25f, 0.25f);
    const vec3_t pale = vec3(1.10f, 1.10f, 1.20f), green = vec3(0.70f, 0.88f, 0.62f);
    const vec3_t tint = ripe > 0.0f ? vm_lerp(vec3(1.0f, 1.0f, 1.0f), pale, fminf(1.6f * ripe, 1.0f))
                                    : vm_lerp(vec3(1.0f, 1.0f, 1.0f), green, fminf(-1.6f * ripe, 1.0f));
    *color = vec3(color->x * tint.x, color->y * tint.y, color->z * tint.z);
    return c;
}

// The plants of LAYER_HERBS: all of choose_herb(), and most of choose_on_bank().
static bool is_herb(foliage_cell_t cell) {
    return cell >= FOLIAGE_TANSY && cell <= FOLIAGE_BALSAM;
}

// The groups of high herbs beside a road. 'size' is lower at the edge of a group. Nearly all plants of a group are the
// same species, mixed ones look like a flower bed. See "Herbs" in docs/spec/history.md
static choice_t choose_herb(float x, float z, float size) {
    const float n = noise2(x * 0.075f, z * 0.075f, 408) + 0.15f * noise2(x * 1.1f, z * 1.1f, 409);
    if (n > 0.24f) {
        return (choice_t){ FOLIAGE_MUGWORT, 1.6f, 0.80f * size, 1.20f * size };
    } else if (n > 0.02f) {
        return (choice_t){ FOLIAGE_TANSY, 1.6f, 0.80f * size, 0.95f * size };
    } else if (n > -0.20f) {
        return (choice_t){ FOLIAGE_SCABIOUS, 1.6f, 0.75f * size, 0.80f * size };
    }
    return (choice_t){ FOLIAGE_TOADFLAX, 1.6f, 0.65f * size, 0.62f * size };
}

// The strip beside a brook or river, where nobody mows: groups of high herbs, and sedge and grass between them. Here,
// too, nearly all plants of a group are the same species. See "Plants beside the water" in docs/spec/history.md
#define BANK_WIDTH (2.8f)
static bool is_bank(float x, float z, const ground_info_t* g) {
    return g->stream < BANK_WIDTH + 1.8f * noise2(x * 0.07f, z * 0.07f, 415);
}

static choice_t choose_on_bank(float x, float z, const ground_info_t* g, const land_info_t* land, float r, float fine) {
    const float n = noise2(x * 0.065f, z * 0.065f, 416) + 0.15f * noise2(x * 1.1f, z * 1.1f, 417);
    const float patch = smooth(-0.25f, 0.25f, noise2(x * 0.17f, z * 0.17f, 418));
    const bool village = land->type == LAND_YARD || land->type == LAND_GARDEN;
    const float size = 0.72f + 0.28f * patch, shade = smooth(0.25f, 0.55f, land->forest);
    // it ends in the water, and not with the highest plants
    const float near = smooth(0.0f, 0.5f, g->stream);
    if (r < patch * near * (village ? 0.20f : 0.38f)) {
        if (n > 0.16f) {
            // loose and with different heights, otherwise it looks like a field of lavender
            const float high = size * (0.80f + 0.35f * fine);
            return fine > -0.10f ? (choice_t){ FOLIAGE_MINT, 1.6f, 0.80f * high, 0.95f * high }
                                 : (choice_t){ FOLIAGE_GRASS, 1.0f, 0.75f, 0.70f + 0.20f * fine };
        }
        if (shade > 0.5f) {
            return n > -0.25f ? (choice_t){ FOLIAGE_BALSAM, 1.6f, 0.75f * size, 0.68f * size }
                              : (choice_t){ FOLIAGE_FERN, 0.9f, 1.35f, 0.98f };
        }
        // the highest plant has small groups, and single ones between the others
        return n < -0.42f || r < 0.02f ? (choice_t){ FOLIAGE_ANGELICA, 1.6f, 0.95f * size, 1.30f * size }
                                       : (choice_t){ FOLIAGE_MEADOWSWEET, 1.6f, 0.85f * size, 1.10f * size };
    }
    if (g->stream < 1.3f) {
        return (choice_t){ r < 0.85f ? FOLIAGE_SEDGE : FOLIAGE_FERN, 0.75f + 0.4f * fine, 0.65f, 0.8f };
    }
    return (choice_t){ FOLIAGE_GRASS, mix(1.0f, 0.5f, shade), 0.75f, 0.60f + 0.20f * fine };
}

#define ROADSIDE_WIDTH (1.9f)
static bool is_roadside(float x, float z, const ground_info_t* g) {
    return g->road > 0.35f && g->road < ROADSIDE_WIDTH + 1.0f * noise2(x * 0.09f, z * 0.09f, 410);
}

static choice_t choose(rng_t* rng, float x, float z, const ground_info_t* g, const land_info_t* land) {
    const float r = rng_float(rng);
    const float clump = noise2(x * 0.13f, z * 0.13f, 400), fine = noise2(x * 0.4f, z * 0.4f, 401);
    if (is_bank(x, z, g)) {
        return choose_on_bank(x, z, g, land, r, fine);
    }
    if (land->forest > 0.4f) {
        return choose_in_forest(x, z, g, land, r, clump, fine);
    }
    land_type_t type = land->type;
    if (type != LAND_SPOIL && is_roadside(x, z, g)) {
        // Nobody mows or plows right beside a road, so high grass and herbs grow there. In a village, they are only in
        // a few places where nobody walks.
        const bool field = type == LAND_RYE || type == LAND_OATS || type == LAND_STUBBLE || type == LAND_PLOWED;
        const bool village = type == LAND_YARD || type == LAND_GARDEN;
        const float n = noise2(x * 0.20f, z * 0.20f, 407);
        const float group = village ? smooth(0.20f, 0.60f, n) : smooth(-0.05f, 0.50f, n);
        type = field ? LAND_FALLOW : type;
        if (r < (village ? 0.40f : 0.55f) * group) {
            return choose_herb(x, z, 0.60f + 0.40f * group);
        }
        if (!village) {
            const choice_t grass = { FOLIAGE_GRASS, 1.6f, 0.75f, 0.66f + 0.20f * fine };
            return r > 0.95f ? choose_flower(type, x, z, grass) : grass;
        }
    }
    const bool flowers = r < 0.015f + 0.10f * fmaxf(clump, 0.0f);
    const choice_t c = choose_in_open(type, flowers, clump, fine);
    return flowers && c.cell == FOLIAGE_GRASS && type != LAND_SPOIL && type != LAND_STUBBLE && type != LAND_PLOWED
        ? choose_flower(type, x, z, c) : c;
}

// Short grass around a tuft, otherwise one sees the bare ground between the tufts from close up.
static plant_t short_grass(rng_t* rng, float x, float z, uint8_t shadow, vec3_t color, float height) {
    const float px = x + rng_range(rng, -SHORT_SPREAD, SHORT_SPREAD);
    const float pz = z + rng_range(rng, -SHORT_SPREAD, SHORT_SPREAD);
    // fresh blades between the dry ones
    const vec3_t tint = vm_lerp(color, vec3(0.076f, 0.115f, 0.031f), rng_range(rng, 0.1f, 0.6f));
    // see vs_plant for the distance which belongs to a rank
    const float max_rank = (SHORT_RANGE - 0.35f) / 0.65f;
    return (plant_t){
        .pos = { px, ground_height(px, pz) - 0.02f, pz },
        .cell = (uint8_t)(FOLIAGE_SEDGE | shadow),
        .turn = (uint8_t)rng_int(rng, 256),
        .width = (uint8_t)(rng_range(rng, 0.50f, 0.80f) * 64.0f),
        .height = (uint8_t)clampi((int)(height * rng_range(rng, 0.7f, 1.25f) * 64.0f), 1, 255),
        .tint = { to_u8(sqrtf(tint.x)), to_u8(sqrtf(tint.y)), to_u8(sqrtf(tint.z)) },
        .rank = (uint8_t)(rng_float(rng) * max_rank * 255.0f),
    };
}

// The distance where a plant has disappeared, as a part of the range. The same as 'limit' in vs_plant.
static float plant_reach(const plant_t* p) {
    const foliage_cell_t cell = (foliage_cell_t)(p->cell & 63);
    if (is_herb(cell)) {
        return 1.0f;
    }
    const float rank = (float)p->rank / 255.0f;
    const bool grain = cell >= FOLIAGE_RYE && cell <= FOLIAGE_OATS && (float)p->height / 64.0f > 0.3f;
    return grain ? mix(CROP_FULL + 0.12f, 1.0f, rank) : 0.35f + 0.65f * rank;
}

static int compare_plants(const void* a, const void* b) {
    const float ra = plant_reach(a), rb = plant_reach(b);
    return (ra < rb) - (ra > rb);
}

// The plants which are visible from far away come first, so that a tile in the distance doesn't draw the others.
static void sort_plants(plant_tile_t* t, plant_t* plants, int num) {
    qsort(plants, (size_t)num, sizeof(plant_t), compare_plants);
    for (int i = 0, n = num; i < REACH_STEPS; i++) {
        while (n > 0 && plant_reach(&plants[n - 1]) <= (float)i / REACH_STEPS) {
            n--;
        }
        t->num[i] = n;
    }
}

// The maps for ground_below() in the shader end long before the herbs. Without the slope, the light of a herb on a
// steep bank would change there. 4 bits for each direction.
static uint8_t pack_slope(float x, float z) {
    const vec3_t n = ground_normal(x, z, 0.5f);
    const int sx = clampi((int)floorf(n.x / n.y * 6.0f + 8.5f), 0, 15);
    const int sz = clampi((int)floorf(n.z / n.y * 6.0f + 8.5f), 0, 15);
    return (uint8_t)(sx | sz << 4);
}

static bool can_grow(float x, float z, const ground_info_t* g) {
    return g->shore >= 0.05f && g->pad >= 0.2f && crags_distance(vec3(x, g->height + 0.2f, z)) >= 0.0f;
}

static land_info_t land_at(float x, float z) {
    land_info_t land = landcover_info(x, z);
    land.type = landcover_exact_type(x, z);
    return land;
}

// Adds the chosen plant, or nothing if there's a road or the chance is too low.
static void add_plant(
    plant_list_t* list, rng_t* rng, float x, float z, const ground_info_t* g, const land_info_t* land, choice_t c
) {
    const bool grain = (c.cell == FOLIAGE_RYE || c.cell == FOLIAGE_OATS) && land->type != LAND_STUBBLE;
    vec3_t open = land->color;
    if (grain) {
        c = choose_grain(rng, x, z, c, &open);
    }
    // short grass at the edge of the roads
    const float edge = smooth(0.0f, 1.2f, g->road);
    // on most roads, there's also some grass between the ruts
    const bool between = g->worn > 0.05f && g->worn < 0.36f && c.cell == FOLIAGE_GRASS && g->stream > 4.0f;
    const bool road = g->road < 0.1f + 0.25f * noise2(x, z, 402) && !between;
    if (rng_float(rng) > c.chance * mix(0.35f, 1.0f, edge) || road) {
        return;
    }
    // Here, the map contains the color of the trees or the water.
    // Ferns, blueberries and herbs stay green there, everything else is between the moss and the brown of the needles.
    const bool green = c.cell == FOLIAGE_FERN || c.cell == FOLIAGE_BLUEBERRY || is_herb(c.cell);
    const vec3_t under_trees = green ? vec3(0.031f, 0.045f, 0.016f) : vec3(0.036f, 0.038f, 0.017f);
    const float hidden = fmaxf(smooth(0.15f, 0.45f, land->forest), smooth(4.0f, 2.0f, g->stream));
    // grass grows in tufts, and the high ones are dry
    const bool grass = !grain && (c.cell == FOLIAGE_GRASS || c.cell == FOLIAGE_SEDGE);
    const float tuft = grass ? noise2(x * 0.8f, z * 0.8f, 403) + 0.5f * noise2(x * 2.3f, z * 2.3f, 404) : 0.0f;
    // in many places the map has the brown of the earth, but fresh grass is green. Only a moor is full of dry grass
    open.x = grass && land->type != LAND_WILD ? fminf(open.x, 0.72f * open.y) : open.x;
    const vec3_t base = vm_lerp(open, under_trees, hidden);
    const vec3_t color = vm_lerp(base, vec3(0.066f, 0.085f, 0.039f), 0.70f * smooth(0.10f, 0.60f, tuft));
    const float size = rng_range(rng, 0.75f, 1.2f) * (1.0f + 0.65f * vm_clamp(tuft, -0.6f, 1.0f));
    const uint8_t shadow = (uint8_t)((int)(3.0f * smooth(0.45f, 0.65f, land->forest) + 0.5f) << 6);
    list->items[list->num++] = (plant_t){
        .pos = { x, g->height - 0.03f, z },
        .cell = (uint8_t)(c.cell | shadow),
        .turn = (uint8_t)rng_int(rng, 256),
        .width = (uint8_t)clampi((int)(c.width * size * 64.0f), 1, 255),
        .height = (uint8_t)clampi((int)(c.height * size * mix(0.45f, 1.0f, edge) * 64.0f), 1, 255),
        .tint = { to_u8(sqrtf(color.x)), to_u8(sqrtf(color.y)), to_u8(sqrtf(color.z)) },
        .rank = is_herb(c.cell) ? pack_slope(x, z) : (uint8_t)rng_int(rng, 256),
    };
    // not where only a few blades grow
    if (!grain && c.cell == FOLIAGE_GRASS && c.chance > 0.4f) {
        // lower than the flowers and ferns
        const float height =
            fminf(c.height, 0.38f) * mix(0.45f, 1.0f, edge) * (1.0f + 0.6f * vm_clamp(tuft, -0.6f, 1.0f));
        for (int k = 0; k < NUM_SHORT; k++) {
            list->items[list->num++] = short_grass(rng, x, z, shadow, base, height);
        }
    }
}

static void add_low_plants(plant_list_t* list, int tx, int tz) {
    rng_t rng = rng_init(hash3(tx, tz, 9));
    for (int i = 0; i < MAX_PLANTS; i++) {
        const float x = ((float)tx + ((float)(i % CELLS) + rng_float(&rng)) / CELLS) * TILE;
        const float z = ((float)tz + ((float)(i / CELLS) + rng_float(&rng)) / CELLS) * TILE;
        const ground_info_t g = ground_info(x, z);
        if (!can_grow(x, z, &g)) {
            continue;
        }
        const land_info_t land = land_at(x, z);
        const choice_t c = choose(&rng, x, z, &g, &land);
        // the other layer adds the herbs which belong into this gap
        if (!is_herb(c.cell)) {
            add_plant(list, &rng, x, z, &g, &land, c);
        }
    }
}

static void add_herbs(plant_list_t* list, int tx, int tz) {
    const float part = HERB_TILE / HERB_PARTS;
    rng_t rng = rng_init(hash3(tx, tz, 10));
    for (int p = 0; p < HERB_PARTS * HERB_PARTS; p++) {
        const float x0 = (float)tx * HERB_TILE + (float)(p % HERB_PARTS) * part;
        const float z0 = (float)tz * HERB_TILE + (float)(p / HERB_PARTS) * part;
        // most parts are too far away from the strips where herbs grow
        const ground_info_t middle = ground_info(x0 + 0.5f * part, z0 + 0.5f * part);
        if (fminf(middle.road, middle.stream) > 10.0f) {
            continue;
        }
        for (int i = 0; i < HERB_CELLS * HERB_CELLS && list->num < MAX_HERBS; i++) {
            const float x = x0 + ((float)(i % HERB_CELLS) + rng_float(&rng)) / HERB_CELLS * part;
            const float z = z0 + ((float)(i / HERB_CELLS) + rng_float(&rng)) / HERB_CELLS * part;
            const ground_info_t g = ground_info(x, z);
            if ((!is_bank(x, z, &g) && !is_roadside(x, z, &g)) || !can_grow(x, z, &g)) {
                continue;
            }
            const land_info_t land = land_at(x, z);
            const choice_t c = choose(&rng, x, z, &g, &land);
            if (is_herb(c.cell)) {
                add_plant(list, &rng, x, z, &g, &land, c);
            }
        }
    }
}

static void build_tile(layer_id_t id, plant_tile_t* t, int tx, int tz) {
    static plant_list_t list;
    list.num = 0;
    if (id == LAYER_HERBS) {
        add_herbs(&list, tx, tz);
    } else {
        add_low_plants(&list, tx, tz);
    }
    const float size = tile_size(id);
    *t = (plant_tile_t){ .valid = true, .x = tx, .z = tz };
    t->lo = vec3((float)tx * size, 1e6f, (float)tz * size);
    t->hi = vec3(t->lo.x + size, -1e6f, t->lo.z + size);
    for (int i = 0; i < list.num; i++) {
        const plant_t* p = &list.items[i];
        t->lo.y = fminf(t->lo.y, p->pos[1]);
        t->hi.y = fmaxf(t->hi.y, p->pos[1] + (float)p->height / 64.0f);
    }
    sort_plants(t, list.items, list.num);
    layer_t* layer = &state.layers[id];
    tiles_write(layer->items, (int)(t - layer->tiles), list.items, list.num);
}

static float tile_dist(const plant_tile_t* t, float size, vec3_t eye) {
    const float cx = ((float)t->x + 0.5f) * size - eye.x, cz = ((float)t->z + 0.5f) * size - eye.z;
    return sqrtf(cx * cx + cz * cz) - 0.71f * size;
}

static int num_visible(const plant_tile_t* t, float dist, float range) {
    const float part = fmaxf(dist - 1.42f * SHORT_SPREAD, 0.0f) / range;
    return t->num[clampi((int)(part * REACH_STEPS), 0, REACH_STEPS - 1)];
}

// Creates up to 'budget' tiles, returns the number of missing tiles.
static int update_layer(layer_id_t id, vec3_t eye, int budget) {
    layer_t* layer = &state.layers[id];
    const float size = tile_size(id);
    const int cx = (int)floorf(eye.x / size), cz = (int)floorf(eye.z / size), r = (int)(layer->range / size) + 1;
    int missing = 0;
    for (int ring = 0; ring <= r; ring++) {
        for (int z = cz - ring; z <= cz + ring; z++) {
            const bool full = z == cz - ring || z == cz + ring;
            for (int x = cx - ring; x <= cx + ring; x += (full || ring == 0) ? 1 : 2 * ring) {
                plant_tile_t* t = &layer->tiles[(z & (GRID - 1)) * GRID + (x & (GRID - 1))];
                const plant_tile_t wanted = { .x = x, .z = z };
                if ((t->valid && t->x == x && t->z == z) || tile_dist(&wanted, size, eye) > layer->range) {
                    continue;
                }
                if (budget-- > 0) {
                    build_tile(id, t, x, z);
                } else {
                    missing++;
                }
            }
        }
    }
    return missing;
}

int plants_update(vec3_t eye, bool all, float range, float herb_range) {
    state.layers[LAYER_LOW].range = range;
    state.layers[LAYER_HERBS].range = herb_range;
    const float above = eye.y - ground_height(eye.x, eye.z);
    int missing = 0;
    for (int i = 0; i < NUM_LAYERS; i++) {
        if (above <= state.layers[i].range) {
            missing += update_layer((layer_id_t)i, eye, all ? 10000 : (i == LAYER_HERBS ? 1 : 6));
        }
    }
    return missing;
}

typedef struct { tile_draw_t draw; float dist; } tile_order_t;

static int compare_tiles(const void* a, const void* b) {
    const float da = ((const tile_order_t*)a)->dist, db = ((const tile_order_t*)b)->dist;
    return (da > db) - (da < db);
}

static void draw_layer(layer_id_t id, const sg_bindings* bind) {
    static tile_order_t order[GRID * GRID];
    static tile_draw_t list[GRID * GRID];
    const layer_t* layer = &state.layers[id];
    const vec3_t eye = render_view()->eye;
    int num = 0;
    for (int i = 0; i < COUNTOF(layer->tiles); i++) {
        const plant_tile_t* t = &layer->tiles[i];
        const float dist = tile_dist(t, tile_size(id), eye);
        if (!t->valid || dist > layer->range) {
            continue;
        }
        const int visible = num_visible(t, dist, layer->range);
        if (visible == 0) {
            continue;
        }
        const vec3_t center = vm_lerp(t->lo, t->hi, 0.5f);
        if (culling_is_box_visible(CULLING_PLANTS, center, 0.5f * vm_distance(t->lo, t->hi), t->lo, t->hi)) {
            order[num++] = (tile_order_t){ { .index = i, .num = visible }, dist };
        }
    }
    // near plants hide the ones behind them
    qsort(order, (size_t)num, sizeof(order[0]), compare_tiles);
    for (int i = 0; i < num; i++) {
        list[i] = order[i].draw;
    }
    const plant_params_t params = { .plant_range = { layer->range, FOLIAGE_RYE, FOLIAGE_OATS, FOLIAGE_TANSY } };
    sg_apply_uniforms(UB_plant_params, &SG_RANGE(params));
    tiles_draw(layer->items, bind, list, num);
}

void plants_draw(void) {
    sg_bindings bind = { 0 };
    render_bind(&bind);
    foliage_map_bind(&bind, VIEW_foliage_map, VIEW_foliage_normal, SMP_foliage_smp);
    sg_apply_pipeline(render_scene_pipeline(state.pip, plant_debug_shader_desc(sg_query_backend())));
    render_apply_uniforms(RENDER_SCENE);
    for (int i = 0; i < NUM_LAYERS; i++) {
        draw_layer((layer_id_t)i, &bind);
    }
}
