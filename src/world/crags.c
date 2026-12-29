// LLM maintained
#include <assert.h>
#include <stdlib.h>
#include "world/crags.h"
#include "world/internal/crags_internal.h"
#include "world/world.h"
#include "world/heightmap.h"
#include "world/ground.h"
#include "world/settlement.h"
#include "world/building.h"
#include "world/internal/basalt.h"
#include "world/internal/coords.h"
#include "world/internal/landcover_internal.h"
#include "world/internal/settlement_internal.h"
#include "base/noise.h"
#include "base/rng.h"

#define MAX_CRAGS (4096)
#define MAX_BODIES (16384)
#define MAX_COLUMNS (4096)
#define TILES (320)                 // in both directions, a crag for each one with steep slopes
#define TILE (WORLD_SIZE / TILES)
#define PARTS (7)                   // of a tile, in both directions
#define BARE_LOWER (0.32f)          // rocks are also on slopes which aren't as steep, see bareness()
#define MAX_REACH (16.0f)           // of a wall or block, for is_free()
#define MAX_NEAR (4096)
#define FAR (10.0f)                 // the largest result of crags_distance()

static struct {
    crag_t crags[MAX_CRAGS];
    int num_crags;
    crag_body_t* bodies;
    int num_bodies;
    crag_column_t* columns;
    int num_columns;
    int first[TILES * TILES + 1];   // into 'items'
    int* items;                     // crags which matter for positions in a tile
} state;

// Positions from OpenStreetMap, see docs/spec/places.md. The sizes are estimated. Nearly all rocks are a wall in the
// slope: the elevation data already has their height, and only a small part is higher than the ground behind them.
static const struct {
    const char* name;
    utm_t pos;
    float rise;                     // above the ground behind it
    float width;                    // half of the width of a part
    int num;
} places[] = {
    { "Totenstein", { 343007, 5601144 }, 3.0f, 6.5f, 6 },
    { "Ottenstein", { 343286, 5600976 }, 3.0f, 6.5f, 6 },
    { "Teufelstein", { 341259, 5603826 }, 2.5f, 5.5f, 5 },
    { "Eisenstein", { 339253, 5606718 }, 2.5f, 4.5f, 4 },
    { "Bastei", { 339237, 5605332 }, 2.0f, 5.5f, 4 },
    { "Hefekloßfelsen", { 339342, 5593983 }, 3.0f, 3.5f, 3 },
    { "Oberglobenstein", { 343076, 5596130 }, 2.5f, 5.0f, 4 },
    { "Turban", { 343046, 5595958 }, 2.5f, 6.5f, 4 },
    { "Schiefer Zahn", { 343055, 5595903 }, 4.0f, 6.0f, 4 },
    { "Felsglocke", { 342779, 5595861 }, 3.5f, 6.5f, 4 },
    { "Magnetenwand", { 342448, 5596291 }, 1.5f, 6.0f, 6 },
    { "Eduardstein", { 343269, 5598739 }, 2.0f, 4.5f, 3 },
    { "Bärenhöhle", { 344411, 5602032 }, 2.5f, 4.5f, 4 },
    { "Kutschfelsen", { 341167, 5605254 }, 2.0f, 4.5f, 4 },
    { "Stollkäpp", { 341426, 5604926 }, 2.0f, 4.0f, 3 },
    { "Gregoriusfelsen", { 345533, 5604952 }, 2.0f, 4.0f, 3 },
    { "Langer Felsen", { 347136, 5606849 }, 2.0f, 4.5f, 6 },
    { "Ziegenfels", { 348288, 5599081 }, 2.0f, 4.0f, 3 },
    { "Ziegenstich", { 351964, 5595560 }, 1.5f, 4.5f, 3 },
    { "Hirschstein", { 341734, 5597714 }, 2.5f, 4.0f, 4 },
    { "Pasterlefelsen", { 342223, 5593168 }, 2.0f, 4.0f, 3 },
    { "Kammerstein", { 339397, 5594541 }, 2.5f, 4.5f, 4 },
};

