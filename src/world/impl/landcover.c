// LLM maintained
//
// Decides what grows where, and stores it in maps: one for the world with a pixel for each 5 m, and a coarse one for
// the surroundings with 50 m. They contain the type of the land, the density of the forest, the color seen from far
// away, the normal and the height, see landmaps_t. The terrain is drawn with them, and plants, trees and other things
// ask the functions at the end of this file what is at their position.
//
// The type of the land, compute_land(). Each step can replace the result of the ones before it:
//
// 1. Everything is forest, with a few natural clearings.
// 2. Around the settlements, the forest was cut for timber, charcoal and pasture, see wood_use(). It's still there on
//    steep slopes, and in some places it grows back.
// 3. Farm land: yards and gardens next to the houses, then the fields, and pasture at the far end. The fields of a
//    village are narrow parts of long strips (split_block()), the ones of a castle are large blocks (castle_fields()).
//    In a deserted village, the forest takes the strips back.
// 4. Orchards and graveyards, and the area inside of the wall of the monastery.
// 5. The large mine: bare ground where people work, with weeds and young trees around it.
// 6. Clearings on some mountains and around the gallows, and wet meadows next to the streams.
//
// Then add_buildings() changes the land next to houses, and where a mine or a kiln has left bare ground.
//
// The map is created in small steps, landcover_init():
//
// 1. The first half of the steps reads the ground for all pixels, because the slope of a pixel depends on its
//    neighbours.
// 2. The second half goes through the rows again: type and forest from compute_land(), and the color from land_color().
// 3. When the next row is also known, finish_normals() adds the edges of the crops to the normals, and find_borders()
//    looks at the borders of rye and oats more closely.
//
// Noise is needed for nearly every decision. It's calculated for a whole row at once, because this is much faster
// ('row').
//
// Nothing is known about the land use of the surroundings, so compute_outer() makes it up. In a small strip next to the
// border, the map is mirrored to the outside, so that the border isn't visible.
//
#include <assert.h>
#include <stdlib.h>
#include <string.h>
#include "world/landcover.h"
#include "world/impl/landcover_internal.h"
#include "world/world.h"
#include "world/heightmap.h"
#include "world/ground.h"
#include "world/settlement.h"
#include "world/impl/coords.h"
#include "world/impl/settlement_internal.h"
#include "world/impl/towns.h"
#include "base/noise.h"
#include "base/srgb.h"

#define N LANDMAP_SIZE
#define OUTER_N OUTERMAP_SIZE
#define YARD_DEPTH (42.0f)          // buildings and garden
#define FIELD_LEN (95.0f)           // at least, in the direction of the furrows
#define CASTLE_FIELD (vec2(150.0f, 105.0f))
#define BANK_WIDTH (3.0f)           // half of the strip with wild grass along a bank of stones
#define BALK_WIDTH (2.6f)           // grass between two fields
#define ROAD_EDGE (68)              // packed distance, 0.3 m from the road
#define PARTS (3)                   // of a pixel at the border of a field, in each direction
#define GALLOWS_CLEARING (75.0f)    // radius
#define MAX_CLEARINGS (32)
#define SPRUCE_SCALE (0.004f)       // noise for the kind of the trees
#define SPRUCE_OCTAVES (5)
#define SPRUCE_SEED (90)
#define CLEARED_MIN (0.36f)         // lower values: less forest around the settlements

// What is at a position, before it's packed into the maps.
typedef struct {
    land_type_t type;
    float forest;       // density, 0 to 1
    float hedge;        // 1: on the border between two strips of farm land
    float furrow;       // direction of the rows in the fields, as an angle from 0 to PI
    float balk;         // how much of this area is the strip of grass between two fields
    float shade;        // brightness, each field is a bit different
} landcover_t;

// a round area without forest
typedef struct { vec2_t pos; float radius; land_type_t type; } clearing_t;

static struct {
    landmaps_t maps, outer;     // point to the pixels
    struct {
        uint8_t control[N * N * 4], albedo[N * N * 4], normal[N * N * 4];
        float height[N * N];
    } pixels;
    // Pixels at the border of rye or oats have a bit for each of their parts: 1 when it belongs to the other side, see
    // landcover_exact_type()
    uint16_t borders[N * N];
    struct {
        uint8_t control[OUTER_N * OUTER_N * 4], albedo[OUTER_N * OUTER_N * 4], normal[OUTER_N * OUTER_N * 4];
        float height[OUTER_N * OUTER_N];
    } outer_pixels;
    clearing_t clearings[MAX_CLEARINGS];
    int num_clearings;
} state;

// Adds a clearing to the list.
static void add_clearing(vec2_t pos, float radius, land_type_t type) {
    assert(state.num_clearings < MAX_CLEARINGS);
    state.clearings[state.num_clearings++] = (clearing_t){ pos, radius, type };
}

// Finds all clearings: the pastures on some mountains, and the gallows.
static void init_clearings(void) {
    for (int i = 0; i < settlement_num_places(); i++) {
        const place_plan_t* p = settlement_plan(i);
        if (p->type == PLACE_MOUNTAIN && p->fields > 0.0f) {
            add_clearing(p->pos, p->fields, LAND_PASTURE);
        }
    }
    for (int i = 0; i < settlement_num_landmarks(); i++) {
        const landmark_t* l = settlement_landmark(i);
        if (l->type == LANDMARK_GALLOWS) {
            // everybody has to see them, there are no single trees either
            add_clearing(l->pos, GALLOWS_CLEARING, LAND_MEADOW);
        }
    }
}

// Center of a pixel of the map in world space, for a row or a column.
static float land_pos(int i) {
    return ((float)i + 0.5f) * LANDMAP_CELL - WORLD_HALF;
}

// Row or column of the map for a coordinate. Outside of the map, it's the mirrored one inside.
static int mirrored_index(float v) {
    const int i = (int)floorf((v + WORLD_HALF) / LANDMAP_CELL) & (2 * N - 1);
    return i < N ? i : 2 * N - 1 - i;
}

