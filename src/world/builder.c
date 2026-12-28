// LLM maintained
#include "world/builder.h"
#include "world/ground.h"
#include "base/noise.h"
#include "base/rng.h"

#define MAX_BUILDINGS (20000)
#define GRID (160)
#define GRID_CELL (WORLD_SIZE / GRID)
#define MAX_REACH (24.0f)           // from the middle of a building to a corner
#define MAX_TREES (8000)
#define MAX_GARDENS (120)

typedef struct { vec2_t pos; float yaw, hw, hd; } rect_t;

static struct {
    building_t buildings[MAX_BUILDINGS];
    int num_buildings;
    int first[GRID * GRID], next[MAX_BUILDINGS];    // buildings in each cell, index + 1
    int num_solid;              // without the parts of the current fence, they touch each other
    bool in_chain;
    village_tree_t trees[MAX_TREES];
    int num_trees;
    rect_t gardens[MAX_GARDENS];
    int num_gardens;
    rng_t rng;
} state;

void builder_begin(uint32_t seed) {
    state.rng = rng_init(seed);
}

float builder_rnd(float lo, float hi) {
    return rng_range(&state.rng, lo, hi);
}

static uint32_t next_seed(void) {
    rng_float(&state.rng);
    return state.rng.state;
}

static vec2_t rect_corner(const rect_t* r, int i) {
    const float x = (i & 1) ? r->hw : -r->hw, z = (i & 2) ? r->hd : -r->hd;
    const float c = cosf(r->yaw), s = sinf(r->yaw);
    return vec2(r->pos.x + x * c + z * s, r->pos.y - x * s + z * c);
}

static bool separated(const rect_t* a, const rect_t* b) {
    const float c = cosf(a->yaw), s = sinf(a->yaw);
    float lo_x = 1e6f, hi_x = -1e6f, lo_z = 1e6f, hi_z = -1e6f;
    for (int i = 0; i < 4; i++) {
        const vec2_t d = vm_sub(rect_corner(b, i), a->pos);
        const float x = d.x * c - d.y * s, z = d.x * s + d.y * c;
        lo_x = fminf(lo_x, x);
        hi_x = fmaxf(hi_x, x);
        lo_z = fminf(lo_z, z);
        hi_z = fmaxf(hi_z, z);
    }
    return lo_x > a->hw || hi_x < -a->hw || lo_z > a->hd || hi_z < -a->hd;
}

static int grid_coord(float x) {
    return clampi((int)((x + WORLD_HALF) / GRID_CELL), 0, GRID - 1);
}

// calls 'func' for all buildings close to 'pos' until it returns false
static bool for_each_near(vec2_t pos, float dist, bool (*func)(const building_t* b, const void* arg), const void* arg) {
    const float r = dist + MAX_REACH;
    const int x0 = grid_coord(pos.x - r), x1 = grid_coord(pos.x + r);
    for (int z = grid_coord(pos.y - r); z <= grid_coord(pos.y + r); z++) {
        for (int x = x0; x <= x1; x++) {
            for (int i = state.first[z * GRID + x]; i > 0; i = state.next[i - 1]) {
                if (i <= state.num_solid && !func(&state.buildings[i - 1], arg)) {
                    return false;
                }
            }
        }
    }
    return true;
}

static bool is_beside(const building_t* b, const void* arg) {
    const rect_t* r = arg;
    const vec2_t p = vec2(b->pos.x, b->pos.z);
    const float reach = r->hw + r->hd + 0.5f * (b->w + b->d);
    if (vm_distancesq(p, r->pos) > reach * reach) {
        return true;
    }
    const rect_t other = { .pos = p, .yaw = b->yaw, .hw = 0.5f * b->w, .hd = 0.5f * b->d };
    return separated(r, &other) || separated(&other, r);
}

static bool is_free(const rect_t* r) {
    return for_each_near(r->pos, r->hw + r->hd, is_beside, r);
}

