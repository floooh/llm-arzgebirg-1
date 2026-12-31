// LLM maintained
//
// Creates all large rocks, and answers questions about their shape for the collision. A group of rocks is a crag. There
// are two kinds of rock: gneiss, which is nearly everywhere, and the basalt of the Scheibenberg. What a single rock
// looks like is in procgen/rock.c.
//
// crags_init() creates them in this order:
//
// 1. add_cliff(): the columns of basalt at the Scheibenberg. They are the cells of a Voronoi diagram, see
//    make_column().
// 2. add_place(): the rocks which have a name today, at their real positions.
// 3. add_tile(): the map is divided into tiles of 32 m. Where the ground is steep, it's covered with walls of gneiss
//    which look like steps.
// 4. add_slabs(): in stony parts of the forest, flat slabs stick out of the ground.
// 5. init_lookup(): a list of the nearby crags for each tile, so that later questions only have to look at a few.
//
// The steep slopes are already in the elevation data. A wall of gneiss is a large block which is nearly completely
// inside of the mountain, only its front and a bit of its top are visible.
//
// Rocks are only where nothing else is, so everything else must be complete before. is_free() checks this.
//
// For the collision, a rock is made of convex blocks, and a block is the space between up to 10 planes. A position is
// inside if it's behind all planes. A column of basalt is one block, and a rock of gneiss has several.
//
#include <assert.h>
#include <stdlib.h>
#include "world/crags.h"
#include "world/impl/crags_internal.h"
#include "world/world.h"
#include "world/heightmap.h"
#include "world/ground.h"
#include "world/settlement.h"
#include "procgen/building.h"
#include "world/impl/builder.h"
#include "world/impl/coords.h"
#include "world/impl/landcover_internal.h"
#include "world/impl/settlement_internal.h"
#include "base/noise.h"
#include "base/rng.h"

#define MAX_CRAGS (8192)
#define MAX_GNEISS (24 * 1024)
#define MAX_BASALT (4096)
#define TILES (320)                 // in both directions, a crag for each one with steep slopes
#define TILE (WORLD_SIZE / TILES)
#define PARTS (7)                   // of a tile, in both directions
#define MAX_SLABS (4)               // of a group
#define MAX_SLAB_SLOPE (0.55f)      // steeper slopes have walls
#define BARE_LOWER (0.32f)          // rocks are also on slopes which aren't as steep, see bareness()
#define MAX_REACH (16.0f)           // of a wall or block, for is_free()
#define MAX_NEAR (4096)
#define FAR (10.0f)                 // the largest result of crags_distance()
// columns of basalt
#define COLUMN_SPACING (1.35f)      // between two columns
#define COLUMN_ROW (0.866f * COLUMN_SPACING)
#define FRONT_STEP (1.0f)           // between two points of the front
#define MAX_FRONT (400)
#define CLIFF_SECTION (20.0f)       // length of the cliff which is drawn at once
#define CLIFF_DEPTH (17.0f)         // from the front to where the columns disappear in the mountain
#define MAX_EDGES (12)
#define NUM_BROKEN (1100)           // broken columns

// a point of the front of the cliff, there's one for each meter
typedef struct {
    vec2_t pos, out;                // 'out' points away from the mountain
    float top;                      // height of the cliff's edge
} front_t;

// a place for a column of basalt
typedef struct {
    vec2_t pos;
    float top, bottom;
    int section;                    // -1: no column
} cell_t;