// How much wood was cut and how many animals grazed here: 0 far away from people, about 1 next to a village.
// Mines, iron works and towns needed huge amounts of timber and charcoal.
static float wood_use(float x, float z) {
    static const float reach[] = {
        [PLACE_TOWN] = 1500.0f, [PLACE_VILLAGE] = 1250.0f, [PLACE_MONASTERY] = 1100.0f,
        [PLACE_FARM] = 600.0f, [PLACE_DESERTED] = 500.0f, [PLACE_HAMMER] = 1000.0f, [PLACE_MINE] = 750.0f,
        [PLACE_MOUNTAIN] = 0.0f,
    };
    // the map is made row by row, and only a few places are close enough to a row
    static struct { vec2_t pos; float r; } near[SETTLEMENT_MAX_PLACES];
    static int num_near;
    static float last_z = 1e6f;
    if (z != last_z) {
        last_z = z;
        num_near = 0;
        for (int i = 0; i < settlement_num_places(); i++) {
            const place_plan_t* p = settlement_plan(i);
            // the forest around the tin field was hardly touched in 1450, see docs/spec/places.md
            const float r = p->num_veins > 0 ? 0.6f * reach[p->type] : reach[p->type];
            if (fabsf(z - p->pos.y) < r) {
                near[num_near].pos = p->pos;
                near[num_near++].r = r;
            }
        }
    }
    float sum = 0.0f;
    for (int i = 0; i < num_near; i++) {
        const float r = near[i].r, dx = x - near[i].pos.x, dz = z - near[i].pos.y;
        const float d2 = dx * dx + dz * dz;
        if (d2 < r * r) {
            const float k = 1.0f - d2 / (r * r);
            sum += k * k;
        }
    }
    return sum;
}

// Each farm has a few narrow fields next to each other in every block. All farmers of a village grow about the same in
// one block (three-field rotation), but not everything is harvested on the same day. 'along' is the position in strips,
// and 'edge' the distance to the border of the strip in meters.
static void split_block(landcover_t* res, const farmland_t* farm, float along, float edge) {
    static const land_type_t crops[3][6] = {
        { LAND_RYE, LAND_STUBBLE, LAND_RYE, LAND_RYE, LAND_STUBBLE, LAND_OATS },
        { LAND_OATS, LAND_OATS, LAND_STUBBLE, LAND_OATS, LAND_RYE, LAND_FALLOW },
        { LAND_FALLOW, LAND_PLOWED, LAND_FALLOW, LAND_PLOWED, LAND_PASTURE, LAND_FALLOW },
    };
    const int strip = (int)floorf(along), side = farm->place * 2 + (farm->side > 0 ? 1 : 0);
    const float len = FIELD_LEN + 40.0f * hash_float(hash3(strip / 3, farm->place, 7));
    const float pos = (farm->across - YARD_DEPTH) / len;
    const int block = (int)floorf(pos);
    const int num = 2 + (int)(hash3(strip, block, side) % 3);
    const float part = (along - floorf(along)) * (float)num;
    const uint32_t h = hash3(strip * 4 + (int)part, block, side + 500);
    res->type = crops[hash3(block, side, 21) % 3][h % 6];
    res->shade = 1.0f + 0.36f * (hash_float(hash_u32(h)) - 0.5f);
    // narrower than the pixels of the map
    const float part_edge = (0.5f - fabsf(part - floorf(part) - 0.5f)) * FARM_WIDTH / (float)num;
    const float end = (0.5f - fabsf(pos - floorf(pos) - 0.5f)) * len;
    const float balk = fminf(fminf(part_edge, end), edge - 0.6f);
    res->balk = sat((0.5f * BALK_WIDTH - balk) / LANDMAP_CELL + 0.5f);
}

// The castle didn't share its land with anybody: large fields, each with one crop, and mostly oats for the horses.
// Returns false outside of the fields.
static bool castle_fields(landcover_t* res, const farmland_t* farm, float x, float z, float slope) {
    const place_plan_t* place = settlement_plan(farm->place);
    // the borders follow the ground and not a ruler
    const float u = farm->along + 14.0f * noise2(x * 0.011f, z * 0.011f, 62) + 9.0f * noise2(x * 0.03f, z * 0.03f, 64);
    const float v = (float)farm->side * farm->across + 14.0f * noise2(x * 0.011f, z * 0.011f, 63);
    const vec2_t size = CASTLE_FIELD;
    const float row = floorf(v / size.y + 0.5f), shift = 0.8f * hash_float(hash2((int)row, 65));
    const float col = floorf(u / size.x + shift);
    const vec2_t center = vec2((col + 0.5f - shift) * size.x, row * size.y);
    const uint32_t h = hash3((int)col, (int)row, 66);
    const bool yard = farm->dist < place->core + 5.0f;
    if (place->type == PLACE_HAMMER && farm->side > 0) {
        // meadows up to the river, and the forest starts behind it
        if (farm->across > 36.0f || slope > 0.40f) {
            return false;
        }
        res->forest = 0.0f;
        res->type = yard ? LAND_YARD : LAND_MEADOW;
        return true;
    }
    // whole fields only, this is why the border isn't a circle
    if (!yard && (vm_length(center) > farm->depth * (0.80f + 0.35f * hash_float(h)) || slope > 0.55f)) {
        return false;
    }
    const float du = u - center.x, dv = v - center.y;
    const float edge = fminf(0.5f * size.x - fabsf(du), 0.5f * size.y - fabsf(dv));
    static const land_type_t crops[] = {
        LAND_OATS, LAND_OATS, LAND_STUBBLE, LAND_OATS, LAND_RYE, LAND_FALLOW, LAND_PASTURE, LAND_PLOWED,
    };
    res->forest = 0.0f;
    if (yard) {
        res->type = LAND_YARD;
        return true;
    }
    res->type = slope > 0.34f ? LAND_PASTURE : crops[hash_u32(h) % COUNTOF(crops)];
    res->shade = 1.0f + 0.25f * (hash_float(hash_u32(h + 1)) - 0.5f);
    res->balk = sat((0.8f * BALK_WIDTH - edge) / LANDMAP_CELL + 0.5f);
    const float gaps = noise2((u + v) * 0.03f, (u - v) * 0.03f, 67);
    res->hedge = smooth(4.0f, 1.5f, edge) * smooth(-0.15f, 0.10f, gaps);
    return true;
}

// Makes a clearing, except for yards and gardens. 'dist' is the distance to its center, 1 at the border.
static void clear_view(landcover_t* land, land_type_t type, float dist) {
    if (dist > 1.0f || land->type == LAND_YARD || land->type == LAND_GARDEN) {
        return;
    }
    const float open = smooth(1.0f, 0.9f, dist);
    land->forest *= 1.0f - open;
    if (open > 0.5f) {
        land->type = type;
        land->hedge = land->balk = 0.0f;
    }
}