// The castle of Schwarzenberg stands on a rock, which was not only visible where it's very steep.
static const struct {
    utm_t pos;
    float radius;
} bare[] = {
    { { 343215, 5600708 }, 75.0f },
};

//=== shape ====================================================================
vec3_t crags_layers(void) {
    return vm_normalize(vec3(0.35f, 1.0f, 0.25f));
}

static vec3_t random_vec(rng_t* rng, float size) {
    const float x = rng_range(rng, -size, size), y = rng_range(rng, -size, size);
    return vec3(x, y, rng_range(rng, -size, size));
}

// joints are nearly at right angles to the layers, but the walls don't lean over that much
static vec3_t joint(vec3_t dir) {
    const vec3_t n = crags_layers();
    return vm_normalize(mad3(dir, n, -0.6f * vm_dot(dir, n)));
}

static void init_planes(crag_body_t* b, rng_t* rng) {
    const vec3_t ju = joint(b->u), jv = joint(b->v);
    // loose blocks have turned
    const vec3_t up = b->n.y > 0.999f ? crags_layers() : b->n;
    for (int k = 0; k < CRAG_BLOCKS; k++) {
        for (int i = 0; i < CRAG_PLANES; i++) {
            crag_plane_t* p = &b->planes[k][i];
            if (i < 6) {
                const vec3_t axis = i < 2 ? ju : (i < 4 ? up : jv);
                const float size = i < 2 ? b->size.x : (i < 4 ? b->size.y : b->size.z);
                // the first block makes sure that the body has the full size
                const float part = k == 0 ? 0.95f : rng_range(rng, 0.45f, 1.0f);
                vec3_t n = vm_add(vm_mul(axis, (i & 1) ? -1.0f : 1.0f), random_vec(rng, 0.13f));
                if (i < 2 || i > 3) {
                    // narrower at the top, most of all the front
                    n.y += i == 0 ? 0.28f : 0.18f;
                }
                p->normal = vm_normalize(n);
                p->dist = size * (k == 0 && i != 2 ? 0.8f : part);
            } else {
                // cuts off a corner
                const vec3_t d = vm_normalize(random_vec(rng, 1.0f));
                const vec3_t e = vec3(
                    vm_dot(d, b->u) * b->size.x, vm_dot(d, b->n) * b->size.y, vm_dot(d, b->v) * b->size.z
                );
                p->normal = d;
                p->dist = vm_length(e) * rng_range(rng, 0.80f, 1.1f);
            }
        }
    }
}

//=== places ===================================================================
static int tile_index(float v) {
    return clampi((int)((v + WORLD_HALF) / TILE), 0, TILES - 1);
}

typedef struct { int items[MAX_NEAR], num; } near_t;

// The buildings close to a tile. There are many questions for each tile, and more than 10000 buildings.
static const near_t* near_buildings(float x, float z) {
    static near_t near;
    static int last = -1;
    const int tx = tile_index(x), tz = tile_index(z), tile = tz * TILES + tx;
    if (tile == last) {
        return &near;
    }
    last = tile;
    near.num = 0;
    const float cx = ((float)tx + 0.5f) * TILE - WORLD_HALF, cz = ((float)tz + 0.5f) * TILE - WORLD_HALF;
    for (int i = 0; i < settlement_num_buildings(); i++) {
        const building_t* b = settlement_building(i);
        const float far = 0.5f * TILE + MAX_REACH + 1.0f + b->w + b->d;
        if (fabsf(cx - b->pos.x) < far && fabsf(cz - b->pos.z) < far) {
            assert(near.num < MAX_NEAR);
            near.items[near.num++] = i;
        }
    }
    return &near;
}