// A creek is narrow enough for the space between the corners and the middle of a house.
static bool is_dry(const rect_t* r, float dist) {
    const float step = 3.0f, c = cosf(r->yaw), s = sinf(r->yaw);
    const int nx = (int)ceilf(2.0f * r->hw / step) + 1, ny = (int)ceilf(2.0f * r->hd / step) + 1;
    for (int i = 0; i < nx * ny; i++) {
        const float u = mix(-r->hw, r->hw, step01(i % nx, nx)), v = mix(-r->hd, r->hd, step01(i / nx, ny));
        if (ground_info(r->pos.x + c * u + s * v, r->pos.y - s * u + c * v).stream < dist) {
            return false;
        }
    }
    return true;
}

building_t* builder_add(const site_t* site) {
    const building_t* b = &site->b;
    const vec2_t pos = vec2(b->pos.x, b->pos.z);
    if (state.num_buildings == MAX_BUILDINGS || fabsf(pos.x) > WORLD_HALF - 60.0f ||
        fabsf(pos.y) > WORLD_HALF - 60.0f) {
        return 0;
    }
    const rect_t rect = {
        .pos = pos, .yaw = b->yaw, .hw = 0.5f * b->w + site->margin, .hd = 0.5f * b->d + site->margin
    };
    if (!site->force && !is_free(&rect)) {
        return 0;
    }
    float lo = 1e6f, hi = -1e6f, sum = 0.0f;
    for (int i = 0; i < 9; i++) {
        const vec2_t c = rect_corner(&rect, i & 3);
        const vec2_t e = rect_corner(&rect, (i + 1) & 3);
        const vec2_t p = i < 4 ? c : (i < 8 ? vm_lerp(c, e, 0.5f) : pos);
        const ground_info_t g = ground_info(p.x, p.y);
        if (!site->force && (g.road < site->road || g.stream < site->stream)) {
            return 0;
        }
        lo = fminf(lo, g.height);
        hi = fmaxf(hi, g.height);
        sum += g.height;
    }
    if (!site->force && (hi - lo > site->max_slope || !is_dry(&rect, site->stream))) {
        return 0;
    }
    building_t* res = &state.buildings[state.num_buildings++];
    int* cell = &state.first[grid_coord(pos.y) * GRID + grid_coord(pos.x)];
    state.next[state.num_buildings - 1] = *cell;
    *cell = state.num_buildings;
    state.num_solid = state.in_chain ? state.num_solid : state.num_buildings;
    *res = *b;
    res->pos.y = sum / 9.0f;
    res->seed = next_seed();
    if (site->no_pad) {
        res->pos.y = ground_height(pos.x, pos.y);
        return res;
    }
    // the long side is the center line
    const bool wide = b->w >= b->d;
    const float half = 0.5f * (wide ? b->w : b->d), c = cosf(b->yaw), s = sinf(b->yaw);
    const vec2_t dir = wide ? vec2(c * half, -s * half) : vec2(s * half, c * half);
    ground_add(&(ground_feature_t){
        .type = GROUND_PAD,
        .a = vm_sub(pos, dir),
        .b = vm_add(pos, dir),
        .ha = res->pos.y,
        .hb = res->pos.y,
        .radius = 0.5f * (wide ? b->d : b->w) + 0.6f,
        .falloff = 5.0f,
    });
    return res;
}

void builder_named_tree(vec2_t pos, float scale, const char* name) {
    if (state.num_trees < MAX_TREES) {
        state.trees[state.num_trees++] = (village_tree_t){ .pos = pos, .scale = scale, .name = name };
    }
}

void builder_hops(vec2_t center, vec2_t dir, float width, float depth) {
    const float space = 1.7f;
    const vec2_t side = vec2(dir.y, -dir.x);
    const int nx = (int)(width / space) + 1, nz = (int)(depth / space) + 1;
    for (int i = 0; i < nx * nz && state.num_trees < MAX_TREES; i++) {
        const float x = ((float)(i % nx) - 0.5f * (float)(nx - 1)) * space + builder_rnd(-0.12f, 0.12f);
        const float z = ((float)(i / nx) - 0.5f * (float)(nz - 1)) * space + builder_rnd(-0.12f, 0.12f);
        if (builder_rnd(0.0f, 1.0f) > 0.05f) {
            state.trees[state.num_trees++] = (village_tree_t){
                .pos = offset(center, dir, z, side, x), .scale = builder_rnd(0.80f, 1.05f), .hop = true,
            };
        }
    }
}