// Decides what is at a position in the world, see the start of this file for the order. 'stream' is the distance to the
// next stream. 'n_large', 'n_mid' and 'n_small' are noise in three sizes, see init_row(), the caller calculates them
// because this is faster for a whole row.
static landcover_t compute_land(
    float x, float z, float height, float slope, float stream, float n_large, float n_mid, float n_small
) {
    landcover_t res = { .type = LAND_WILD, .forest = 1.0f, .shade = 1.0f };
    // clearings, wind throws, and steep rocks where nothing grows
    res.forest = smooth(-0.62f, -0.40f, n_large + 0.18f * n_small);
    // around the settlements the forest was cleared, steep slopes and wet valleys were left for last
    const float steep = 0.45f * slope + 1.5f * smooth(0.50f, 0.85f, slope);
    const float cleared = wood_use(x, z) + 0.75f * n_large + 0.30f * n_mid + 0.05f * n_small - steep;
    const float cut = smooth(CLEARED_MIN, CLEARED_MIN + 0.07f, cleared);
    // some of it grows back as a thicket of young trees
    if (cut > 0.0f) {
        const float thicket = noise2(x * 0.0085f, z * 0.0085f, 52) + 0.15f * n_small;
        const float regrowth = 0.42f * smooth(0.10f, 0.30f, thicket);
        res.forest *= 1.0f - cut * (1.0f - regrowth);
        if (cut > 0.5f && regrowth < 0.1f && cleared > CLEARED_MIN + 0.25f) {
            res.type = LAND_PASTURE;
        }
    }
    res.forest *= smooth(1.25f, 0.95f, slope);
    const farmland_t farm = settlement_farmland(x, z);
    const float along = farm.place >= 0 ? farmland_strip(&farm, x, z) : 0.0f;
    const int strip = (int)floorf(along);
    if (farm.place >= 0 && settlement_is_estate(settlement_plan(farm.place))) {
        // the large fields of a castle or an iron works
        if (castle_fields(&res, &farm, x, z, slope)) {
            res.furrow = atan2f(farm.dir.x, -farm.dir.y);
            res.furrow = res.furrow < 0.0f ? res.furrow + VECMATH_PI : res.furrow;
        }
    } else if (farm.place >= 0 && (farm.num_strips == 0 || (strip >= 0 && strip < farm.num_strips))) {
        // the strips of a village, or the land around a town
        const place_plan_t* place = settlement_plan(farm.place);
        const bool deserted = place->type == PLACE_DESERTED, village = place->type == PLACE_VILLAGE || deserted;
        const uint32_t h = hash3(strip, farm.place, farm.side);
        const float depth = farm.depth * (0.62f + 0.38f * hash_float(h)) + 22.0f * n_small + 60.0f * n_large;
        const float d = farm.dist;
        // steep slopes stay forest, but not directly in front of a town wall
        const float open = village ? YARD_DEPTH : place->core + 70.0f;
        const float inside =
            smooth(8.0f, -8.0f, d - depth) * (d < open ? 1.0f : smooth(0.66f, 0.50f, slope + 0.08f * n_small));
        const float edge = (0.5f - fabsf(along - floorf(along) - 0.5f)) * FARM_WIDTH;
        res.furrow = atan2f(farm.dir.y, farm.dir.x);
        res.furrow = res.furrow < 0.0f ? res.furrow + VECMATH_PI : res.furrow;
        if (inside > 0.5f) {
            const town_area_t area = place->town ? towns_area(place, vec2(x, z), 2.5f * n_small) : TOWN_OUTSIDE;
            if (area != TOWN_OUTSIDE) {
                res.type = area == TOWN_YARD ? LAND_YARD : (area == TOWN_GREEN ? LAND_PASTURE : LAND_GARDEN);
            } else if (place->type == PLACE_MONASTERY && d < place->core + 5.0f) {
                res.type = LAND_GARDEN;
            } else if (d < YARD_DEPTH + 6.0f * n_small && village) {
                res.type = d < 24.0f ? LAND_YARD : LAND_GARDEN;
            } else if (slope > 0.34f || d > depth * 0.80f || height > 520.0f) {
                res.type = LAND_PASTURE;
            } else {
                split_block(&res, &farm, along, edge);
            }
            // nobody plows or mows close to a bank of stones
            if (res.type != LAND_YARD && res.type != LAND_GARDEN && edge < BANK_WIDTH &&
                farmland_bank(&farm, (int)roundf(along)) > 0.2f) {
                res.type = LAND_WILD;
                res.balk = 0.0f;
            }
            if (d > open) {
                // Shrubs and trees grow where nobody plows: on the stones between two strips, at the end of the
                // fields, and at the end of the cleared land.
                const float seed = (float)farm.place + 0.37f * (float)farm.side;
                const float gaps = noise2(along * 7.0f + seed, d * 0.012f, 70);
                const float strips = village ? smooth(3.2f, 1.2f, edge) * smooth(-0.35f, -0.05f, gaps) : 0.0f;
                const float ends = smooth(3.4f, 1.6f, fminf(fabsf(d - depth * 0.80f), fabsf(d - depth + 4.0f)));
                res.hedge = fmaxf(strips, ends * smooth(-0.15f, 0.10f, noise2(along * 0.9f + seed, d * 0.02f, 71)));
            }
        }
        if (deserted && inside > 0.5f) {
            // The old strips are still visible: some are pasture, others are full of young trees. The forest starts at
            // the far end, and the walls of the houses are still in the open.
            const float yard = 0.45f * smooth(75.0f, 40.0f, d);
            const float age = hash_float(hash_u32(h + 3)) + 0.30f * n_small + 0.0016f * (d - 190.0f) - yard;
            const float young = smooth(0.50f, 0.80f, age);
            res.type = young > 0.5f || (h & 3) == 0 ? LAND_WILD : ((h & 3) == 1 ? LAND_FALLOW : LAND_PASTURE);
            res.forest = fmaxf(res.forest * (1.0f - inside), 0.75f * young);
            // each strip looks different: grass, or dry heath
            res.shade = 0.80f + 0.55f * hash_float(h);
            if (d > YARD_DEPTH) {
                // the furrows between the old beds are wet
                res.shade *= 1.0f - 0.24f * cosf(2.0f * VECMATH_PI * 3.0f * (along - floorf(along)));
                res.shade *= 1.0f - 0.35f * smooth(4.0f, 1.5f, edge);
                const float gaps = noise2(along * 7.0f, d * 0.02f, 70);
                res.hedge = smooth(3.4f, 1.2f, edge) * smooth(-0.20f, 0.05f, gaps);
            }
            res.balk = 0.0f;
        } else {
            res.forest *= 1.0f - inside;
        }
    }
    // orchards and graveyards
    if (farm.place >= 0 && settlement_in_garden(x, z)) {
        res.type = LAND_GARDEN;
        res.forest = res.hedge = res.balk = 0.0f;
    }
    const town_area_t monastery = towns_monastery_area(vec2(x, z), 2.5f * n_small);
    if (monastery != TOWN_OUTSIDE) {
        res.type = monastery == TOWN_YARD ? LAND_YARD : (monastery == TOWN_HOPS ? LAND_PLOWED : LAND_GARDEN);
        res.forest = res.hedge = res.balk = 0.0f;
    }
    // Only the part of the large mine where people work is bare. Grass, birches and thickets grow on the old pits and
    // heaps around it. Most of the wood came from further away, see "The large mine" in docs/spec/places.md.
    const float mining = settlement_mining(x, z) + 0.24f * n_mid + 0.10f * n_small;
    if (mining < 1.5f) {
        const float thicket = noise2(x * 0.017f, z * 0.017f, 53) + 0.35f * n_small;
        const float young = 0.55f * smooth(0.02f, 0.30f, thicket) * smooth(0.30f, 0.60f, mining);
        res.forest = fminf(res.forest, fmaxf(smooth(1.0f, 1.5f, mining), young));
        if (mining < 0.24f + 0.10f * thicket) {
            res.type = LAND_SPOIL;
            res.hedge = res.balk = 0.0f;
        } else if (res.forest < 0.5f && (res.type == LAND_WILD || res.type == LAND_PASTURE)) {
            res.type = LAND_CLEARED;
        }
    }
    for (int i = 0; i < state.num_clearings; i++) {
        const clearing_t* c = &state.clearings[i];
        clear_view(&res, c->type, vm_distance(vec2(x, z), c->pos) / c->radius + 0.1f * n_small);
    }
    // wet meadows next to the streams
    const float meadow = smooth(11.0f, 5.0f, stream + 5.0f * n_small) * smooth(0.45f, 0.25f, slope);
    if (meadow > 0.5f && res.type != LAND_YARD && monastery == TOWN_OUTSIDE) {
        res.type = LAND_MEADOW;
        res.forest *= 0.35f;
        res.balk = 0.0f;
    }
    return res;
}