// roads, streams and houses have been there first
static bool is_free(float x, float z, float radius) {
    if (fmaxf(fabsf(x), fabsf(z)) + radius > WORLD_HALF - 5.0f) {
        return false;
    }
    for (int i = 0; i < 9; i++) {
        const float a = step_angle(i, 8), r = i < 8 ? radius : 0.0f;
        const ground_info_t g = ground_info(x + r * cosf(a), z + r * sinf(a));
        if (g.road < 1.0f || g.pad < 2.0f || g.stream < 1.0f) {
            return false;
        }
    }
    assert(radius < MAX_REACH);
    const near_t* near = near_buildings(x, z);
    for (int i = 0; i < near->num; i++) {
        const building_t* b = settlement_building(near->items[i]);
        const float dx = x - b->pos.x, dz = z - b->pos.z, far = radius + b->w + b->d;
        if (fabsf(dx) > far || fabsf(dz) > far) {
            continue;
        }
        // rocks can touch a wall, but not a house
        const float c = cosf(b->yaw), s = sinf(b->yaw), margin = b->type == BUILDING_WALL ? -0.5f : 1.0f;
        const float px = fmaxf(fabsf(dx * c - dz * s) - 0.5f * b->w, 0.0f);
        const float pz = fmaxf(fabsf(dx * s + dz * c) - 0.5f * b->d, 0.0f);
        if (px * px + pz * pz < (radius + margin) * (radius + margin)) {
            return false;
        }
    }
    return true;
}

static vec2_t downhill(float x, float z, float step) {
    return vec2(
        (ground_height(x - step, z) - ground_height(x + step, z)) / (2.0f * step),
        (ground_height(x, z - step) - ground_height(x, z + step)) / (2.0f * step)
    );
}

static void add_body(const crag_body_t* body, rng_t* rng) {
    if (state.num_bodies == MAX_BODIES) {
        return;
    }
    crag_body_t* b = &state.bodies[state.num_bodies++];
    *b = *body;
    b->seed = rng_int(rng, 100000);
    init_planes(b, rng);
}

// a part of the wall
static bool add_wall(rng_t* rng, float x, float z, vec2_t dir, float rise, float width) {
    const float turn = rng_range(rng, -0.25f, 0.25f), c = cosf(turn), s = sinf(turn);
    const vec3_t u = vec3(dir.x * c - dir.y * s, 0.0f, dir.x * s + dir.y * c), v = vec3(-u.z, 0.0f, u.x);
    const float depth = width * rng_range(rng, 0.55f, 0.85f);
    if (!is_free(x, z, fmaxf(depth, width) * 0.9f)) {
        return false;
    }
    const float front = ground_height(x + u.x * depth, z + u.z * depth);
    const float back = ground_height(x - u.x * depth, z - u.z * depth);
    const float top = fmaxf(front, back) + rise, bottom = fminf(front, back) - 3.0f;
    add_body(&(crag_body_t){
        .center = vec3(x, 0.5f * (top + bottom), z),
        .u = u, .n = vec3(0.0f, 1.0f, 0.0f), .v = v, .size = vec3(depth, 0.5f * (top - bottom), width),
    }, rng);
    return true;
}

// has fallen down
static void add_loose(rng_t* rng, float x, float z, float size) {
    if (!is_free(x, z, 1.5f * size)) {
        return;
    }
    const vec3_t n = vm_normalize(vm_add(vec3(0.0f, 1.0f, 0.0f), random_vec(rng, 0.5f)));
    const vec3_t u = vm_normalize(vm_cross(n, random_vec(rng, 1.0f)));
    add_body(&(crag_body_t){
        .center = vec3(x, ground_height(x, z) + 0.15f * size, z),
        .u = u, .n = n, .v = vm_cross(u, n),
        .size = vec3(size * rng_range(rng, 0.8f, 1.4f), 0.6f * size, size),
    }, rng);
}

static void add_crag(const char* name, int first, int first_column) {
    if ((state.num_bodies == first && state.num_columns == first_column) || state.num_crags == MAX_CRAGS) {
        state.num_bodies = first;
        state.num_columns = first_column;
        return;
    }
    vec3_t lo = vec3(1e6f, 1e6f, 1e6f), hi = vec3(-1e6f, -1e6f, -1e6f);
    for (int i = first; i < state.num_bodies; i++) {
        const crag_body_t* b = &state.bodies[i];
        const float r = 1.2f * vm_length(b->size);
        lo = vm_min(lo, vm_sub(b->center, vec3(r, r, r)));
        hi = vm_max(hi, vm_add(b->center, vec3(r, r, r)));
    }
    for (int i = first_column; i < state.num_columns; i++) {
        const crag_column_t* c = &state.columns[i];
        for (int k = 0; k < c->num_sides; k++) {
            lo = vm_min(lo, vm_min(c->top[k], c->bottom[k]));
            hi = vm_max(hi, vm_max(c->top[k], c->bottom[k]));
        }
    }
    state.crags[state.num_crags++] = (crag_t){
        .name = name, .first = first, .num = state.num_bodies - first,
        .first_column = first_column, .num_columns = state.num_columns - first_column,
        .center = vm_lerp(lo, hi, 0.5f), .radius = 0.5f * vm_distance(lo, hi),
    };
}