static struct {
    crag_t crags[MAX_CRAGS];
    int num_crags;
    rock_gneiss_t gneiss[MAX_GNEISS];
    int num_gneiss;
    rock_basalt_t basalt[MAX_BASALT];
    int num_basalt;
    int first[TILES * TILES + 1];   // into 'items'
    int* items;                     // crags which matter for positions in a tile
    // only used while the cliff of basalt is created
    struct {
        front_t front[MAX_FRONT];
        int num_front;
        cell_t* cells;              // a grid, also around the cliff
        int nx, nz;
        vec2_t origin;
    } cliff;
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

// The rim of the mountain in the northwest. The famous part is a bit further in the east, already behind the border of
// the map, see docs/spec/places.md
static const utm_t rim[] = {
    { 352795, 5600566 }, { 352836, 5600625 }, { 352863, 5600655 }, { 352891, 5600681 }, { 352918, 5600699 },
    { 352945, 5600720 }, { 352973, 5600753 }, { 353000, 5600770 }, { 353041, 5600774 }, { 353085, 5600768 },
};

// The castle of Schwarzenberg stands on a rock, which was not only visible where it's very steep.
static const struct {
    utm_t pos;
    float radius;
} bare[] = {
    { { 343215, 5600708 }, 75.0f },
};

// Makes a crag from all rocks which were added since 'first' and 'first_basalt', and calculates the sphere around them.
// Does nothing if there are none, and removes them again if the list is full.
static void add_crag(const char* name, bool is_low, int first, int first_basalt) {
    if ((state.num_gneiss == first && state.num_basalt == first_basalt) || state.num_crags == MAX_CRAGS) {
        state.num_gneiss = first;
        state.num_basalt = first_basalt;
        return;
    }
    vec3_t lo = vec3(1e6f, 1e6f, 1e6f), hi = vec3(-1e6f, -1e6f, -1e6f);
    for (int i = first; i < state.num_gneiss; i++) {
        const rock_gneiss_t* b = &state.gneiss[i];
        const float r = 1.2f * vm_length(b->size);
        lo = vm_min(lo, vm_sub(b->center, vec3(r, r, r)));
        hi = vm_max(hi, vm_add(b->center, vec3(r, r, r)));
    }
    for (int i = first_basalt; i < state.num_basalt; i++) {
        const rock_basalt_t* c = &state.basalt[i];
        for (int k = 0; k < c->num_sides; k++) {
            lo = vm_min(lo, vm_min(c->top[k], c->bottom[k]));
            hi = vm_max(hi, vm_max(c->top[k], c->bottom[k]));
        }
    }
    state.crags[state.num_crags++] = (crag_t){
        .name = name, .is_low = is_low, .first_gneiss = first, .num_gneiss = state.num_gneiss - first,
        .first_basalt = first_basalt, .num_basalt = state.num_basalt - first_basalt,
        .center = vm_lerp(lo, hi, 0.5f), .radius = 0.5f * vm_distance(lo, hi),
    };
}

//=== basalt ===================================================================
// The Scheibenberg: the rest of a lava flow. When the lava cooled down it split into columns with 5 to 7 sides, the
// "Orgelpfeifen" (organ pipes).

// 1 on the mountain, 0 where the rock is gneiss. The numbers are also in rock.glsl
static float basalt_area(float x, float z) {
    const float dx = x - 5075.0f, dz = z + 400.0f;
    return smooth(330.0f, 290.0f, sqrtf(dx * dx + dz * dz));
}

// A position on the map with a height.
static vec3_t point(vec2_t p, float y) {
    return vec3(p.x, y, p.y);
}

// How much lower the ground is in front of the cliff than behind it, if the front is moved by 't'.
static float front_drop(vec2_t p, vec2_t out, float t) {
    return ground_height(p.x + out.x * (t - 8.0f), p.y + out.y * (t - 8.0f)) -
           ground_height(p.x + out.x * (t + 3.0f), p.y + out.y * (t + 3.0f));
}

// Calculates the front of the cliff from the line in rim[]. The line is smoothed and gets a point for each meter. Each
// point is moved to the steepest part of the slope, but not much further than its neighbours. The height of the cliff
// is the one of the meadow behind it.
static void init_front(void) {
    static float shift[MAX_FRONT], top[MAX_FRONT];
    vec2_t line[16];
    const int num = line_from_utm(&(utm_line_t){ rim, COUNTOF(rim) }, line, COUNTOF(line));
    const float length = line_length(line, num);
    state.cliff.num_front = clampi((int)(length / FRONT_STEP), 2, MAX_FRONT);
    for (int i = 0; i < state.cliff.num_front; i++) {
        // without the corners of the line
        vec2_t pos = vec2(0.0f, 0.0f), dir = vec2(0.0f, 0.0f);
        for (int k = -6; k <= 6; k++) {
            vec2_t d;
            pos = vm_add(pos, line_at(line, num, vm_clamp((float)i * FRONT_STEP + 2.0f * (float)k, 0.0f, length), &d));
            dir = vm_add(dir, d);
        }
        const vec2_t d = vm_normalize(dir);
        front_t* f = &state.cliff.front[i];
        *f = (front_t){ .pos = vm_div(pos, 13.0f), .out = vec2(d.y, -d.x) };
        // the cliff is where the slope is steepest
        float best = -1.0f;
        for (float t = -8.0f; t <= 8.0f; t += 0.5f) {
            const float drop = front_drop(f->pos, f->out, t) - 0.05f * fabsf(t);
            if (drop > best) {
                best = drop;
                shift[i] = t;
            }
        }
    }
    for (int i = 0; i < state.cliff.num_front; i++) {
        float t = 0.0f;
        for (int k = -9; k <= 9; k++) {
            t += shift[clampi(i + k, 0, state.cliff.num_front - 1)] / 19.0f;
        }
        front_t* f = &state.cliff.front[i];
        f->pos = vm_add(f->pos, vm_mul(f->out, t + 1.4f * noise2((float)i * 0.045f, 0.5f, 811)));
        top[i] = ground_height(f->pos.x - 12.0f * f->out.x, f->pos.y - 12.0f * f->out.y);
    }
    for (int i = 0; i < state.cliff.num_front; i++) {
        float h = 0.0f;
        for (int k = -8; k <= 8; k++) {
            h += top[clampi(i + k, 0, state.cliff.num_front - 1)] / 17.0f;
        }
        state.cliff.front[i].top = h;
    }
}

// Creates one place for a column. The places are a grid of triangles, moved a bit by random numbers. If the place is
// behind the front of the cliff, it has a column, and this calculates its height: some are broken, and the ones at the
// back disappear in the meadow. Otherwise .section is -1.
static cell_t make_cell(int ix, int iz) {
    const uint32_t h = hash3(ix, iz, 812);
    const float jx = hash_float(h) - 0.5f, jz = hash_float(hash_u32(h)) - 0.5f;
    cell_t res = {
        .pos = vec2(
            state.cliff.origin.x + ((float)ix + (iz & 1 ? 0.5f : 0.0f) + 0.42f * jx) * COLUMN_SPACING,
            state.cliff.origin.y + (float)iz * COLUMN_ROW + 0.42f * jz * COLUMN_SPACING
        ),
        .section = -1,
    };
    int best = 0;
    float dist = 1e6f;
    for (int i = 0; i < state.cliff.num_front; i++) {
        const float d = vm_distance(state.cliff.front[i].pos, res.pos);
        if (d < dist) {
            dist = d;
            best = i;
        }
    }
    if (best == 0 || best == state.cliff.num_front - 1 || dist > CLIFF_DEPTH) {
        return res;
    }
    const front_t* f = &state.cliff.front[best];
    const float s = (float)best * FRONT_STEP, ground = ground_height(res.pos.x, res.pos.y);
    // some columns stand in front of the others, and there are gaps where columns have fallen down
    const float behind = vm_dot(vm_sub(f->pos, res.pos), f->out) + 1.3f * noise2(s * 0.11f, 0.5f, 813);
    if (behind < 0.0f) {
        return res;
    }
    const float edge = f->top - 1.5f + 0.6f * noise2(s * 0.07f, 0.5f, 814), n = hash_float(hash_u32(h + 1));
    // at the back they disappear below the meadow
    const float rest = edge + 0.05f * behind + 0.55f * (n - 0.5f) - ground;
    res.top = ground + rest * smooth(0.2f, 2.2f, rest);
    const float broken = noise2(res.pos.x * 0.13f, res.pos.y * 0.13f, 815) + 0.5f * (n - 0.5f);
    if (behind < 2.4f && broken > 0.18f + 0.1f * behind) {
        // only the lower part is left
        res.top = mix(ground, res.top, 0.12f + 0.6f * hash_float(hash_u32(h + 2)));
    }
    if (res.top > ground + 0.05f) {
        res.bottom = ground - 2.0f;
        res.section = (int)(s / CLIFF_SECTION);
    }
    return res;
}

// A place of the grid, or an empty one outside of it.
static const cell_t* cell_at(int ix, int iz) {
    static const cell_t empty = { .section = -1 };
    const int nx = state.cliff.nx, nz = state.cliff.nz;
    return ix < 0 || iz < 0 || ix >= nx || iz >= nz ? &empty : &state.cliff.cells[iz * nx + ix];
}

// Creates the shape of a column. The cracks start halfway between the points where the lava became solid first, this
// makes a Voronoi cell: it starts as a square, and each neighbour cuts off the part which is closer to its own center.
// The sides also remember how much of them is hidden by the neighbour. Returns false at the border of the grid.
static bool make_column(int ix, int iz, rock_basalt_t* res) {
    const cell_t* c = cell_at(ix, iz);
    vec2_t p[MAX_EDGES] = {
        vec2(COLUMN_SPACING, COLUMN_SPACING), vec2(COLUMN_SPACING, -COLUMN_SPACING),
        vec2(-COLUMN_SPACING, -COLUMN_SPACING), vec2(-COLUMN_SPACING, COLUMN_SPACING),
    };
    float above[MAX_EDGES] = { 0 };     // the next column hides the side up to this height
    int num = 4;
    for (int k = 0; k < 25; k++) {
        const int nx = ix + k % 5 - 2, nz = iz + k / 5 - 2;
        if (nx == ix && nz == iz) {
            continue;
        }
        // cells without a column have a position, too
        const cell_t* next = cell_at(nx, nz);
        if (next->pos.x == 0.0f) {
            return false;
        }
        const vec2_t d = vm_sub(next->pos, c->pos);
        const float limit = 0.5f * vm_dot(d, d), height = next->section < 0 ? -1e6f : next->top;
        vec2_t q[MAX_EDGES];
        float above_q[MAX_EDGES];
        int n = 0;
        for (int i = 0; i < num && n < MAX_EDGES - 1; i++) {
            const vec2_t a = p[i], b = p[(i + 1) % num];
            const float da = vm_dot(a, d) - limit, db = vm_dot(b, d) - limit;
            if (da <= 0.0f) {
                q[n] = a;
                above_q[n++] = above[i];
            }
            if ((da <= 0.0f) != (db <= 0.0f)) {
                q[n] = vm_lerp(a, b, da / (da - db));
                above_q[n++] = da <= 0.0f ? height : above[i];
            }
        }
        num = n;
        for (int i = 0; i < num; i++) {
            p[i] = q[i];
            above[i] = above_q[i];
        }
    }
    // sides which are too small to be visible
    for (int i = 0; i < num && num > 3; i++) {
        if (vm_distance(p[i], p[(i + 1) % num]) < 0.06f || num > ROCK_SIDES) {
            for (int k = i; k < num - 1; k++) {
                p[k] = p[k + 1];
                above[k] = above[k + 1];
            }
            num--;
            i--;
        }
    }
    const uint32_t h = hash3(ix, iz, 816);
    const vec2_t tilt = vec2(0.16f * (hash_float(h) - 0.5f), 0.16f * (hash_float(hash_u32(h)) - 0.5f));
    *res = (rock_basalt_t){ .num_sides = num, .shade = 0.1f + 0.9f * hash_float(hash_u32(h + 1)) };
    for (int i = 0; i < num; i++) {
        const vec2_t q = vm_add(c->pos, p[i]);
        // they aren't exactly vertical, but next to each other they have the same direction
        const float lx = noise2(q.x * 0.02f, q.y * 0.02f, 817), lz = noise2(q.x * 0.02f, q.y * 0.02f, 818);
        const vec2_t lean = vec2(0.10f * lx, 0.10f * lz);
        const float height = c->top - c->bottom;
        res->top[i] = point(q, c->top + vm_dot(p[i], tilt));
        res->bottom[i] = point(vm_add(q, vm_mul(lean, height)), c->bottom);
        res->hidden[i] = sat((above[i] - 0.1f - c->bottom) / height);
        const bool before = above[(i + num - 1) % num] < c->top - 1.0f, after = above[i] < c->top - 1.0f;
        res->open[i] = 0.5f * ((before ? 1.0f : 0.0f) + (after ? 1.0f : 0.0f));
    }
    rock_init_basalt(res);
    return true;
}

// Adds the broken columns which lie on the slope below one section of the cliff. Most of them are close to it. Returns
// their number.
static int add_broken(rock_basalt_t* columns, int max, int section) {
    int num = 0;
    const int first = (int)((float)section * CLIFF_SECTION / FRONT_STEP), count = (int)(CLIFF_SECTION / FRONT_STEP);
    if (first >= state.cliff.num_front) {
        return 0;
    }
    const int part = (int)((float)NUM_BROKEN * CLIFF_SECTION / ((float)state.cliff.num_front * FRONT_STEP));
    for (int i = 0; i < part && num < max; i++) {
        const uint32_t h = hash3(section, i, 819);
        const front_t* f = &state.cliff.front[clampi(first + (int)(h % (uint32_t)count), 0, state.cliff.num_front - 1)];
        const float r = hash_float(hash_u32(h)), side = 6.0f * (hash_float(hash_u32(h + 1)) - 0.5f);
        const float down = 0.6f + 34.0f * r * r * r, size = 0.22f + 1.5f * powf(hash_float(hash_u32(h + 2)), 4.0f);
        const vec2_t p = mad2(mad2(f->pos, f->out, down), vec2(-f->out.y, f->out.x), side);
        const ground_info_t g = ground_info(p.x, p.y);
        // they collect in heaps, and further down there are only a few
        const bool heap = noise2(p.x * 0.09f, p.y * 0.09f, 820) > 0.02f * down - 0.25f;
        if (heap && g.road > 1.5f && g.stream > 1.0f) {
            columns[num++] = rock_broken_basalt(point(p, g.height), size, h);
        }
    }
    return num;
}

// The cliff, and broken columns below it. Each section is a separate crag.
static void add_cliff(void) {
    init_front();
    vec2_t lo = state.cliff.front[0].pos, hi = lo;
    for (int i = 1; i < state.cliff.num_front; i++) {
        lo = vm_min(lo, state.cliff.front[i].pos);
        hi = vm_max(hi, state.cliff.front[i].pos);
    }
    state.cliff.origin = vec2(lo.x - CLIFF_DEPTH - 4.0f, lo.y - CLIFF_DEPTH - 4.0f);
    const int nx = (int)((hi.x - lo.x + 2.0f * CLIFF_DEPTH + 8.0f) / COLUMN_SPACING);
    const int nz = (int)((hi.y - lo.y + 2.0f * CLIFF_DEPTH + 8.0f) / COLUMN_ROW);
    state.cliff.nx = nx;
    state.cliff.nz = nz;
    state.cliff.cells = malloc((size_t)(nx * nz) * sizeof(cell_t));
    for (int i = 0; i < nx * nz; i++) {
        state.cliff.cells[i] = make_cell(i % nx, i / nx);
    }
    const int num_sections = (int)((float)state.cliff.num_front * FRONT_STEP / CLIFF_SECTION) + 1;
    for (int section = 0; section < num_sections; section++) {
        const int first = state.num_basalt;
        for (int i = 0; i < nx * nz && state.num_basalt < MAX_BASALT; i++) {
            const bool found = state.cliff.cells[i].section == section;
            if (found && make_column(i % nx, i / nx, &state.basalt[state.num_basalt])) {
                state.num_basalt++;
            }
        }
        state.num_basalt += add_broken(&state.basalt[state.num_basalt], MAX_BASALT - state.num_basalt, section);
        add_crag("Orgelpfeifen", false, state.num_gneiss, first);
    }
    free(state.cliff.cells);
    state.cliff.cells = 0;
}

//=== places ===================================================================
// Row or column of the tiles for a coordinate.
static int tile_index(float v) {
    return clampi((int)((v + WORLD_HALF) / TILE), 0, TILES - 1);
}

typedef struct { int items[MAX_NEAR], num; } near_t;

// Returns the buildings close to the tile of a position. There are many questions for each tile, and more than 10000
// buildings, so it keeps the result for the last tile.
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
        const placed_building_t* placed = settlement_building(i);
        const float far = 0.5f * TILE + MAX_REACH + 1.0f + placed->building.w + placed->building.d;
        if (fabsf(cx - placed->pos.x) < far && fabsf(cz - placed->pos.z) < far) {
            assert(near.num < MAX_NEAR);
            near.items[near.num++] = i;
        }
    }
    return &near;
}