// If this is a crop which is so high that its border needs more detail than the pixels of the map.
static bool is_grain(land_type_t type) {
    return type == LAND_RYE || type == LAND_OATS;
}

// Height of the plants in meters, 0 for everything which is low.
static float crop_height(land_type_t type) {
    static const float heights[NUM_LAND_TYPES] = { [LAND_RYE] = 1.3f, [LAND_OATS] = 0.95f, [LAND_MEADOW] = 0.3f };
    return heights[type];
}

// Share of conifers, from noise and the height of the ground: there are more of them on the mountains.
static float spruce_part(float n, float height) {
    return smooth(-0.3f, 0.3f, n + (height - 285.0f) * 0.0028f);
}

// Share of conifers at a single position, the same as in the map.
float landcover_conifers(float x, float z, float height) {
    return spruce_part(fbm2(x * SPRUCE_SCALE, z * SPRUCE_SCALE, SPRUCE_OCTAVES, SPRUCE_SEED), height);
}

// Packs the type and the share of conifers, or the direction of the furrows, into a byte. See 'control' in landmaps_t.
static uint8_t pack_type(const landcover_t* land, float conifers) {
    const float extra = land->type == LAND_WILD ? 15.0f * conifers + 0.5f : land->furrow / VECMATH_PI * 16.0f;
    return (uint8_t)((int)land->type | ((int)extra & 15) << 4);
}

// Noise for a row of the map, see noise2_row(). 'x' are the positions of the pixels, they must be set first.
static struct {
    float x[N], temp[N], noise[N];
    float large[N], mid[N], small[N];           // for compute_land()
    float tint[2][N], patch[2][N], spruce[N];   // for land_color()
    float canopy[N];
} row;

// The same as fbm2() for a whole row: several octaves of noise, each one with half of the size and strength.
static void fbm_row(int num, float scale, float y, int octaves, int seed, float* out) {
    for (int i = 0; i < num; i++) {
        row.temp[i] = row.x[i] * scale;
        out[i] = 0.0f;
    }
    float amp = 0.5f;
    for (int k = 0; k < octaves; k++) {
        noise2_row(row.temp, 1.0f, y, num, seed + k, row.noise);
        for (int i = 0; i < num; i++) {
            out[i] += amp * row.noise[i];
            row.temp[i] = row.temp[i] * 2.0f + 17.3f;
        }
        y = y * 2.0f - 9.1f;
        amp *= 0.5f;
    }
}

// Calculates the noise for land_color() and canopy_height(). The surroundings only need this part.
static void init_color_row(int num, float z) {
    noise2_row(row.x, 0.011f, z * 0.011f, num, 80, row.tint[0]);
    noise2_row(row.x, 0.07f, z * 0.07f, num, 81, row.tint[1]);
    noise2_row(row.x, 0.017f, z * 0.017f, num, 82, row.patch[0]);
    noise2_row(row.x, 0.075f, z * 0.075f, num, 83, row.patch[1]);
    noise2_row(row.x, 0.05f, z * 0.05f, num, 95, row.canopy);
    fbm_row(num, SPRUCE_SCALE, z * SPRUCE_SCALE, SPRUCE_OCTAVES, SPRUCE_SEED, row.spruce);
}

// Calculates all noise for a row of the map.
static void init_row(int num, float z) {
    fbm_row(num, 0.0022f, z * 0.0022f, 3, 50, row.large);
    noise2_row(row.x, 0.0065f, z * 0.0065f, num, 51, row.mid);
    noise2_row(row.x, 0.03f, z * 0.03f, num, 60, row.small);
    init_color_row(num, z);
}

// The structure of open land, everything which is visible from a distance: dry and wet spots, and fields where the crop
// doesn't grow everywhere. 'above' is the height above the surroundings in meters.
static vec3_t spots(vec3_t color, land_type_t type, float x, float z, float slope, float above) {
    const float n = 0.70f * noise2(x * 0.016f, z * 0.016f, 84) + 0.70f * noise2(x * 0.047f, z * 0.047f, 85) +
                    0.45f * noise2(x * 0.12f, z * 0.12f, 86);
    if (type >= LAND_RYE && type <= LAND_PLOWED) {
        return vm_mul(color, 1.0f + 0.42f * n);
    }
    // water collects in the hollows, and the ground on the ridges is thin
    const float dry = n + vm_clamp(0.16f * above, -0.7f, 0.45f) + 0.5f * (slope - 0.12f);
    const vec3_t c = vm_lerp(vec3(1.0f, 1.0f, 1.0f), vec3(1.32f, 1.40f, 1.26f), smooth(0.02f, 0.62f, dry));
    return vm_mul(color, vm_lerp(c, vec3(0.50f, 0.62f, 0.52f), smooth(-0.02f, -0.60f, dry)));
}