static bool is_beside_tree(const building_t* b, const void* arg) {
    const village_tree_t* tree = arg;
    // the crown may touch a wall a bit
    const float radius = (tree->hop ? 0.6f : (tree->fruit ? 2.1f : 3.75f)) * tree->scale;
    const vec2_t d = vec2(tree->pos.x - b->pos.x, tree->pos.y - b->pos.z);
    const float c = cosf(b->yaw), s = sinf(b->yaw);
    const float x = fmaxf(fabsf(d.x * c - d.y * s) - 0.5f * b->w, 0.0f);
    const float z = fmaxf(fabsf(d.x * s + d.y * c) - 0.5f * b->d, 0.0f);
    // the crown is above fences and wells
    return building_height(b) <= 2.05f || x * x + z * z >= radius * radius;
}

bool builder_tree(vec2_t pos, float scale, bool fruit) {
    const ground_info_t g = ground_info(pos.x, pos.y);
    const village_tree_t tree = { .pos = pos, .scale = scale, .fruit = fruit };
    if (state.num_trees == MAX_TREES || g.road < 1.5f || g.pad < 1.8f || g.stream < 1.0f ||
        !for_each_near(pos, 5.0f, is_beside_tree, &tree)) {
        return false;
    }
    // the last ones are the ones nearby
    for (int i = state.num_trees - 1; i >= 0 && i > state.num_trees - 60; i--) {
        const float space = 2.4f * (scale + state.trees[i].scale);
        if (vm_distancesq(state.trees[i].pos, pos) < space * space) {
            return false;
        }
    }
    state.trees[state.num_trees++] = tree;
    return true;
}

void builder_finish(void) {
    int num = 0;
    for (int i = 0; i < state.num_trees; i++) {
        const village_tree_t* tree = &state.trees[i];
        if (tree->name || for_each_near(tree->pos, 5.0f, is_beside_tree, tree)) {
            state.trees[num++] = *tree;
        }
    }
    state.num_trees = num;
}

void builder_prop(building_type_t type, vec2_t pos, float yaw, float w, float d, float h) {
    builder_add(&(site_t){
        .b = { .type = type, .pos = flat(pos), .yaw = yaw, .w = w, .d = d, .h = h },
        .margin = 0.3f, .road = 0.4f, .stream = 1.0f, .max_slope = 1.5f, .no_pad = true,
    });
}

static void wall_segment(vec2_t a, vec2_t b, const wall_t* wall) {
    const vec2_t dir = vm_normalize(vm_sub(b, a));
    // the thin wall around a church is nearly a circle, with more its ends would stick out
    const float overlap = wall->thickness < 1.0f ? 0.11f : 0.3f;
    building_t* w = builder_add(&(site_t){
        .b = {
            .type = BUILDING_WALL, .style = wall->style, .pos = flat(vm_lerp(a, b, 0.5f)),
            .yaw = yaw_from_dir(vec2(-dir.y, dir.x)),
            .w = vm_distance(a, b) + overlap, .d = wall->thickness, .h = wall->height,
        },
        .no_pad = true, .force = true,
    });
    if (w) {
        const float ha = ground_height(a.x, a.y), hb = ground_height(b.x, b.y);
        w->pos.y = 0.5f * (ha + hb);
        w->drop = hb - ha;
    }
}

// the last one
static void remove_building(void) {
    const building_t* b = &state.buildings[--state.num_buildings];
    state.first[grid_coord(b->pos.z) * GRID + grid_coord(b->pos.x)] = state.next[state.num_buildings];
}