// If there's space for a rock with this radius. Roads, streams and houses have been there first.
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
        const placed_building_t* placed = settlement_building(near->items[i]);
        const building_t* b = &placed->building;
        const float far = radius + b->w + b->d;
        if (fabsf(x - placed->pos.x) > far || fabsf(z - placed->pos.z) > far) {
            continue;
        }
        // rocks can touch a wall, but not a house
        const float margin = b->type == BUILDING_WALL ? -0.5f : 1.0f;
        const vec2_t p = placed_to_local(placed, x, z);
        const float px = fmaxf(fabsf(p.x) - 0.5f * b->w, 0.0f);
        const float pz = fmaxf(fabsf(p.y) - 0.5f * b->d, 0.0f);
        if (px * px + pz * pz < (radius + margin) * (radius + margin)) {
            return false;
        }
    }
    return true;
}

// Direction in which the ground goes down, its length is the slope. 'step' is the distance of the samples.
static vec2_t downhill(float x, float z, float step) {
    return vec2(
        (ground_height(x - step, z) - ground_height(x + step, z)) / (2.0f * step),
        (ground_height(x, z - step) - ground_height(x, z + step)) / (2.0f * step)
    );
}

// Adds a rock of gneiss to the list, with its planes.
static void add_gneiss(const rock_gneiss_t* body, rng_t* rng) {
    assert(state.num_gneiss < MAX_GNEISS);
    rock_gneiss_t* b = &state.gneiss[state.num_gneiss++];
    *b = *body;
    rock_init_gneiss(b, rng);
}