// Color of the land, linear and seen from far away. It starts with the color of the type, and then other things are
// mixed into it, for instance dry grass, the canopy of the forest, rock, roads and water. 'i' is the index in the row,
// 'above' is explained at spots().
static vec3_t land_color(
    const landcover_t* land, int i, float z, float slope, float above, const ground_info_t* g
) {
    const float x = row.x[i];
    static const uint32_t colors[NUM_LAND_TYPES] = {
        [LAND_WILD] = 0x373C29, [LAND_MEADOW] = 0x373E28, [LAND_PASTURE] = 0x383F29, [LAND_RYE] = 0x7A634A,
        [LAND_OATS] = 0x5C5E38, [LAND_STUBBLE] = 0x7B7259, [LAND_PLOWED] = 0x3E322A, [LAND_FALLOW] = 0x4B4732,
        [LAND_GARDEN] = 0x373D28, [LAND_YARD] = 0x48423A, [LAND_SPOIL] = 0x46342A, [LAND_CLEARED] = 0x453C29,
    };
    static vec3_t linear[NUM_LAND_TYPES];
    if (linear[0].x == 0.0f) {
        for (int i = 0; i < NUM_LAND_TYPES; i++) {
            linear[i] = srgb_to_linear(colors[i]);
        }
    }
    vec3_t c = linear[land->type];
    const float tint = 1.0f + 0.22f * row.tint[0][i] + 0.12f * row.tint[1][i];
    c = vm_mul(c, tint * land->shade);
    c = vm_lerp(c, linear[LAND_PASTURE], 0.95f * land->balk);
    const float bare = 1.0f - smooth(0.5f, 0.8f, slope);
    if (land->forest < 0.6f && bare > 0.0f) {
        c = vm_lerp(c, spots(c, land->type, x, z, slope, above), bare * smooth(0.6f, 0.3f, land->forest));
    }
    // dry grass, and dark heather or wet ground
    static const float rough[NUM_LAND_TYPES] = {
        [LAND_WILD] = 1.0f, [LAND_PASTURE] = 0.50f, [LAND_MEADOW] = 0.30f, [LAND_FALLOW] = 0.5f, [LAND_YARD] = 0.3f,
        [LAND_CLEARED] = 0.8f,
    };
    const float patch = row.patch[0][i] + 0.6f * row.patch[1][i];
    c = vm_lerp(c, vec3(0.070f, 0.074f, 0.036f), 0.75f * rough[land->type] * smooth(0.05f, 0.60f, patch));
    c = vm_lerp(c, vec3(0.032f, 0.028f, 0.019f), 0.70f * rough[land->type] * smooth(0.10f, 0.65f, -patch));
    // the canopy: spruce is darker than beech
    const float canopy = smooth(0.2f, 0.7f, land->forest);
    const float spruce = spruce_part(row.spruce[i], g->height);
    const vec3_t leaves = vm_lerp(vec3(0.020f, 0.027f, 0.012f), vec3(0.0092f, 0.0126f, 0.0075f), spruce);
    c = vm_lerp(c, vm_mul(leaves, tint), canopy);
    // rock is nearly black, with moss
    const vec3_t rock = vm_lerp(vec3(0.034f, 0.034f, 0.030f), vec3(0.027f, 0.037f, 0.017f), smooth(-0.3f, 0.4f, patch));
    c = vm_lerp(c, rock, smooth(0.85f, 1.15f, slope) * (1.0f - 0.7f * land->forest));
    if (g->spoil > 0.0f) {
        // a red and a yellow vein, but most of the stones are the grey slate around them
        const float kind = noise2(x * 0.034f, z * 0.034f, 87) + 0.5f * noise2(x * 0.11f, z * 0.11f, 88);
        const vec3_t ore = vm_lerp(
            vec3(0.080f, 0.038f, 0.027f), vec3(0.090f, 0.060f, 0.030f),
            smooth(0.15f, 0.35f, noise2(x * 0.02f, z * 0.02f, 89))
        );
        const vec3_t red = vm_mul(
            vm_lerp(ore, vec3(0.070f, 0.058f, 0.050f), 0.85f * smooth(-0.05f, 0.35f, kind)),
            1.0f + 0.35f * noise2(x * 0.08f, z * 0.08f, 90)
        );
        const vec3_t stones[] = {
            [SPOIL_STONE] = vec3(0.105f, 0.072f, 0.058f), [SPOIL_RED] = red,
            [SPOIL_GREY] = vec3(0.088f, 0.081f, 0.070f), [SPOIL_COAL] = vec3(0.016f, 0.015f, 0.014f),
            [SPOIL_SLAG] = vec3(0.040f, 0.040f, 0.043f), [SPOIL_OLD] = c,
        };
        c = vm_lerp(c, stones[g->spoil_type], 0.92f * smooth(0.04f, 0.35f, g->spoil));
    }
    c = vm_lerp(c, vec3(0.080f, 0.069f, 0.055f), smooth(1.5f, -0.5f, g->road));
    c = vm_lerp(c, vm_mul(leaves, 1.3f), 0.7f * land->hedge);
    c = vm_lerp(c, vec3(0.045f, 0.055f, 0.040f), smooth(0.5f, -0.8f, g->stream));
    return c;
}

// Packs a distance into a byte, from ROAD_DIST_MIN to ROAD_DIST_MAX.
static uint8_t pack_dist(float d) {
    return to_u8((d - ROAD_DIST_MIN) / (ROAD_DIST_MAX - ROAD_DIST_MIN));
}

// Height of the ground at a pixel, or at the closest one outside of the map.
static float at(int x, int z) {
    return state.maps.height[clampi(z, 0, N - 1) * N + clampi(x, 0, N - 1)];
}

// Slope of the ground at a pixel, 1 is 45 degrees.
static float slope_at(int x, int z) {
    const float dx = at(x - 1, z) - at(x + 1, z), dz = at(x, z - 1) - at(x, z + 1);
    return sqrtf(dx * dx + dz * dz) / (2.0f * LANDMAP_CELL);
}

// Height of a pixel compared with the average of its surroundings: positive on a ridge, negative in a hollow.
static float height_above(int x, int z) {
    return at(x, z) - 0.25f * (at(x - 5, z) + at(x + 5, z) + at(x, z - 5) + at(x, z + 5));
}

// Packs the height of the trees. Hedges are stored as very low trees, landcover_info() separates them again.
static uint8_t canopy_height(int i, float forest, float hedge) {
    const float trees = (15.0f + 9.0f * row.canopy[i]) * smooth(0.25f, 0.6f, forest);
    return to_u8(fmaxf(trees, 3.0f * hedge) / CANOPY_MAX);
}

// Packs the normal. Its vertical part isn't stored, there's the ambient light instead. 'dx' and 'dz': slope of the
// ground, 'above': height above the average of the surroundings.
static void pack_normal(uint8_t* n, float dx, float dz, float above) {
    const float s = 1.0f / sqrtf(1.0f + dx * dx + dz * dz);
    n[0] = to_u8(0.5f + 0.5f * dx * s);
    // ambient occlusion from the curvature of the terrain
    n[1] = to_u8(sat(0.85f + above));
    n[2] = to_u8(0.5f + 0.5f * dz * s);
}