static void add_place(const char* name, float x, float z, float rise, float width, int num) {
    const int first = state.num_bodies;
    rng_t rng = rng_init(hash2((int)(x * 4.0f), (int)(z * 4.0f)));
    const vec2_t slope = downhill(x, z, 8.0f);
    const float steep = vm_length(slope);
    const vec2_t dir = steep > 0.02f ? vm_div(slope, steep) : vec2(1.0f, 0.0f);
    for (int i = 0; i < num; i++) {
        // the highest one is in the middle, the others are at different distances
        const float t = (float)((i + 1) / 2) * ((i & 1) ? -1.0f : 1.0f);
        const float h = rise * (i == 0 ? 1.0f : rng_range(&rng, 0.1f, 0.7f));
        const float along = t * width * rng_range(&rng, 1.0f, 1.4f);
        const float down = i == 0 ? 0.0f : width * rng_range(&rng, -0.7f, 0.7f);
        const float w = width * (i == 0 ? 1.0f : rng_range(&rng, 0.6f, 1.0f));
        const vec2_t p = vec2(x + dir.x * down - dir.y * along, z + dir.y * down + dir.x * along);
        // no single blocks where it's flat
        const vec2_t local = downhill(p.x, p.y, 5.0f);
        if (i == 0 || vm_length(local) > 0.5f) {
            add_wall(&rng, p.x, p.y, dir, h, w);
        }
    }
    for (int i = 0; i < num + 1 && state.num_bodies > first; i++) {
        const float along = (float)num * width * rng_range(&rng, -0.7f, 0.7f);
        const float down = width * rng_range(&rng, 1.5f, 3.5f), s = rng_float(&rng);
        add_loose(&rng, x + dir.x * down - dir.y * along, z + dir.y * down + dir.x * along, 0.5f + 1.5f * s * s);
    }
    add_crag(name, first, state.num_columns);
}

static float bareness(float x, float z) {
    float res = 0.0f;
    for (int i = 0; i < COUNTOF(bare); i++) {
        const float dist = vm_distance(coords_from_utm(bare[i].pos), vec2(x, z));
        res = fmaxf(res, smooth(bare[i].radius, 0.6f * bare[i].radius, dist));
    }
    return res;
}

// Steep slopes are covered with rock: many walls next to each other, like steps
static void add_tile(int tx, int tz) {
    const int first = state.num_bodies, first_column = state.num_columns;
    rng_t rng = rng_init(hash3(tx, tz, 77));
    for (int i = 0; i < PARTS * PARTS; i++) {
        const float u = ((float)(i % PARTS) + rng_float(&rng)) / PARTS;
        const float v = ((float)(i / PARTS) + rng_float(&rng)) / PARTS;
        const float size = rng_float(&rng), limit = rng_float(&rng);
        const float x = ((float)tx + u) * TILE - WORLD_HALF, z = ((float)tz + v) * TILE - WORLD_HALF;
        const float ground = landcover_slope(x, z);
        if (ground < 0.65f - BARE_LOWER) {
            continue;
        }
        const float lower = BARE_LOWER * bareness(x, z);
        if (ground < 0.65f - lower) {
            continue;
        }
        if (basalt_area(x, z) > 0.5f) {
            // broken columns, the cliff is somewhere else
            if (size > 0.45f && state.num_columns < MAX_COLUMNS && is_free(x, z, 1.0f)) {
                state.columns[state.num_columns++] = basalt_block(x, z, 0.4f + 0.9f * size * size, rng.state);
            }
            continue;
        }
        if (settlement_mining(x, z) < 1.3f && heightmap_sample(x, z) - ground_height(x, z) < 3.0f) {
            // heaps and small pits are only loose stones, the open cuts reach the bedrock
            continue;
        }
        const vec2_t slope = downhill(x, z, 4.0f);
        const float steep = vm_length(slope), patches = 0.12f * noise2(x * 0.04f, z * 0.04f, 78);
        if (steep + patches > mix(0.81f, 0.96f, limit) - lower) {
            const float rise = rng_range(&rng, 0.1f, 0.9f) + 0.8f * powf(size, 6.0f);
            const vec2_t dir = vm_div(slope, steep);
            const float width = 2.8f + 2.4f * size * size;
            if (!add_wall(&rng, x, z, dir, rise, width)) {
                // next to a road or house
                add_wall(&rng, x, z, dir, 0.6f * rise, 0.5f * width);
            }
        }
    }
    add_crag(0, first, first_column);
}