// Adds a wall, a large block in the slope which looks downhill. Its top is higher than the ground behind it by 'rise',
// and 'width' is half of its size. Returns false if there's no space.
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
    add_gneiss(&(rock_gneiss_t){
        .center = vec3(x, 0.5f * (top + bottom), z),
        .u = u, .n = vec3(0.0f, 1.0f, 0.0f), .v = v, .size = vec3(depth, 0.5f * (top - bottom), width),
    }, rng);
    return true;
}

// Adds a loose block which has fallen down. It lies on the ground in a random direction.
static void add_loose(rng_t* rng, float x, float z, float size) {
    if (!is_free(x, z, 1.5f * size)) {
        return;
    }
    const vec3_t n = vm_normalize(vm_add(vec3(0.0f, 1.0f, 0.0f), rng_vec3(rng, 0.5f)));
    const vec3_t u = vm_normalize(vm_cross(n, rng_vec3(rng, 1.0f)));
    add_gneiss(&(rock_gneiss_t){
        .center = vec3(x, ground_height(x, z) + 0.15f * size, z),
        .u = u, .n = n, .v = vm_cross(u, n),
        .size = vec3(size * rng_range(rng, 0.8f, 1.4f), 0.6f * size, size),
    }, rng);
}

// Adds a rock with a name: several walls side by side along the slope, with the highest one in the middle, and some
// loose blocks below them.
static void add_place(const char* name, float x, float z, float rise, float width, int num) {
    const int first = state.num_gneiss;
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
    for (int i = 0; i < num + 1 && state.num_gneiss > first; i++) {
        const float along = (float)num * width * rng_range(&rng, -0.7f, 0.7f);
        const float down = width * rng_range(&rng, 1.5f, 3.5f), s = rng_float(&rng);
        add_loose(&rng, x + dir.x * down - dir.y * along, z + dir.y * down + dir.x * along, 0.5f + 1.5f * s * s);
    }
    add_crag(name, false, first, state.num_basalt);
}