// Houses and mines change what grows around them. This needs the ground, because it knows where they are.
static void add_buildings(landcover_t* land, const ground_info_t* g) {
    if (g->pad < 7.0f && land->type >= LAND_RYE && land->type <= LAND_FALLOW) {
        // nobody plows directly in front of a house
        land->type = LAND_GARDEN;
    }
    if (g->spoil > 0.0f) {
        land->type = g->spoil > 0.12f ? LAND_SPOIL : (land->type == LAND_WILD ? LAND_CLEARED : land->type);
        land->forest *= smooth(0.10f, 0.0f, g->spoil);
        land->hedge = 0.0f;
    }
}

// Type of the land at a pixel, or at the closest one outside of the map.
static land_type_t type_at(int x, int z) {
    return (land_type_t)(state.maps.control[(clampi(z, 0, N - 1) * N + clampi(x, 0, N - 1)) * 4 + 1] & 15);
}

// Rye and oats are high, so from far away one would see the pixels of the map as steps at the border of the fields.
// This divides the pixels at such a border into 3x3 parts, and finds out which of them belong to the other side.
static void find_borders(int z, const ground_info_t* infos) {
    static int border[N];
    int num = 0;
    for (int x = 0; x < N; x++) {
        const land_type_t type = type_at(x, z);
        bool found = false;
        for (int i = 0; i < 9 && !found; i++) {
            const land_type_t other = type_at(x + i % 3 - 1, z + i / 3 - 1);
            found = other != type && (is_grain(other) || is_grain(type));
        }
        if (found) {
            border[num++] = x;
        }
    }
    // Row by row, see wood_use(). First the corners: when all of them are on the same side, the whole pixel is.
    static const struct { int x, z; } parts[PARTS * PARTS] = {
        { 0, 0 }, { 2, 0 }, { 0, 2 }, { 2, 2 }, { 1, 2 }, { 0, 1 }, { 1, 1 }, { 2, 1 }, { 1, 0 },
    };
    for (int k = 0; k < PARTS * PARTS; k++) {
        const float pz = land_pos(z) + (((float)parts[k].z + 0.5f) / PARTS - 0.5f) * LANDMAP_CELL;
        const uint16_t bit = (uint16_t)(1 << (parts[k].z * PARTS + parts[k].x));
        for (int i = 0; i < num; i++) {
            const int x = border[i], index = z * N + x;
            if (k >= 4 && state.borders[index] == 0) {
                continue;
            }
            const float px = land_pos(x) + (((float)parts[k].x + 0.5f) / PARTS - 0.5f) * LANDMAP_CELL;
            const ground_info_t* g = &infos[index];
            landcover_t land = compute_land(
                px, pz, g->height, slope_at(x, z), g->stream, fbm2(px * 0.0022f, pz * 0.0022f, 3, 50),
                noise2(px * 0.0065f, pz * 0.0065f, 51), noise2(px * 0.03f, pz * 0.03f, 60)
            );
            add_buildings(&land, g);
            const land_type_t type = type_at(x, z);
            if (land.type != type && (is_grain(land.type) || is_grain(type))) {
                state.borders[index] |= bit;
            }
        }
    }
}

// Height of the crops at a pixel, 0 in a forest and at a road.
static float crop_at(int x, int z) {
    const uint8_t* c = &state.maps.control[(clampi(z, 0, N - 1) * N + clampi(x, 0, N - 1)) * 4];
    return c[0] < 100 && c[2] > ROAD_EDGE ? crop_height((land_type_t)(c[1] & 15)) : 0.0f;
}

// Calculates the normals of a row, from the ground and the crops. Crops have edges, visible from far away because of
// the light, and the ground next to them is darker.
static void finish_normals(int z, const ground_info_t* infos) {
    for (int x = 0; x < N; x++) {
        const float left = crop_at(x - 1, z), right = crop_at(x + 1, z), up = crop_at(x, z - 1),
                    down = crop_at(x, z + 1);
        const float dx = (at(x - 1, z) - at(x + 1, z) + 1.5f * (left - right)) / (2.0f * LANDMAP_CELL);
        const float dz = (at(x, z - 1) - at(x, z + 1) + 1.5f * (up - down)) / (2.0f * LANDMAP_CELL);
        const float below = fmaxf(0.25f * (left + right + up + down) - crop_at(x, z), 0.0f);
        uint8_t* n = &state.maps.normal[(z * N + x) * 4];
        pack_normal(n, dx, dz, 0.035f * height_above(x, z) - 0.22f * below);
        n[3] = pack_dist(infos[z * N + x].pad);
    }
}

// Creates the map in LANDCOVER_NUM_STEPS steps, each one does a few rows. See the start of this file for what happens
// in which step.
void landcover_init(int step) {
    static ground_info_t* infos;
    landmaps_t* maps = &state.maps;
    const int half = LANDCOVER_NUM_STEPS / 2;
    if (step == 0) {
        *maps = (landmaps_t){
            .control = state.pixels.control,
            .albedo = state.pixels.albedo,
            .normal = state.pixels.normal,
            .height = state.pixels.height,
        };
        init_clearings();
        infos = malloc(N * N * sizeof(ground_info_t));
    }
    const int rows = N / half;
    for (int x = 0; x < N; x++) {
        row.x[x] = land_pos(x);
    }
    if (step < half) {
        for (int z = step * rows; z < (step + 1) * rows; z++) {
            ground_info_t* g = &infos[z * N];
            ground_row(row.x, land_pos(z), N, g);
            for (int x = 0; x < N; x++) {
                // ruts are much smaller than a pixel
                g[x].height -= g[x].fine;
                maps->height[z * N + x] = g[x].height;
            }
        }
        return;
    }
    const int first = (step - half) * rows, end = first + rows;
    for (int z = first; z < end; z++) {
        const float pz = land_pos(z);
        init_row(N, pz);
        for (int x = 0; x < N; x++) {
            const int i = z * N + x;
            const ground_info_t* g = &infos[i];
            const float slope = slope_at(x, z);
            landcover_t land = compute_land(
                row.x[x], pz, g->height, slope, g->stream, row.large[x], row.mid[x], row.small[x]
            );
            add_buildings(&land, g);
            // people keep a strip beside the roads free, sometimes wider and sometimes narrower
            const float beside = g->road + 1.5f * row.small[x];
            const float open = fminf(smooth(1.5f, 6.5f, beside), smooth(2.0f, 7.0f, g->pad));
            const float forest = land.forest * open * smooth(0.0f, 2.0f, g->stream);
            uint8_t* c = &maps->control[i * 4];
            c[0] = to_u8(forest);
            c[1] = pack_type(&land, spruce_part(row.spruce[x], g->height));
            c[2] = pack_dist(g->road);
            c[3] = pack_dist(g->stream);
            const vec3_t color = land_color(&land, x, pz, slope, height_above(x, z), g);
            uint8_t* a = &maps->albedo[i * 4];
            a[0] = linear_to_srgb8(color.x);
            a[1] = linear_to_srgb8(color.y);
            a[2] = linear_to_srgb8(color.z);
            a[3] = canopy_height(x, forest, land.hedge);
        }
    }
    // these need the next row
    for (int z = first > 0 ? first - 1 : 0; z < (end == N ? N : end - 1); z++) {
        finish_normals(z, infos);
        find_borders(z, infos);
    }
    if (step == LANDCOVER_NUM_STEPS - 1) {
        free(infos);
        infos = 0;
    }
}