static void init_lookup(void) {
    // first count the crags for each tile, then fill them in
    int* count = calloc(TILES * TILES, sizeof(int));
    for (int pass = 0; pass < 2; pass++) {
        for (int i = 0; i < state.num_crags; i++) {
            const vec3_t c = state.crags[i].center;
            const float r = state.crags[i].radius + FAR;
            for (int z = tile_index(c.z - r); z <= tile_index(c.z + r); z++) {
                for (int x = tile_index(c.x - r); x <= tile_index(c.x + r); x++) {
                    const int k = z * TILES + x;
                    if (pass == 1) {
                        state.items[state.first[k] + --count[k]] = i;
                    } else {
                        count[k]++;
                    }
                }
            }
        }
        if (pass == 0) {
            for (int k = 0; k < TILES * TILES; k++) {
                state.first[k + 1] = state.first[k] + count[k];
            }
            state.items = malloc((size_t)(state.first[TILES * TILES] + 1) * sizeof(int));
        }
    }
    free(count);
}

void crags_init(void) {
    state.bodies = malloc(MAX_BODIES * sizeof(crag_body_t));
    state.columns = malloc(MAX_COLUMNS * sizeof(crag_column_t));
    const int num = basalt_cliff(state.columns, MAX_COLUMNS);
    while (state.num_columns < num) {
        const int first = state.num_columns, section = state.columns[first].section;
        while (state.num_columns < num && state.columns[state.num_columns].section == section) {
            state.num_columns++;
        }
        add_crag("Orgelpfeifen", 0, first);
    }
    for (int i = 0; i < COUNTOF(places); i++) {
        const vec2_t p = coords_from_utm(places[i].pos);
        add_place(places[i].name, p.x, p.y, places[i].rise, places[i].width, places[i].num);
    }
    for (int z = 0; z < TILES; z++) {
        for (int x = 0; x < TILES; x++) {
            add_tile(x, z);
        }
    }
    state.bodies = realloc(state.bodies, (size_t)(state.num_bodies + 1) * sizeof(crag_body_t));
    state.columns = realloc(state.columns, (size_t)(state.num_columns + 1) * sizeof(crag_column_t));
    init_lookup();
}

int crags_num(void) {
    return state.num_crags;
}

const crag_t* crags_get(int index) {
    return &state.crags[index];
}

const crag_body_t* crags_body(int index) {
    return &state.bodies[index];
}

const crag_column_t* crags_column(int index) {
    return &state.columns[index];
}

//=== collision ================================================================
// Bodies are made of several blocks, a column is a single one.
typedef struct { vec3_t center; const crag_plane_t* planes; } block_t;

static int num_blocks(const crag_t* c) {
    return CRAG_BLOCKS * c->num + c->num_columns;
}

static block_t get_block(const crag_t* c, int k) {
    if (k < CRAG_BLOCKS * c->num) {
        const crag_body_t* b = &state.bodies[c->first + k / CRAG_BLOCKS];
        return (block_t){ b->center, b->planes[k % CRAG_BLOCKS] };
    }
    const crag_column_t* column = &state.columns[c->first_column + k - CRAG_BLOCKS * c->num];
    return (block_t){ column->center, column->planes };
}