void builder_enclosure(const vec2_t* points, int num, const enclosure_t* e) {
    state.in_chain = true;
    int length = 0;             // parts without a gap
    for (int i = 0; i < num - 1; i++) {
        const vec2_t a = points[i], b = points[i + 1], mid = vm_lerp(a, b, 0.5f);
        const float len = vm_distance(a, b);
        const bool open = len < 0.5f || vm_distance(mid, e->gate) < e->gap + 0.5f * len;
        building_t* res = open ? 0 : builder_add(&(site_t){
            .b = {
                .type = e->type, .style = e->style, .pos = flat(mid),
                .yaw = yaw_from_dir(vec2(-(b.y - a.y) / len, (b.x - a.x) / len)), .w = len + 0.1f, .d = e->thickness,
                .h = e->height,
            },
            .margin = -0.1f, .road = 0.4f, .stream = 0.8f, .max_slope = 3.5f, .no_pad = true,
        });
        if (!res && length == 1) {
            // nobody builds only two meters of a fence
            remove_building();
        }
        length = res ? length + 1 : 0;
        if (res && e->type == BUILDING_WALL) {
            const float ha = ground_height(a.x, a.y), hb = ground_height(b.x, b.y);
            res->pos.y = 0.5f * (ha + hb);
            res->drop = hb - ha;
        }
    }
    state.in_chain = false;
    state.num_solid = state.num_buildings;
}

// Moves p, which is inside of the gap, towards q until it's at the border.
static vec2_t leave_gap(vec2_t p, vec2_t q, vec2_t gap, float radius) {
    float lo = 0.0f, hi = 1.0f;
    for (int i = 0; i < 12; i++) {
        const float t = 0.5f * (lo + hi);
        if (vm_distance(vm_lerp(p, q, t), gap) < radius) {
            lo = t;
        } else {
            hi = t;
        }
    }
    return vm_lerp(p, q, hi);
}

void builder_wall(const vec2_t* points, int num, const wall_t* wall) {
    for (int i = 0; i < num - 1; i++) {
        const int subdiv = (int)(vm_distance(points[i], points[i + 1]) / 7.0f) + 1;
        for (int j = 0; j < subdiv; j++) {
            vec2_t a = vm_lerp(points[i], points[i + 1], (float)j / (float)subdiv);
            vec2_t b = vm_lerp(points[i], points[i + 1], (float)(j + 1) / (float)subdiv);
            bool open = false;
            for (int k = 0; k < wall->num_gaps && !open; k++) {
                const vec2_t gap = wall->gaps[k];
                const bool in_a = vm_distance(a, gap) < wall->gap, in_b = vm_distance(b, gap) < wall->gap;
                open = in_a && in_b;
                if (in_a && !in_b) {
                    a = leave_gap(a, b, gap, wall->gap);
                } else if (in_b && !in_a) {
                    b = leave_gap(b, a, gap, wall->gap);
                }
            }
            if (!open && vm_distance(a, b) > 0.3f) {
                wall_segment(a, b, wall);
            }
        }
    }
}

void builder_garden(vec2_t center, float yaw, float hw, float hd) {
    if (state.num_gardens < MAX_GARDENS) {
        state.gardens[state.num_gardens++] = (rect_t){ .pos = center, .yaw = yaw, .hw = hw, .hd = hd };
    }
}