// The map of the world.
const landmaps_t* landcover_maps(void) {
    return &state.maps;
}

// The coarse map of the surroundings.
const landmaps_t* landcover_outer_maps(void) {
    return &state.outer;
}

//=== surroundings =============================================================
// There are no settlements in the data, so the usual pattern is made up: the low land in the north was cleared since
// the 12th century, the high mountains and steep slopes are still forest.
static landcover_t compute_outer(float x, float z, float height, float slope) {
    const float altitude = heightmap_altitude(height);
    const float n_large = fbm2(x * 0.0009f, z * 0.0009f, 4, 53), n_mid = noise2(x * 0.0065f, z * 0.0065f, 51);
    const float cleared = 1.10f * smooth(800.0f, 420.0f, altitude) + 2.0f * n_large + 0.20f * n_mid - 2.2f * slope;
    landcover_t res = { .type = LAND_WILD, .forest = smooth(0.50f, 0.40f, cleared), .shade = 1.0f };
    if (res.forest > 0.5f) {
        return res;
    }
    if (cleared < 0.55f || slope > 0.30f) {
        res.type = LAND_PASTURE;
        return res;
    }
    // blocks of long fields, each village has another direction
    static const land_type_t crops[8] = { LAND_RYE,     LAND_OATS,   LAND_FALLOW,  LAND_PASTURE,
                                          LAND_STUBBLE, LAND_PLOWED, LAND_PASTURE, LAND_MEADOW };
    const float bend_x = x + 500.0f * noise2(x * 0.0015f, z * 0.0015f, 54);
    const float bend_z = z + 500.0f * noise2(x * 0.0015f, z * 0.0015f, 57);
    const uint32_t village = hash3((int)floorf(bend_x / 1600.0f), (int)floorf(bend_z / 1600.0f), 58);
    const float angle = VECMATH_PI * hash_float(village), c = cosf(angle), s = sinf(angle);
    const int u = (int)floorf((x * c + z * s) / 170.0f), v = (int)floorf((z * c - x * s) / 420.0f);
    res.type = crops[hash3(u, v, (int)(village & 0xFFFF)) % 8];
    return res;
}

// Creates the map of the surroundings, after the one of the world. The first half of the steps gets the heights, the
// second half everything else. Next to the world, the land use is copied from its map.
void landcover_init_outer(int step) {
    landmaps_t* maps = &state.outer;
    const int size = OUTER_N, half = LANDCOVER_NUM_OUTER_STEPS / 2, rows = size / half;
    if (step == 0) {
        *maps = (landmaps_t){
            .control = state.outer_pixels.control,
            .albedo = state.outer_pixels.albedo,
            .normal = state.outer_pixels.normal,
            .height = state.outer_pixels.height,
        };
    }
    for (int ix = 0; ix < size; ix++) {
        row.x[ix] = ((float)ix + 0.5f) * OUTERMAP_CELL - OUTER_HALF;
    }
    for (int i = (step % half) * rows * size; i < (step % half + 1) * rows * size; i++) {
        const int ix = i % size, iz = i / size;
        const float x = row.x[ix], z = ((float)iz + 0.5f) * OUTERMAP_CELL - OUTER_HALF;
        if (step < half) {
            maps->height[i] = heightmap_sample(x, z);
            continue;
        }
        if (ix == 0) {
            init_color_row(size, z);
        }
        uint8_t *control = &maps->control[i * 4], *albedo = &maps->albedo[i * 4], *normal = &maps->normal[i * 4];
        // the same as the map up to an irregular line
        const bool mirrored = coords_outside(x, z) < 200.0f + 150.0f * noise2(x * 0.004f, z * 0.004f, 56);
        if (mirrored) {
            const int k = mirrored_index(z) * N + mirrored_index(x);
            memcpy(control, &state.maps.control[k * 4], 4);
            memcpy(albedo, &state.maps.albedo[k * 4], 4);
        }
        const float left = maps->height[iz * size + clampi(ix - 1, 0, size - 1)];
        const float right = maps->height[iz * size + clampi(ix + 1, 0, size - 1)];
        const float top = maps->height[clampi(iz - 1, 0, size - 1) * size + ix];
        const float bottom = maps->height[clampi(iz + 1, 0, size - 1) * size + ix];
        const float h = maps->height[i];
        const float dx = (left - right) / (2.0f * OUTERMAP_CELL), dz = (top - bottom) / (2.0f * OUTERMAP_CELL);
        const float above = h - 0.25f * (left + right + top + bottom);
        pack_normal(normal, dx, dz, 0.02f * above);
        normal[3] = 255;
        if (!mirrored) {
            const float slope = sqrtf(dx * dx + dz * dz);
            const landcover_t land = compute_outer(x, z, h, slope);
            const ground_info_t g = { .height = h, .road = GROUND_FAR, .stream = GROUND_FAR, .pad = GROUND_FAR };
            const vec3_t color = land_color(&land, ix, z, slope, 0.6f * above, &g);
            control[0] = to_u8(land.forest);
            control[1] = pack_type(&land, spruce_part(row.spruce[ix], h));
            albedo[0] = linear_to_srgb8(color.x);
            albedo[1] = linear_to_srgb8(color.y);
            albedo[2] = linear_to_srgb8(color.z);
            albedo[3] = canopy_height(ix, land.forest, 0.0f);
        }
        // roads and streams end at the border
        control[2] = control[3] = 255;
    }
}

//=== lookups ==================================================================
// Row or column of the outer map for a coordinate, or the closest one.
static int outer_index(float v) {
    return clampi((int)((v + OUTER_HALF) / OUTERMAP_CELL), 0, OUTERMAP_SIZE - 1);
}

// a pixel in one of the two maps
typedef struct { const landmaps_t* maps; int index; } sample_t;

