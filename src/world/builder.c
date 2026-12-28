// LLM maintained
#include "world/builder.h"
#include "world/ground.h"
#include "base/rng.h"

#define MAX_BUILDINGS (6000)
#define MAX_TREES (8000)

typedef struct { vec2_t pos; float yaw, hw, hd; } rect_t;

static struct {
    building_t buildings[MAX_BUILDINGS];
    int num_buildings;
    village_tree_t trees[MAX_TREES];
    int num_trees;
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

static bool is_free(const rect_t* r) {
    for (int i = 0; i < state.num_buildings; i++) {
        const building_t* b = &state.buildings[i];
        const vec2_t p = vec2(b->pos.x, b->pos.z);
        const float reach = r->hw + r->hd + 0.5f * (b->w + b->d);
        if (vm_distancesq(p, r->pos) > reach * reach) {
            continue;
        }
        const rect_t other = { .pos = p, .yaw = b->yaw, .hw = 0.5f * b->w, .hd = 0.5f * b->d };
        if (!separated(r, &other) && !separated(&other, r)) {
            return false;
        }
    }
    return true;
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

void builder_tree(vec2_t pos, float scale, bool fruit) {
    const ground_info_t g = ground_info(pos.x, pos.y);
    if (state.num_trees < MAX_TREES && g.road > 1.5f && g.pad > 1.8f && g.stream > 1.0f) {
        state.trees[state.num_trees++] = (village_tree_t){ .pos = pos, .scale = scale, .fruit = fruit };
    }
}

static bool tree_is_free(const village_tree_t* tree) {
    // the crown may touch a wall a bit
    const float radius = (tree->fruit ? 2.1f : 3.75f) * tree->scale;
    for (int i = 0; i < state.num_buildings; i++) {
        const building_t* b = &state.buildings[i];
        const vec2_t d = vec2(tree->pos.x - b->pos.x, tree->pos.y - b->pos.z);
        const float c = cosf(b->yaw), s = sinf(b->yaw);
        const float x = fmaxf(fabsf(d.x * c - d.y * s) - 0.5f * b->w, 0.0f);
        const float z = fmaxf(fabsf(d.x * s + d.y * c) - 0.5f * b->d, 0.0f);
        // the crown is above fences and wells
        if (building_height(b) > 2.2f && x * x + z * z < radius * radius) {
            return false;
        }
    }
    return true;
}

void builder_finish(void) {
    int num = 0;
    for (int i = 0; i < state.num_trees; i++) {
        if (tree_is_free(&state.trees[i])) {
            state.trees[num++] = state.trees[i];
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
    building_t* w = builder_add(&(site_t){
        .b = {
            .type = BUILDING_WALL, .style = wall->style, .pos = flat(vm_lerp(a, b, 0.5f)),
            .yaw = yaw_from_dir(vec2(-dir.y, dir.x)),
            .w = vm_distance(a, b) + 0.3f, .d = wall->thickness, .h = wall->height,
        },
        .no_pad = true, .force = true,
    });
    if (w) {
        const float ha = ground_height(a.x, a.y), hb = ground_height(b.x, b.y);
        w->pos.y = 0.5f * (ha + hb);
        w->drop = hb - ha;
    }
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

bool builder_church(const church_t* church) {
    const vec2_t c = church->pos;
    const float size = church->size;
    bool found = false;
    vec2_t p = c;
    // the first attempt is at the exact position
    for (int i = 0; i < 80 && !found; i++) {
        const float a = (float)i * 2.4f, r = 5.0f * sqrtf((float)i);
        p = vec2(c.x + r * cosf(a), c.y + r * sinf(a));
        // the altar is in the east
        found = 0 != builder_add(&(site_t){
            .b = {
                .type = BUILDING_CHURCH, .style = church->tower ? STYLE_TOWER : STYLE_DEFAULT, .pos = flat(p),
                .yaw = builder_rnd(-0.12f, 0.12f), .w = 26.0f * size, .d = 10.5f * size, .h = 7.0f * size,
            },
            .margin = 2.0f, .road = 1.0f, .stream = 4.0f,
            .max_slope = i < 40 ? 6.0f : 9.0f,
        });
    }
    if (!found) {
        return false;
    }
    if (church->yard > 0.0f) {
        // the entrance is at the side of the street
        const vec2_t dir = vm_normalize(vm_sub(church->street, p));
        vec2_t ring[25];
        for (int i = 0; i < COUNTOF(ring); i++) {
            // counterclockwise on the map, so that the outside is on the right
            const float a = -step_angle(i, COUNTOF(ring) - 1);
            ring[i] = vec2(p.x + church->yard * cosf(a), p.y + church->yard * sinf(a));
        }
        const vec2_t gate = offset(p, dir, church->yard, dir, 0.0f);
        builder_wall(ring, COUNTOF(ring), &(wall_t){
            .height = 1.8f, .thickness = 0.8f, .style = STYLE_PLAIN, .gaps = &gate, .num_gaps = 1, .gap = 3.0f,
        });
        builder_add(&(site_t){
            .b = {
                .type = BUILDING_GATE, .pos = flat(gate), .yaw = yaw_from_dir(dir), .w = 6.4f, .d = 3.6f, .h = 5.4f
            },
            .no_pad = true, .force = true,
        });
    }
    const float r = church->yard > 0.0f ? church->yard - 3.0f : 22.0f * size;
    for (int j = 0; j < 3; j++) {
        const float a = step_angle(j, 3) + 2.6f;
        builder_tree(vec2(p.x + r * cosf(a), p.y + 0.8f * r * sinf(a)), builder_rnd(1.0f, 1.3f), false);
    }
    return true;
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
                    .type = BUILDING_FARMHOUSE, .pos = flat(offset(p, dir, 0.0f, side, back + 0.5f * d)),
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