bool builder_orchard(vec2_t center, vec2_t dir, float width, float depth) {
    const vec2_t side = vec2(dir.y, -dir.x);
    const rect_t rect = { .pos = center, .yaw = yaw_from_dir(dir), .hw = 0.5f * width, .hd = 0.5f * depth };
    if (state.num_gardens == MAX_GARDENS || !is_free(&rect)) {
        return false;
    }
    float lo = 1e6f, hi = -1e6f;
    for (int i = 0; i < 25; i++) {
        const float along = (step01(i / 5, 5) - 0.5f) * depth, across = (step01(i % 5, 5) - 0.5f) * width;
        const vec2_t p = offset(center, dir, along, side, across);
        const ground_info_t g = ground_info(p.x, p.y);
        if (g.road < 1.5f || g.stream < 3.0f) {
            return false;
        }
        lo = fminf(lo, g.height);
        hi = fmaxf(hi, g.height);
    }
    if (hi - lo > 0.34f * fmaxf(width, depth)) {
        return false;
    }
    builder_garden(center, rect.yaw, rect.hw, rect.hd);
    const float space = 7.2f;
    const int nx = (int)((width - 4.0f) / space) + 1, nz = (int)((depth - 4.0f) / space) + 1;
    for (int i = 0; i < nx * nz; i++) {
        // planted in rows, but some have died
        const float x = ((float)(i % nx) - 0.5f * (float)(nx - 1)) * space + builder_rnd(-0.7f, 0.7f);
        const float z = ((float)(i / nx) - 0.5f * (float)(nz - 1)) * space + builder_rnd(-0.7f, 0.7f);
        const float scale = builder_rnd(0.0f, 1.0f) < 0.15f ? builder_rnd(0.35f, 0.55f) : builder_rnd(0.80f, 1.12f);
        if (builder_rnd(0.0f, 1.0f) > 0.08f) {
            builder_tree(offset(center, dir, z, side, x), scale, true);
        }
    }
    enum { PARTS = 5 };
    vec2_t line[4 * PARTS + 1];
    for (int i = 0; i <= 4 * PARTS; i++) {
        static const int order[4] = { 0, 1, 3, 2 };
        const vec2_t a = rect_corner(&rect, order[(i / PARTS) & 3]), b = rect_corner(&rect, order[(i / PARTS + 1) & 3]);
        line[i] = vm_lerp(a, b, (float)(i % PARTS) / PARTS);
    }
    builder_enclosure(line, COUNTOF(line), &(enclosure_t){
        .type = BUILDING_FENCE, .style = builder_rnd(0.0f, 1.0f) < 0.6f ? STYLE_TIMBER : STYLE_DEFAULT,
        .height = builder_rnd(1.0f, 1.2f), .thickness = 0.3f, .gate = offset(center, dir, 0.5f * depth, side, 0.0f),
        .gap = 1.4f,
    });
    return true;
}

bool settlement_in_garden(float x, float z) {
    for (int i = 0; i < state.num_gardens; i++) {
        const rect_t* r = &state.gardens[i];
        const vec2_t d = vec2(x - r->pos.x, z - r->pos.y);
        const float reach = r->hw + r->hd;
        if (fabsf(d.x) < reach && fabsf(d.y) < reach) {
            const float c = cosf(r->yaw), s = sinf(r->yaw);
            if (fabsf(d.x * c - d.y * s) < r->hw + 1.0f && fabsf(d.x * s + d.y * c) < r->hd + 1.0f) {
                return true;
            }
        }
    }
    return false;
}

void builder_cottages(const vec2_t* points, int num, float spacing) {
    const float length = line_length(points, num);
    for (int i = 0; i < 2; i++) {
        const float flip = i == 0 ? 1.0f : -1.0f;
        const float start = 14.0f + 0.5f * spacing * (float)i;
        for (float s = start; s < length; s += spacing * builder_rnd(0.8f, 1.25f)) {
            vec2_t dir;
            const vec2_t p = line_at(points, num, s, &dir);
            const vec2_t side = vec2(dir.y * flip, -dir.x * flip);
            const float w = builder_rnd(8.5f, 11.0f), d = builder_rnd(5.8f, 6.8f), back = builder_rnd(5.0f, 8.0f);
            const building_t* b = builder_add(&(site_t){
                .b = {
                    .type = BUILDING_FARMHOUSE, .style = STYLE_PLAIN,
                    .pos = flat(offset(p, dir, 0.0f, side, back + 0.5f * d)),
                    .yaw = yaw_from_dir(vm_mul(side, -1.0f)) + builder_rnd(-0.12f, 0.12f),
                    .w = w, .d = d, .h = builder_rnd(2.3f, 2.6f),
                },
                .margin = 0.8f, .road = 1.2f, .stream = 2.5f, .max_slope = 4.5f,
            });
            if (!b) {
                continue;
            }
            if (builder_rnd(0.0f, 1.0f) < 0.5f) {
                builder_add(&(site_t){
                    .b = {
                        .type = BUILDING_SHED, .pos = flat(offset(p, dir, 1.0f, side, back + d + 6.0f)),
                        .yaw = yaw_from_dir(vm_mul(side, -1.0f)), .w = 5.5f, .d = 4.0f, .h = 2.1f,
                    },
                    .margin = 0.5f, .road = 1.2f, .stream = 2.5f, .max_slope = 3.0f,
                });
            }
            builder_prop(
                BUILDING_FENCE, offset(p, dir, 0.0f, side, back + d + 13.0f), yaw_from_dir(side), 13.0f, 0.3f, 1.1f
            );
            builder_tree(
                offset(p, dir, builder_rnd(-6.0f, 6.0f), side, back + d + 10.0f), builder_rnd(0.7f, 1.0f), true
            );
        }
    }
}