static float block_distance(const block_t* b, vec3_t p) {
    float res = -1e6f;
    for (int i = 0; i < CRAG_PLANES; i++) {
        const crag_plane_t* plane = &b->planes[i];
        res = fmaxf(res, vm_dot(p, plane->normal) - plane->dist);
    }
    return res;
}

float crags_distance(vec3_t pos) {
    float res = FAR;
    const int tile = tile_index(pos.z) * TILES + tile_index(pos.x);
    for (int i = state.first[tile]; i < state.first[tile + 1]; i++) {
        const crag_t* c = &state.crags[state.items[i]];
        const float outside = vm_distance(pos, c->center) - c->radius;
        if (outside > res) {
            continue;
        }
        for (int k = 0; k < num_blocks(c); k++) {
            const block_t b = get_block(c, k);
            res = fminf(res, block_distance(&b, vm_sub(pos, b.center)));
        }
    }
    return res;
}

static bool is_near(const crag_t* c, float x, float z) {
    const float dx = x - c->center.x, dz = z - c->center.z, r = c->radius + 1.0f;
    return dx * dx + dz * dz < r * r;
}

float crags_top(float x, float z, float height, float max_y) {
    float res = height;
    const int tile = tile_index(z) * TILES + tile_index(x);
    for (int i = state.first[tile]; i < state.first[tile + 1]; i++) {
        const crag_t* c = &state.crags[state.items[i]];
        if (!is_near(c, x, z)) {
            continue;
        }
        for (int k = 0; k < num_blocks(c); k++) {
            const block_t b = get_block(c, k);
            const vec3_t p = vec3(x - b.center.x, 0.0f, z - b.center.z);
            // the part of a vertical line which is inside of the block
            float lo = -1e6f, hi = 1e6f;
            for (int j = 0; j < CRAG_PLANES; j++) {
                const crag_plane_t* plane = &b.planes[j];
                const float rest = plane->dist - vm_dot(p, plane->normal), ny = plane->normal.y;
                if (ny > 1e-4f) {
                    hi = fminf(hi, rest / ny);
                } else if (ny < -1e-4f) {
                    lo = fmaxf(lo, rest / ny);
                } else if (rest < 0.0f) {
                    hi = -1e6f;
                }
            }
            if (lo < hi && b.center.y + hi <= max_y) {
                res = fmaxf(res, b.center.y + hi);
            }
        }
    }
    return res;
}

bool crags_push(vec3_t* pos, float radius) {
    bool res = false;
    const int tile = tile_index(pos->z) * TILES + tile_index(pos->x);
    for (int i = state.first[tile]; i < state.first[tile + 1]; i++) {
        const crag_t* c = &state.crags[state.items[i]];
        if (!is_near(c, pos->x, pos->z)) {
            continue;
        }
        for (int k = 0; k < num_blocks(c); k++) {
            const block_t b = get_block(c, k);
            // knees and head, lower steps are for the feet
            for (int part = 0; part < 2; part++) {
                const vec3_t p = vm_sub(vec3(pos->x, pos->y + (part ? 1.6f : 0.7f), pos->z), b.center);
                float best = -1e6f;
                vec3_t normal = vec3(0.0f, 0.0f, 0.0f);
                bool outside = false;
                for (int j = 0; j < CRAG_PLANES; j++) {
                    const crag_plane_t* plane = &b.planes[j];
                    const float d = vm_dot(p, plane->normal) - plane->dist;
                    const float flat = sqrtf(fmaxf(1.0f - plane->normal.y * plane->normal.y, 0.0f));
                    if (d > radius) {
                        outside = true;
                    } else if (flat > 0.4f && (d - radius) / flat > best) {
                        best = (d - radius) / flat;
                        normal = vec3(plane->normal.x / flat, 0.0f, plane->normal.z / flat);
                    }
                }
                if (!outside && best > -1e5f && best < -0.001f) {
                    *pos = mad3(*pos, normal, -best);
                    res = true;
                }
            }
        }
    }
    return res;
}