// 1 at places where also less steep slopes are rock, 0 everywhere else, see bare[].
static float bareness(float x, float z) {
    float res = 0.0f;
    for (int i = 0; i < COUNTOF(bare); i++) {
        const float dist = vm_distance(coords_from_utm(bare[i].pos), vec2(x, z));
        res = fmaxf(res, smooth(bare[i].radius, 0.6f * bare[i].radius, dist));
    }
    return res;
}

// Covers the steep slopes in a tile with rock: many walls next to each other, like steps. It checks 7x7 positions. At
// the Scheibenberg, there are broken columns instead.
static void add_tile(int tx, int tz) {
    const int first = state.num_gneiss, first_basalt = state.num_basalt;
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
            if (size > 0.45f && state.num_basalt < MAX_BASALT && is_free(x, z, 1.0f)) {
                state.basalt[state.num_basalt++] = rock_broken_basalt(
                    vec3(x, ground_height(x, z), z), 0.4f + 0.9f * size * size, rng.state
                );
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
    add_crag(0, false, first, first_basalt);
}

// Where the bedrock is close to the surface: some stretches of the forest, most of all their knolls and slopes.
static float stoniness(float x, float z) {
    const float r = 35.0f, height = heightmap_sample(x, z);
    float around = 0.0f;
    for (int i = 0; i < 4; i++) {
        const float a = step_angle(i, 4);
        around += 0.25f * heightmap_sample(x + r * cosf(a), z + r * sinf(a));
    }
    const float knoll = vm_clamp(0.12f * (height - around), -0.3f, 0.4f);
    return noise2(x * 0.005f, z * 0.005f, 79) + 0.4f * noise2(x * 0.02f, z * 0.02f, 80) + knoll +
           0.5f * landcover_slope(x, z);
}

// Adds at most one group of flat slabs to a tile, parts of the bedrock which stick out of the forest floor, with some
// loose blocks. Farmers didn't clear such land, so there are none in the fields and meadows.
static void add_slabs(int tx, int tz) {
    rng_t rng = rng_init(hash3(tx, tz, 81));
    const float x = ((float)tx + rng_float(&rng)) * TILE - WORLD_HALF;
    const float z = ((float)tz + rng_float(&rng)) * TILE - WORLD_HALF;
    if (rng_float(&rng) > smooth(0.50f, 1.10f, stoniness(x, z)) || basalt_area(x, z) > 0.0f) {
        return;
    }
    const int first = state.num_gneiss;
    // the layers have the same direction everywhere, and the slabs break along them
    const vec3_t layers = rock_layers();
    const vec2_t dip = vm_normalize(vec2(layers.x, layers.z));
    const int num = 1 + rng_int(&rng, MAX_SLABS);
    for (int i = 0; i < num; i++) {
        // the first one is the largest, the others are next to it
        const float width = i == 0 ? rng_range(&rng, 2.0f, 4.2f) : rng_range(&rng, 1.0f, 2.6f);
        const float depth = width * rng_range(&rng, 0.55f, 0.9f);
        const float along = i == 0 ? 0.0f : rng_range(&rng, -8.0f, 8.0f);
        const float down = i == 0 ? 0.0f : rng_range(&rng, -5.0f, 5.0f);
        const float turn = rng_range(&rng, -0.3f, 0.3f), c = cosf(turn), s = sinf(turn);
        const float px = x + dip.x * down - dip.y * along, pz = z + dip.y * down + dip.x * along;
        const float out = rng_range(&rng, 0.25f, 0.75f) * (i == 0 ? 1.4f : 1.0f);
        const bool is_forest = landcover_forest(px, pz) > 0.5f && landcover_slope(px, pz) < MAX_SLAB_SLOPE;
        if (!is_forest || settlement_mining(px, pz) < 1.3f || !is_free(px, pz, width)) {
            continue;
        }
        const vec3_t u = vec3(dip.x * c - dip.y * s, 0.0f, dip.x * s + dip.y * c);
        const float height = 1.3f;
        add_gneiss(&(rock_gneiss_t){
            .center = vec3(px, ground_height(px, pz) + out - 0.95f * height, pz),
            .u = u, .n = vec3(0.0f, 1.0f, 0.0f), .v = vec3(-u.z, 0.0f, u.x), .size = vec3(depth, height, width),
        }, &rng);
    }
    for (int i = 0; i < num && state.num_gneiss > first; i++) {
        const float a = rng_range(&rng, 0.0f, 2.0f * VECMATH_PI), r = rng_range(&rng, 3.0f, 9.0f);
        const float px = x + r * cosf(a), pz = z + r * sinf(a), size = rng_range(&rng, 0.35f, 0.9f);
        if (landcover_forest(px, pz) > 0.5f) {
            add_loose(&rng, px, pz, size);
        }
    }
    add_crag(0, true, first, state.num_basalt);
}

// Creates the lists of crags for all tiles. A crag is in each tile which is at most FAR away from it, so a question
// only has to look at the list of one tile.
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

// Creates all rocks, see the start of this file.
void crags_init(void) {
    add_cliff();
    for (int i = 0; i < COUNTOF(places); i++) {
        const vec2_t p = coords_from_utm(places[i].pos);
        add_place(places[i].name, p.x, p.y, places[i].rise, places[i].width, places[i].num);
    }
    for (int z = 0; z < TILES; z++) {
        for (int x = 0; x < TILES; x++) {
            add_tile(x, z);
            add_slabs(x, z);
        }
    }
    init_lookup();
}

// Number of crags.
int crags_num(void) {
    return state.num_crags;
}

// One of the crags.
const crag_t* crags_get(int index) {
    return &state.crags[index];
}

// One of the rocks of gneiss, the index comes from a crag.
const rock_gneiss_t* crags_gneiss(int index) {
    return &state.gneiss[index];
}

// One of the columns of basalt, the index comes from a crag.
const rock_basalt_t* crags_basalt(int index) {
    return &state.basalt[index];
}

//=== collision ================================================================
// Bodies are made of several blocks, a column is a single one.
typedef struct { vec3_t center; const rock_plane_t* planes; } block_t;

// Number of convex blocks in a crag.
static int num_blocks(const crag_t* c) {
    return ROCK_BLOCKS * c->num_gneiss + c->num_basalt;
}

// One of the blocks of a crag: first the ones of all rocks of gneiss, then the columns.
static block_t get_block(const crag_t* c, int k) {
    if (k < ROCK_BLOCKS * c->num_gneiss) {
        const rock_gneiss_t* b = &state.gneiss[c->first_gneiss + k / ROCK_BLOCKS];
        return (block_t){ b->center, b->planes[k % ROCK_BLOCKS] };
    }
    const rock_basalt_t* column = &state.basalt[c->first_basalt + k - ROCK_BLOCKS * c->num_gneiss];
    return (block_t){ column->center, column->planes };
}

// Distance to the plane which is furthest away, negative inside of the block. Next to an edge or corner, the real
// distance is larger.
static float block_distance(const block_t* b, vec3_t p) {
    float res = -1e6f;
    for (int i = 0; i < ROCK_PLANES; i++) {
        const rock_plane_t* plane = &b->planes[i];
        res = fmaxf(res, vm_dot(p, plane->normal) - plane->dist);
    }
    return res;
}

// Distance to the next rock, see crags.h for how exact it is.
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

// If a position is above or below the sphere around a crag.
static bool is_near(const crag_t* c, float x, float z) {
    const float dx = x - c->center.x, dz = z - c->center.z, r = c->radius + 1.0f;
    return dx * dx + dz * dz < r * r;
}

// Finds the height of the rock at a position: a vertical line goes through all blocks nearby, and the highest point
// where it leaves one of them is the result. Blocks which end above 'max_y' don't count.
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
            for (int j = 0; j < ROCK_PLANES; j++) {
                const rock_plane_t* plane = &b.planes[j];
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

// Moves a person out of the rocks. For each block which is too close, it looks for the side with the shortest way out,
// and moves the person there. This is always horizontal, so flat sides like the top don't count.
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
                for (int j = 0; j < ROCK_PLANES; j++) {
                    const rock_plane_t* plane = &b.planes[j];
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
