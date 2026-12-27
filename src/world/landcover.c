// LLM maintained
#include <stdlib.h>
#include <string.h>
#include "world/landcover.h"
#include "world/settlement.h"
#include "world/ground.h"
#include "world/heightmap.h"
#include "base/noise.h"

#define N LANDMAP_SIZE
#define STRIP_WIDTH (46.0f)
#define YARD_DEPTH (42.0f)          // buildings and garden
#define CLEARED_MIN (0.36f)         // lower values: less forest around the settlements

static struct {
    landmaps_t maps, outer;
} state;

static float land_pos(int i) {
    return ((float)i + 0.5f) * LANDMAP_CELL - WORLD_HALF;
}

// also valid outside of the map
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
    float sum = 0.0f;
    for (int i = 0; i < settlement_num_places(); i++) {
        const place_t* p = settlement_place(i);
        const float r = reach[p->type], dx = x - p->pos.x, dz = z - p->pos.y;
        const float d2 = dx * dx + dz * dz;
        if (d2 < r * r) {
            const float k = 1.0f - d2 / (r * r);
            sum += k * k;
        }
    }
    return sum;
}

landcover_t landcover_compute(float x, float z, float height, float slope, float stream) {
    const float n_large = fbm2(x * 0.0022f, z * 0.0022f, 3, 50);
    const float n_small = noise2(x * 0.03f, z * 0.03f, 60);
    landcover_t res = { .type = LAND_WILD, .forest = 1.0f };
    // clearings, wind throws, and steep rocks where nothing grows
    res.forest = smooth(-0.62f, -0.40f, n_large + 0.18f * n_small);
    // around the settlements the forest was cleared, steep slopes and wet valleys were left for last
    const float n_mid = noise2(x * 0.0065f, z * 0.0065f, 51);
    const float steep = 0.45f * slope + 1.5f * smooth(0.50f, 0.85f, slope);
    const float cleared = wood_use(x, z) + 0.75f * n_large + 0.30f * n_mid + 0.05f * n_small - steep;
    const float cut = smooth(CLEARED_MIN, CLEARED_MIN + 0.07f, cleared);
    // some of it grows back as a thicket of young trees
    const float regrowth = 0.42f * smooth(0.10f, 0.30f, noise2(x * 0.0085f, z * 0.0085f, 52) + 0.15f * n_small);
    res.forest *= 1.0f - cut * (1.0f - regrowth);
    if (cut > 0.5f && regrowth < 0.1f && cleared > CLEARED_MIN + 0.25f) {
        res.type = LAND_PASTURE;
    }
    res.forest *= smooth(1.25f, 0.95f, slope);
    const farmland_t farm = settlement_farmland(x, z);
    if (farm.place >= 0) {
        const place_t* place = settlement_place(farm.place);
        const bool deserted = place->type == PLACE_DESERTED, village = place->type == PLACE_VILLAGE || deserted;
        const float along = farm.along / STRIP_WIDTH + (farm.side > 0 ? 0.5f : 0.0f);
        const int strip = (int)floorf(along);
        const uint32_t h = hash3(strip, farm.place, farm.side);
        const float depth = farm.depth * (0.62f + 0.38f * hash_float(h)) + 22.0f * n_small + 60.0f * n_large;
        const float d = farm.dist;
        // steep slopes stay forest, but not directly in front of a town wall
        const float open = village ? YARD_DEPTH : place->core + (place->type == PLACE_FARM ? 0.0f : 70.0f);
        const float inside =
            smooth(8.0f, -8.0f, d - depth) * (d < open ? 1.0f : smooth(0.66f, 0.50f, slope + 0.08f * n_small));
        const float edge = (0.5f - fabsf(along - floorf(along) - 0.5f)) * STRIP_WIDTH;
        const float field_depth = 95.0f + 40.0f * hash_float(hash3(strip / 3, farm.place, 7));
        const int block = (int)((d - YARD_DEPTH) / field_depth);
        // three-field rotation: all strips of a block grow about the same
        const uint32_t rotation = hash3(block, farm.place * 2 + (farm.side > 0 ? 1 : 0), 21) +
                                  (hash_float(hash3(strip, block, farm.place)) < 0.3f ? 1u : 0u);
        res.furrow = atan2f(farm.dir.y, farm.dir.x);
        res.furrow = res.furrow < 0.0f ? res.furrow + VECMATH_PI : res.furrow;
        if (inside > 0.5f) {
            if (!village && d < place->core + 5.0f) {
                res.type = place->type == PLACE_MONASTERY ? LAND_GARDEN : LAND_YARD;
            } else if (d < YARD_DEPTH + 6.0f * n_small && village) {
                res.type = d < 24.0f ? LAND_YARD : LAND_GARDEN;
            } else if (slope > 0.34f || d > depth * 0.80f || height > 520.0f) {
                res.type = LAND_PASTURE;
            } else {
                static const land_type_t crops[6] = { LAND_RYE,     LAND_OATS, LAND_FALLOW,
                                                      LAND_STUBBLE, LAND_RYE,  LAND_PLOWED };
                res.type = crops[rotation % 6];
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
            // the old strips are still visible: some are pasture, others are full of young trees
            const float young = smooth(0.35f, 0.75f, hash_float(h) + 0.35f * n_small + 0.0012f * (d - 150.0f));
            res.type = young > 0.5f ? LAND_WILD : LAND_PASTURE;
            res.forest = fmaxf(res.forest * (1.0f - inside), 0.75f * young);
        } else {
            res.forest *= 1.0f - inside;
        }
    }
    // clearings on mountains, for the view
    for (int i = 0; i < settlement_num_places(); i++) {
        const place_t* p = settlement_place(i);
        if (p->type != PLACE_MOUNTAIN || p->fields == 0.0f || res.type == LAND_YARD || res.type == LAND_GARDEN) {
            continue;
        }
        const float open = smooth(1.0f, 0.9f, vm_distance(vec2(x, z), p->pos) / p->fields + 0.1f * n_small);
        res.forest *= 1.0f - open;
        if (open > 0.5f) {
            res.type = LAND_PASTURE;
            res.hedge = 0.0f;
        }
    }
    // wet meadows next to the streams
    const float meadow = smooth(11.0f, 5.0f, stream + 5.0f * n_small) * smooth(0.45f, 0.25f, slope);
    if (meadow > 0.5f && res.type != LAND_YARD) {
        res.type = LAND_MEADOW;
        res.forest *= 0.35f;
    }
    return res;
}

float landcover_spruce(float x, float z, float height) {
    return smooth(-0.3f, 0.3f, fbm2(x * 0.004f, z * 0.004f, 5, 90) + (height - 285.0f) * 0.0028f);
}

static vec3_t land_color(const landcover_t* land, float x, float z, float slope, const ground_info_t* g) {
    static const uint32_t colors[NUM_LAND_TYPES] = {
        [LAND_WILD] = 0x3E3E2A, [LAND_MEADOW] = 0x37422A, [LAND_PASTURE] = 0x3F432B, [LAND_RYE] = 0x6B614C,
        [LAND_OATS] = 0x635A45, [LAND_STUBBLE] = 0x645C4B, [LAND_PLOWED] = 0x413730, [LAND_FALLOW] = 0x4B4732,
        [LAND_GARDEN] = 0x3B432B, [LAND_YARD] = 0x48423A,
    };
    static vec3_t linear[NUM_LAND_TYPES];
    if (linear[0].x == 0.0f) {
        for (int i = 0; i < NUM_LAND_TYPES; i++) {
            linear[i] = srgb_to_linear(colors[i]);
        }
    }
    vec3_t c = linear[land->type];
    const float tint = 1.0f + 0.22f * noise2(x * 0.011f, z * 0.011f, 80) + 0.12f * noise2(x * 0.07f, z * 0.07f, 81);
    c = vm_mul(c, tint);
    // dry grass, and dark heather or wet ground
    static const float rough[NUM_LAND_TYPES] = {
        [LAND_WILD] = 1.0f, [LAND_PASTURE] = 0.75f, [LAND_MEADOW] = 0.4f, [LAND_FALLOW] = 0.5f, [LAND_YARD] = 0.3f,
    };
    const float patch = noise2(x * 0.017f, z * 0.017f, 82) + 0.6f * noise2(x * 0.075f, z * 0.075f, 83);
    c = vm_lerp(c, vec3(0.100f, 0.080f, 0.045f), 0.75f * rough[land->type] * smooth(0.05f, 0.60f, patch));
    c = vm_lerp(c, vec3(0.032f, 0.028f, 0.019f), 0.70f * rough[land->type] * smooth(0.10f, 0.65f, -patch));
    // the canopy: spruce is darker than beech
    const float height = g->height;
    const float spruce = landcover_spruce(x, z, height);
    const vec3_t leaves = vm_lerp(vec3(0.031f, 0.036f, 0.015f), vec3(0.0095f, 0.0140f, 0.0095f), spruce);
    c = vm_lerp(c, vm_mul(leaves, tint), smooth(0.2f, 0.7f, land->forest));
    c = vm_lerp(c, vec3(0.13f, 0.12f, 0.105f), smooth(0.95f, 1.35f, slope) * (1.0f - 0.7f * land->forest));
    c = vm_lerp(c, vec3(0.105f, 0.072f, 0.058f), 0.85f * smooth(0.15f, 0.7f, g->spoil));
    c = vm_lerp(c, vec3(0.080f, 0.069f, 0.055f), smooth(1.5f, -0.5f, g->road));
    c = vm_lerp(c, vm_mul(leaves, 1.3f), 0.7f * land->hedge);
    c = vm_lerp(c, vec3(0.045f, 0.055f, 0.040f), smooth(0.5f, -0.8f, g->stream));
    return c;
}

static uint8_t linear_to_srgb8(float x) {
    return to_u8(powf(sat(x), 1.0f / 2.2f));
}

static uint8_t pack_dist(float d) {
    return to_u8((d - ROAD_DIST_MIN) / (ROAD_DIST_MAX - ROAD_DIST_MIN));
}

static float at(int x, int z) {
    return state.maps.height[clampi(z, 0, N - 1) * N + clampi(x, 0, N - 1)];
}

static void alloc_maps(landmaps_t* maps, size_t size) {
    maps->control = malloc(size * size * 4);
    maps->albedo = malloc(size * size * 4);
    maps->normal = malloc(size * size * 4);
    maps->height = malloc(size * size * sizeof(float));
}

static uint8_t canopy_height(float x, float z, float forest, float hedge) {
    const float trees = (15.0f + 9.0f * noise2(x * 0.05f, z * 0.05f, 95)) * smooth(0.25f, 0.6f, forest);
    return to_u8(fmaxf(trees, 3.0f * hedge) / CANOPY_MAX);
}

// 'dx' and 'dz': slope of the ground, 'above': height above the average of the surroundings
static void pack_normal(uint8_t* n, float dx, float dz, float above) {
    const float s = 1.0f / sqrtf(1.0f + dx * dx + dz * dz);
    n[0] = to_u8(0.5f + 0.5f * dx * s);
    // ambient occlusion from the curvature of the terrain
    n[1] = to_u8(sat(0.85f + above));
    n[2] = to_u8(0.5f + 0.5f * dz * s);
}

void landcover_init(int step) {
    static ground_info_t* infos;
    landmaps_t* maps = &state.maps;
    const int half = LANDCOVER_NUM_STEPS / 2;
    if (step == 0) {
        alloc_maps(maps, N);
        infos = malloc(N * N * sizeof(ground_info_t));
    }
    const int rows = N / half;
    if (step < half) {
        for (int z = step * rows; z < (step + 1) * rows; z++) {
            for (int x = 0; x < N; x++) {
                const ground_info_t g = ground_info(land_pos(x), land_pos(z));
                infos[z * N + x] = g;
                maps->height[z * N + x] = g.height;
            }
        }
        return;
    }
    for (int z = (step - half) * rows; z < (step - half + 1) * rows; z++) {
        for (int x = 0; x < N; x++) {
            const int i = z * N + x;
            const ground_info_t* g = &infos[i];
            const float px = land_pos(x), pz = land_pos(z);
            const float dx = (at(x - 1, z) - at(x + 1, z)) / (2.0f * LANDMAP_CELL);
            const float dz = (at(x, z - 1) - at(x, z + 1)) / (2.0f * LANDMAP_CELL);
            const float slope = sqrtf(dx * dx + dz * dz);
            landcover_t land = landcover_compute(px, pz, g->height, slope, g->stream);
            if (g->pad < 7.0f && land.type >= LAND_RYE && land.type <= LAND_FALLOW) {
                // nobody plows directly in front of a house
                land.type = LAND_GARDEN;
            }
            if (g->spoil > 0.0f) {
                land.type = g->spoil > 0.4f ? LAND_YARD : land.type;
                land.forest *= 1.0f - g->spoil;
                land.hedge = 0.0f;
            }
            const float open = fminf(smooth(0.5f, 3.5f, g->road), smooth(2.0f, 7.0f, g->pad));
            const float forest = land.forest * open * smooth(0.0f, 2.0f, g->stream);
            uint8_t* c = &maps->control[i * 4];
            c[0] = to_u8(forest);
            c[1] = (uint8_t)((int)land.type | ((int)(land.furrow / VECMATH_PI * 16.0f) & 15) << 4);
            c[2] = pack_dist(g->road);
            c[3] = pack_dist(g->stream);
            const vec3_t color = land_color(&land, px, pz, slope, g);
            uint8_t* a = &maps->albedo[i * 4];
            a[0] = linear_to_srgb8(color.x);
            a[1] = linear_to_srgb8(color.y);
            a[2] = linear_to_srgb8(color.z);
            a[3] = canopy_height(px, pz, forest, land.hedge);
            const float mean = 0.25f * (at(x - 5, z) + at(x + 5, z) + at(x, z - 5) + at(x, z + 5));
            uint8_t* n = &maps->normal[i * 4];
            pack_normal(n, dx, dz, 0.035f * (g->height - mean));
            n[3] = pack_dist(g->pad);
        }
    }
    if (step == LANDCOVER_NUM_STEPS - 1) {
        free(infos);
        infos = 0;
    }
}

const landmaps_t* landcover_maps(void) {
    return &state.maps;
}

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
    landcover_t res = { .type = LAND_WILD, .forest = smooth(0.50f, 0.40f, cleared) };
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

void landcover_init_outer(int step) {
    landmaps_t* maps = &state.outer;
    const int size = OUTERMAP_SIZE, half = LANDCOVER_NUM_OUTER_STEPS / 2, rows = size / half;
    if (step == 0) {
        alloc_maps(maps, (size_t)size);
    }
    for (int i = (step % half) * rows * size; i < (step % half + 1) * rows * size; i++) {
        const int ix = i % size, iz = i / size;
        const float x = ((float)ix + 0.5f) * OUTERMAP_CELL - OUTER_HALF;
        const float z = ((float)iz + 0.5f) * OUTERMAP_CELL - OUTER_HALF;
        if (step < half) {
            maps->height[i] = heightmap_sample(x, z);
            continue;
        }
        uint8_t *control = &maps->control[i * 4], *albedo = &maps->albedo[i * 4], *normal = &maps->normal[i * 4];
        // the same as the map up to an irregular line
        const bool mirrored = world_outside(x, z) < 200.0f + 150.0f * noise2(x * 0.004f, z * 0.004f, 56);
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
        pack_normal(normal, dx, dz, 0.02f * (h - 0.25f * (left + right + top + bottom)));
        normal[3] = 255;
        if (!mirrored) {
            const float slope = sqrtf(dx * dx + dz * dz);
            const landcover_t land = compute_outer(x, z, h, slope);
            const ground_info_t g = { .height = h, .road = GROUND_FAR, .stream = GROUND_FAR, .pad = GROUND_FAR };
            const vec3_t color = land_color(&land, x, z, slope, &g);
            control[0] = to_u8(land.forest);
            control[1] = (uint8_t)land.type;
            albedo[0] = linear_to_srgb8(color.x);
            albedo[1] = linear_to_srgb8(color.y);
            albedo[2] = linear_to_srgb8(color.z);
            albedo[3] = canopy_height(x, z, land.forest, 0.0f);
        }
        // roads and streams end at the border
        control[2] = control[3] = 255;
    }
}

//=== lookups ==================================================================
static int outer_index(float v) {
    return clampi((int)((v + OUTER_HALF) / OUTERMAP_CELL), 0, OUTERMAP_SIZE - 1);
}

typedef struct { const landmaps_t* maps; int index; } sample_t;

static sample_t find_sample(float x, float z) {
    const float dist = world_outside(x, z);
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

float landcover_forest(float x, float z) {
    const sample_t s = find_sample(x, z);
    return (float)s.maps->control[s.index * 4] / 255.0f;
}

land_type_t landcover_type(float x, float z) {
    const sample_t s = find_sample(x, z);
    return (land_type_t)(s.maps->control[s.index * 4 + 1] & 15);
}

static float map_dist(float x, float z, int channel) {
    const sample_t s = find_sample(x, z);
    return mix(ROAD_DIST_MIN, ROAD_DIST_MAX, (float)s.maps->control[s.index * 4 + channel] / 255.0f);
}

float landcover_road(float x, float z) {
    return map_dist(x, z, 2);
}

float landcover_stream(float x, float z) {
    return map_dist(x, z, 3);
}

land_shape_t landcover_shape(float x, float z) {
    const sample_t s = find_sample(x, z);
    const uint8_t* n = &s.maps->normal[s.index * 4];
    const float nx = (float)n[0] / 127.5f - 1.0f, nz = (float)n[2] / 127.5f - 1.0f;
    const float len = sqrtf(nx * nx + nz * nz);
    return (land_shape_t){
        .slope = len / sqrtf(fmaxf(1.0f - len * len, 0.01f)),
        // the afternoon is warmer than the morning
        .sun = len > 0.02f ? (0.92f * nz - 0.38f * nx) / len : 0.0f,
    };
}

float landcover_hedge(float x, float z) {
    const sample_t s = find_sample(x, z);
    const uint8_t* a = &s.maps->albedo[s.index * 4];
    // hedges are stored as very low trees
    const float height = (float)a[3] / 255.0f * CANOPY_MAX;
    return height < 3.3f ? sat(height / 3.0f) : 0.0f;
}

vec3_t landcover_color(float x, float z) {
    static float table[256];
    if (table[255] == 0.0f) {
        for (int i = 0; i < 256; i++) {
            table[i] = powf((float)i / 255.0f, 2.2f);
        }
    }
    const sample_t s = find_sample(x, z);
    const uint8_t* a = &s.maps->albedo[s.index * 4];
    return vec3(table[a[0]], table[a[1]], table[a[2]]);
}

uint8_t landcover_canopy(float x, float z) {
    const sample_t s = find_sample(x, z);
    return s.maps->albedo[s.index * 4 + 3];
}