// Finds the pixel for a position. Up to an irregular line outside of the world, it's a mirrored one from its map, and
// behind it one from the outer map.
static sample_t find_sample(float x, float z) {
    const float dist = coords_outside(x, z);
    if (dist > MIRROR_START) {
        const float t = 0.5f + 0.5f * noise2(x * 0.05f, z * 0.05f, 96);
        if (dist > mix(MIRROR_START, MIRROR_END, sat(t))) {
            // hides the large pixels
            const float jx = 0.5f * OUTERMAP_CELL * noise2(x * 0.04f, z * 0.04f, 97);
            const float jz = 0.5f * OUTERMAP_CELL * noise2(x * 0.04f, z * 0.04f, 98);
            return (sample_t){ &state.outer, outer_index(z + jz) * OUTERMAP_SIZE + outer_index(x + jx) };
        }
    }
    return (sample_t){ &state.maps, mirrored_index(z) * N + mirrored_index(x) };
}

// From an sRGB color to linear. powf() is too slow for each plant, so this uses a table.
static vec3_t to_linear(const uint8_t* srgb) {
    static float table[256];
    if (table[255] == 0.0f) {
        for (int i = 0; i < 256; i++) {
            table[i] = powf((float)i / 255.0f, 2.2f);
        }
    }
    return vec3(table[srgb[0]], table[srgb[1]], table[srgb[2]]);
}

// Density of the forest at a position.
float landcover_forest(float x, float z) {
    const sample_t s = find_sample(x, z);
    return (float)s.maps->control[s.index * 4] / 255.0f;
}

// Horizontal part of a packed normal.
static vec2_t unpack_normal(const uint8_t* n) {
    return vec2((float)n[0] / 127.5f - 1.0f, (float)n[2] / 127.5f - 1.0f);
}

// Slope from the length of the horizontal part of a normal.
static float slope_of(float len) {
    return len / sqrtf(fmaxf(1.0f - len * len, 0.01f));
}

// Slope at a position, from the map.
float landcover_slope(float x, float z) {
    const sample_t s = find_sample(x, z);
    return slope_of(vm_length(unpack_normal(&s.maps->normal[s.index * 4])));
}

// Type of the land at a position. At the borders of rye and oats, it's more exact than the map: if the position is in a
// part of the pixel which belongs to the other side, the type comes from the neighbour, see find_borders().
land_type_t landcover_exact_type(float x, float z) {
    const sample_t s = find_sample(x, z);
    const land_type_t type = (land_type_t)(s.maps->control[s.index * 4 + 1] & 15);
    if (s.maps != &state.maps || state.borders[s.index] == 0 || coords_outside(x, z) > 0.0f) {
        return type;
    }
    const float px = (x + WORLD_HALF) / LANDMAP_CELL, pz = (z + WORLD_HALF) / LANDMAP_CELL;
    const int ix = s.index % N, iz = s.index / N;
    const int sx = clampi((int)((px - (float)ix) * PARTS), 0, PARTS - 1);
    const int sz = clampi((int)((pz - (float)iz) * PARTS), 0, PARTS - 1);
    if ((state.borders[s.index] >> (sz * PARTS + sx) & 1) == 0) {
        return type;
    }
    // the closest pixel on the other side of the border
    land_type_t res = type;
    float best = 1e6f;
    for (int i = 0; i < 9; i++) {
        const int nx = ix + i % 3 - 1, nz = iz + i / 3 - 1;
        const float dx = (float)nx + 0.5f - px, dz = (float)nz + 0.5f - pz, d = dx * dx + dz * dz;
        const land_type_t other = type_at(nx, nz);
        if (other != type && (is_grain(other) || is_grain(type)) && d < best) {
            best = d;
            res = other;
        }
    }
    return res;
}

// Height of the crops at a position. Close to the border of a field, it's a mix of both sides, from 16 positions in an
// area as large as a pixel.
float landcover_crop_height(float x, float z) {
    const int x0 = (int)floorf((x + WORLD_HALF) / LANDMAP_CELL - 0.5f);
    const int z0 = (int)floorf((z + WORLD_HALF) / LANDMAP_CELL - 0.5f);
    const land_type_t type = landcover_exact_type(x, z);
    bool border = false;
    for (int i = 0; i < 4 && !border; i++) {
        const int nx = clampi(x0 + (i & 1), 0, N - 1), nz = clampi(z0 + (i >> 1), 0, N - 1);
        border = type_at(nx, nz) != type || state.borders[nz * N + nx] != 0;
    }
    if (!border) {
        return crop_height(type);
    }
    // the average of an area as large as a pixel is a straight line, but it would be too wide
    float sum[2] = { 0.0f, 0.0f };
    int num[2] = { 0, 0 };
    for (int i = 0; i < 16; i++) {
        const float dx = (0.25f * (float)(i % 4) - 0.375f) * LANDMAP_CELL;
        const float dz = (0.25f * (float)(i / 4) - 0.375f) * LANDMAP_CELL;
        const land_type_t t = landcover_exact_type(x + dx, z + dz);
        const int k = is_grain(t) ? 1 : 0;
        sum[k] += crop_height(t);
        num[k]++;
    }
    const float beside = num[0] > 0 ? sum[0] / (float)num[0] : 0.0f, grain = num[1] > 0 ? sum[1] / (float)num[1] : 0.0f;
    return mix(beside, grain, smooth(0.3f, 0.7f, (float)num[1] / 16.0f));
}

// Everything from the maps at a position, unpacked. This is the closest pixel, without interpolation.
land_info_t landcover_info(float x, float z) {
    const sample_t s = find_sample(x, z);
    const uint8_t* c = &s.maps->control[s.index * 4];
    const uint8_t* a = &s.maps->albedo[s.index * 4];
    const vec2_t n = unpack_normal(&s.maps->normal[s.index * 4]);
    const land_type_t type = (land_type_t)(c[1] & 15);
    const float canopy = (float)a[3] / 255.0f * CANOPY_MAX;
    const float len = vm_length(n);
    return (land_info_t){
        .type = type,
        .forest = (float)c[0] / 255.0f,
        // hedges are stored as very low trees
        .hedge = canopy < 3.3f ? sat(canopy / 3.0f) : 0.0f,
        .canopy = canopy,
        .road = mix(ROAD_DIST_MIN, ROAD_DIST_MAX, (float)c[2] / 255.0f),
        .stream = mix(ROAD_DIST_MIN, ROAD_DIST_MAX, (float)c[3] / 255.0f),
        .slope = slope_of(len),
        // the afternoon is warmer than the morning
        .sun = len > 0.02f ? (0.92f * n.y - 0.38f * n.x) / len : 0.0f,
        .color = to_linear(a),
    };
}