//=== lines ====================================================================
int line_from_utm(const utm_line_t* line, vec2_t* out, int max) {
    const int num = line->num < max ? line->num : max;
    for (int i = 0; i < num; i++) {
        out[i] = world_from_utm_m(line->points[i]);
    }
    return num;
}

vec2_t line_at(const vec2_t* points, int num, float dist, vec2_t* dir) {
    for (int i = 0; i < num - 1; i++) {
        const float len = vm_distance(points[i], points[i + 1]);
        if (dist <= len || i == num - 2) {
            if (dir) {
                // not exactly the direction of this segment, to avoid sudden changes
                const vec2_t a = points[i > 0 ? i - 1 : 0], b = points[i + 2 < num ? i + 2 : num - 1];
                *dir = vm_normalize(vm_sub(b, a));
            }
            return vm_lerp(points[i], points[i + 1], len > 0.0f ? sat(dist / len) : 0.0f);
        }
        dist -= len;
    }
    return points[0];
}

float line_length(const vec2_t* points, int num) {
    float len = 0.0f;
    for (int i = 0; i < num - 1; i++) {
        len += vm_distance(points[i], points[i + 1]);
    }
    return len;
}

float line_closest(const vec2_t* points, int num, vec2_t p) {
    float best = 1e30f, res = 0.0f, along = 0.0f;
    for (int i = 0; i < num - 1; i++) {
        const vec2_t d = vm_sub(points[i + 1], points[i]);
        const float len = vm_length(d);
        const float t = len > 0.0f ? sat(vm_dot(vm_sub(p, points[i]), d) / (len * len)) : 0.0f;
        const float dist = vm_distancesq(p, vm_lerp(points[i], points[i + 1], t));
        if (dist < best) {
            best = dist;
            res = along + t * len;
        }
        along += len;
    }
    return res;
}

//=== ruins ====================================================================
static int add_ruin_box(ruin_wall_t* w, float x0, float x1, float hd, float height) {
    const vec2_t p[4] = { { x0, hd }, { x1, hd }, { x1, -hd }, { x0, -hd } };
    for (int i = 0; i < 4; i++) {
        w[i] = (ruin_wall_t){ .a = p[i], .b = p[(i + 1) & 3], .height = height, .door = -1.0f };
    }
    return 4;
}

int ruin_walls(const building_t* b, ruin_wall_t* w) {
    const float hw = 0.5f * (b->w - RUIN_THICKNESS), hd = 0.5f * (b->d - RUIN_THICKNESS);
    if (b->style == STYLE_PLAIN) {
        return add_ruin_box(w, -hw, hw, hd, b->h);
    }
    if (b->style == STYLE_TOWER) {
        // the altar was in the east, and the entrance in the west
        const int num = add_ruin_box(w, -hw, hw, hd, b->h);
        w[0].windows = w[2].windows = 3;
        w[1].gable = w[3].gable = true;
        w[1].windows = 1;
        w[3].door = 0.5f;
        return num;
    }
    // The stable and the kitchen were made of stone, the living room was made of wood. Only its foundation is left.
    const float split = mix(-0.25f, 0.15f, hash_float(b->seed)) * b->w;
    int num = add_ruin_box(w, split, hw, hd, b->h);
    w[0].door = 0.4f;
    w[0].windows = 1;
    num += add_ruin_box(w + num, -hw, split, hd, 0.45f);
    return num;
}

int settlement_num_buildings(void) {
    return state.num_buildings;
}

const building_t* settlement_building(int index) {
    return &state.buildings[index];
}

int settlement_num_trees(void) {
    return state.num_trees;
}

const village_tree_t* settlement_tree(int index) {
    return &state.trees[index];
}
