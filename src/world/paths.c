// LLM maintained
#include <assert.h>
#include <stdlib.h>
#include <string.h>
#include "world/paths.h"
#include "world/ground.h"
#include "world/heightmap.h"
#include "world/streams.h"
#include "base/heap.h"

#define N (512)
#define CELL (WORLD_SIZE / N)
#define MAX_PATHS (256)
#define MAX_POINTS (48 * 1024)
#define MAX_BRIDGES (256)
#define MIN_SUBDIV (3)
#define POINT_DIST (8.0f)
#define MAX_SLOPE (0.12f)           // steeper paths become a lot more expensive
#define CORRIDOR (160.0f)           // how far away from the known course a path can be
#define JOIN_DIST (60.0f)
// A bridge costs as much as a detour of this length in meters. Nobody builds two of them next to each other.
#define BRIDGE_COST(width) (30.0f + 35.0f * (width))
#define BRIDGE_NEAR (5.0f)          // factor, close to another bridge
#define BRIDGE_REACH (9)            // in cells
// Factors above the place where two streams meet. One bridge is enough below it, or over the larger stream above it.
#define CONFLUENCE_LARGE (2.0f)
#define CONFLUENCE_SMALL (3.0f)
#define CONFLUENCE_DIST (100.0f)
#define BESIDE_COST (0.9f)          // beside another road, per meter
#define BESIDE_REACH (2)
#define DEAD_END (70.0f)            // a road doesn't end this close behind a bridge
#define STUB (30.0f)                // a shorter end behind a junction is cut
#define GAP (14.0f)                 // ends which are closer to another road are connected
#define NODE_POINTS (16)            // on both sides of the place where two paths meet
#define STEP (4.0f)                 // distance between the final points
#define ROAD_BEND (16.0f)           // smallest radius of a bend: a cart with four oxen needs a lot of space
#define STREET_BEND (8.0f)
#define MIN_TRACKS (18)             // number of points
#define MIN_RIVER (5.0f)            // roads turn to cross a wider stream at a right angle
#define TURN_DIST (55.0f)

static struct {
    path_t paths[MAX_PATHS];
    int num_paths;
    path_point_t points[MAX_POINTS];
    int num_points;
    bridge_t bridges[MAX_BRIDGES];
    int num_bridges;
    float* height;                  // these are N x N
    uint8_t* stream;                // width of a stream in decimeters
    float* bridge;                  // factor for the cost of a new bridge
    uint8_t* used;
    uint8_t* beside;                // close to a cell which is used
    uint8_t* blocked;
    uint8_t* corridor;              // distance to the known course in meters
    float* cost;
    int* prev;
} state;

static vec2_t cell_pos(int cell) {
    return vec2(((float)(cell % N) + 0.5f) * CELL - WORLD_HALF, ((float)(cell / N) + 0.5f) * CELL - WORLD_HALF);
}

static int cell_at(vec2_t p) {
    const int x = clampi((int)((p.x + WORLD_HALF) / CELL), 0, N - 1);
    const int y = clampi((int)((p.y + WORLD_HALF) / CELL), 0, N - 1);
    return y * N + x;
}

// calls a function for all cells around another one
static void around(int cell, int reach, void (*func)(int cell)) {
    const int cx = cell % N, cy = cell / N;
    for (int y = clampi(cy - reach, 0, N - 1); y <= clampi(cy + reach, 0, N - 1); y++) {
        for (int x = clampi(cx - reach, 0, N - 1); x <= clampi(cx + reach, 0, N - 1); x++) {
            if ((x - cx) * (x - cx) + (y - cy) * (y - cy) <= reach * reach) {
                func(y * N + x);
            }
        }
    }
}

static void mark_bridge(int cell) {
    state.bridge[cell] = BRIDGE_NEAR;
}

static void mark_beside(int cell) {
    state.beside[cell] = 1;
}

static void mark_used(int cell) {
    if (state.used[cell]) {
        return;
    }
    state.used[cell] = 1;
    around(cell, BESIDE_REACH, mark_beside);
    if (state.stream[cell] > 0) {
        around(cell, BRIDGE_REACH, mark_bridge);
    }
}

// the first part of a stream above this point
static void mark_confluence(const stream_t* s, int index, float factor) {
    const stream_point_t* p = streams_points();
    const vec2_t start = p[index].pos;
    // not the point itself, the bridge can be there
    for (int i = index + 1; i < s->first + s->num && vm_distance(p[i].pos, start) < CONFLUENCE_DIST; i++) {
        float* f = &state.bridge[cell_at(p[i].pos)];
        *f = fmaxf(*f, factor);
    }
}

static void init_streams(void) {
    const stream_point_t* points = streams_points();
    for (int i = 0; i < streams_num(); i++) {
        const stream_t* s = streams_get(i);
        for (int k = s->first; k < s->first + s->num - 1; k++) {
            // small steps, so that a path can't go through a gap between two cells
            const int num = (int)ceilf(vm_distance(points[k].pos, points[k + 1].pos)) + 1;
            for (int j = 0; j < num; j++) {
                uint8_t* c = &state.stream[cell_at(vm_lerp(points[k].pos, points[k + 1].pos, step01(j, num)))];
                *c = (uint8_t)fmaxf(*c, fminf(points[k].width * 10.0f, 255.0f));
            }
        }
        // it ends at a point of an older stream
        for (int k = 0; k < i; k++) {
            const stream_t* other = streams_get(k);
            for (int j = other->first; j < other->first + other->num; j++) {
                if (vm_distance(points[j].pos, points[s->first].pos) < 1.0f) {
                    mark_confluence(s, s->first, CONFLUENCE_SMALL);
                    mark_confluence(other, j, CONFLUENCE_LARGE);
                    break;
                }
            }
        }
    }
}

void paths_init(void) {
    state.height = malloc(N * N * sizeof(float));
    state.stream = calloc(N * N, 1);
    state.bridge = malloc(N * N * sizeof(float));
    state.used = calloc(N * N, 1);
    state.beside = calloc(N * N, 1);
    state.blocked = calloc(N * N, 1);
    state.corridor = malloc(N * N);
    state.cost = malloc(N * N * sizeof(float));
    state.prev = malloc(N * N * sizeof(int));
    for (int i = 0; i < N * N; i++) {
        const vec2_t p = cell_pos(i);
        state.height[i] = heightmap_sample(p.x, p.y);
        state.bridge[i] = 1.0f;
    }
    init_streams();
}

static const int steps[16][2] = {
    { 1, 0 }, { -1, 0 }, { 0, 1 }, { 0, -1 }, { 1, 1 }, { -1, 1 }, { 1, -1 }, { -1, -1 },
    { 2, 1 }, { -2, 1 }, { 2, -1 }, { -2, -1 }, { 1, 2 }, { -1, 2 }, { 1, -2 }, { -1, -2 },
};

// distance from p to the line from a to b
static float line_distance(vec2_t p, vec2_t a, vec2_t b) {
    const vec2_t d = vm_sub(b, a), e = vm_sub(p, a);
    const float len2 = vm_dot(d, d);
    const float t = len2 > 0.0f ? sat(vm_dot(d, e) / len2) : 0.0f;
    return vm_length(vec2(e.x - t * d.x, e.y - t * d.y));
}

static void init_corridor(const path_desc_t* desc) {
    memset(state.corridor, desc->free ? 0 : 255, N * N);
    for (int i = 0; i < desc->num - 1 && !desc->free; i++) {
        const vec2_t a = desc->points[i], b = desc->points[i + 1];
        const vec2_t reach = vec2(CORRIDOR, CORRIDOR);
        const int lo = cell_at(vm_sub(vm_min(a, b), reach)), hi = cell_at(vm_add(vm_max(a, b), reach));
        for (int y = lo / N; y <= hi / N; y++) {
            for (int x = lo % N; x <= hi % N; x++) {
                uint8_t* c = &state.corridor[y * N + x];
                const float d = line_distance(cell_pos(y * N + x), a, b);
                *c = (uint8_t)fminf(*c, d);
            }
        }
    }
}

// The cost of the water between two cells.
static float stream_cost(int cx, int cy, const int step[2]) {
    const int cell = cy * N + cx, next = (cy + step[1]) * N + cx + step[0];
    int wet = next;
    if (abs(step[0]) + abs(step[1]) == 3) {
        // this step jumps over two other cells
        const int a = (cy + step[1] / 2) * N + cx + step[0] / 2;
        const int b = (cy + (step[1] > 0 ? 1 : -1)) * N + cx + (step[0] > 0 ? 1 : -1);
        wet = state.stream[a] > state.stream[wet] ? a : wet;
        wet = state.stream[b] > state.stream[wet] ? b : wet;
    }
    if (state.stream[wet] == 0) {
        return 0.0f;
    }
    // the river can be wider than one cell, and a road doesn't follow it in the water
    const float cost = BRIDGE_COST(0.1f * (float)state.stream[wet]) * state.bridge[wet];
    return state.stream[cell] > 0 ? 0.35f * cost : cost;
}

static int search(vec2_t from, vec2_t to, int* cells, int max_cells) {
    const int start = cell_at(from), goal = cell_at(to);
    for (int i = 0; i < N * N; i++) {
        state.cost[i] = 1e30f;
        state.prev[i] = -1;
    }
    heap_t heap = { 0 };
    // searches from the goal to the start, so that the result is in the right order
    state.cost[goal] = 0.0f;
    heap_push(&heap, 0.0f, goal);
    const vec2_t target = cell_pos(start);
    const float min_cost = 0.45f;       // must not be higher than the lowest cost per meter
    while (heap.num > 0) {
        const int cell = heap_pop(&heap).value;
        if (cell == start) {
            break;
        }
        const int cx = cell % N, cy = cell / N;
        for (int i = 0; i < 16; i++) {
            const int x = cx + steps[i][0], y = cy + steps[i][1];
            if (x < 0 || x >= N || y < 0 || y >= N) {
                continue;
            }
            const int next = y * N + x;
            const float len = CELL * sqrtf((float)(steps[i][0] * steps[i][0] + steps[i][1] * steps[i][1]));
            const float slope = (state.height[next] - state.height[cell]) / (len * MAX_SLOPE);
            const bool reuse = state.used[next] && state.used[cell];
            const float off = fmaxf(0.0f, ((float)state.corridor[next] - 15.0f) / 35.0f);
            float cost = len * (off * off + (reuse ? min_cost : 1.0f + slope * slope));
            if (!reuse) {
                cost += stream_cost(cx, cy, steps[i]) + (state.blocked[next] ? 30.0f * len : 0.0f);
                cost += state.beside[next] && !state.used[next] ? BESIDE_COST * len : 0.0f;
            }
            const float total = state.cost[cell] + cost;
            if (total < state.cost[next]) {
                state.cost[next] = total;
                state.prev[next] = cell;
                heap_push(&heap, total + min_cost * vm_distance(target, cell_pos(next)), next);
            }
        }
    }
    heap_free(&heap);
    int num = 0;
    for (int cell = start; cell != -1 && num < max_cells; cell = state.prev[cell]) {
        cells[num++] = cell;
    }
    return num;
}

static vec2_t closest_point(vec2_t p) {
    float best = 1e30f;
    vec2_t res = p;
    for (int i = 0; i < state.num_points; i++) {
        const float d = vm_distancesq(state.points[i].pos, p);
        if (d < best) {
            best = d;
            res = state.points[i].pos;
        }
    }
    return best < JOIN_DIST * JOIN_DIST ? res : p;
}

static vec2_t catmull_rom(vec2_t a, vec2_t b, vec2_t c, vec2_t d, float t) {
    const float t2 = t * t, t3 = t2 * t;
    const float wa = -0.5f * t3 + t2 - 0.5f * t, wb = 1.5f * t3 - 2.5f * t2 + 1.0f;
    const float wc = -1.5f * t3 + 2.0f * t2 + 0.5f * t, wd = 0.5f * t3 - 0.5f * t2;
    return vec2(wa * a.x + wb * b.x + wc * c.x + wd * d.x, wa * a.y + wb * b.y + wc * c.y + wd * d.y);
}

static void add_path(const vec2_t* points, int num, path_t desc) {
    if (num < 2 || state.num_paths == MAX_PATHS) {
        return;
    }
    path_t* path = &state.paths[state.num_paths++];
    *path = desc;
    path->first = state.num_points;
    for (int i = 0; i < num - 1; i++) {
        const vec2_t a = points[i > 0 ? i - 1 : 0], d = points[i + 2 < num ? i + 2 : num - 1];
        const float len = vm_distance(points[i], points[i + 1]);
        const int subdiv = len < 1.5f * STEP ? 1 : (int)fmaxf(MIN_SUBDIV, len / POINT_DIST);
        assert(state.num_points + subdiv < MAX_POINTS);
        for (int j = 0; j < subdiv; j++) {
            const vec2_t p = catmull_rom(a, points[i], points[i + 1], d, (float)j / (float)subdiv);
            state.points[state.num_points++].pos = p;
            mark_used(cell_at(p));
        }
    }
    state.points[state.num_points++].pos = points[num - 1];
    path->num = state.num_points - path->first;
}

void paths_add_street(const vec2_t* points, int num, float width) {
    add_path(points, num, (path_t){ .width = width, .is_street = true });
}

static void smooth_points(vec2_t* p, int num, int passes) {
    for (int pass = 0; pass < passes; pass++) {
        vec2_t prev = p[0];
        for (int i = 1; i < num - 1; i++) {
            const vec2_t cur = p[i];
            p[i] = vec2(0.25f * (prev.x + p[i + 1].x) + 0.5f * cur.x, 0.25f * (prev.y + p[i + 1].y) + 0.5f * cur.y);
            prev = cur;
        }
    }
}

// the cells between all points, returns their number
static int find_cells(const path_desc_t* desc, vec2_t from, vec2_t to, int* cells) {
    init_corridor(desc);
    if (!desc->free) {
        return search(from, to, cells, PATHS_MAX_POINTS);
    }
    int num = 0;
    for (int i = 0; i < desc->num - 1; i++) {
        const vec2_t a = i == 0 ? from : desc->points[i], b = i == desc->num - 2 ? to : desc->points[i + 1];
        // the next part starts with the same cell
        num = num > 0 ? num - 1 : 0;
        num += search(a, b, cells + num, PATHS_MAX_POINTS - num);
    }
    return num;
}

int paths_find(const path_desc_t* desc, vec2_t* out) {
    static int cells[PATHS_MAX_POINTS];
    static vec2_t run[PATHS_MAX_POINTS + 2];
    vec2_t from = desc->points[0], to = desc->points[desc->num - 1];
    if (desc->join) {
        from = closest_point(from);
        to = closest_point(to);
    }
    const path_t path = {
        .width = desc->width, .hollow = desc->hollow, .is_street = desc->is_street, .tracks = desc->tracks
    };
    const int num = find_cells(desc, from, to, cells);
    for (int i = 0; i < num; i++) {
        out[i] = i == 0 ? from : (i == num - 1 ? to : cell_pos(cells[i]));
    }
    int num_run = 0;
    for (int i = 0; i < num; i++) {
        const bool used = state.used[cells[i]];
        if (!used) {
            if (num_run == 0 && i > 0) {
                run[num_run++] = closest_point(out[i - 1]);
            }
            run[num_run++] = out[i];
        }
        if (num_run > 0 && (used || i == num - 1)) {
            if (used) {
                run[num_run++] = closest_point(out[i]);
            }
            smooth_points(run, num_run, 3);
            add_path(run, num_run, path);
            num_run = 0;
        }
    }
    for (int i = 0; i < num; i++) {
        mark_used(cells[i]);
    }
    smooth_points(out, num, 3);
    return num;
}

void paths_block(const vec2_t* points, int num) {
    for (int i = 0; i < N * N; i++) {
        const vec2_t p = cell_pos(i);
        bool inside = false;
        for (int j = 0; j < num; j++) {
            const vec2_t a = points[j], b = points[(j + 1) % num];
            if ((a.y > p.y) != (b.y > p.y) && p.x < a.x + (p.y - a.y) * (b.x - a.x) / (b.y - a.y)) {
                inside = !inside;
            }
        }
        state.blocked[i] |= inside;
    }
}

// quick test, there are too many points of streams to look at all of them
static bool is_water_near(vec2_t p) {
    const int cell = cell_at(p), cx = cell % N, cy = cell / N;
    for (int y = clampi(cy - 1, 0, N - 1); y <= clampi(cy + 1, 0, N - 1); y++) {
        for (int x = clampi(cx - 1, 0, N - 1); x <= clampi(cx + 1, 0, N - 1); x++) {
            if (state.stream[y * N + x] > 0) {
                return true;
            }
        }
    }
    return false;
}

static bool intersect(vec2_t a, vec2_t b, vec2_t c, vec2_t d, float* t) {
    const vec2_t r = vm_sub(b, a), s = vm_sub(d, c), q = vm_sub(c, a);
    const float div = r.x * s.y - r.y * s.x;
    if (fabsf(div) < 1e-6f) {
        return false;
    }
    *t = (q.x * s.y - q.y * s.x) / div;
    const float u = (q.x * r.y - q.y * r.x) / div;
    return *t >= 0.0f && *t < 1.0f && u >= 0.0f && u <= 1.0f;
}

static void add_bridge(vec2_t a, vec2_t b, const stream_point_t* s0, const stream_point_t* s1, float width) {
    float t;
    if (state.num_bridges == MAX_BRIDGES || !intersect(a, b, s0->pos, s1->pos, &t)) {
        return;
    }
    const vec2_t dir = vm_normalize(vm_sub(b, a)), flow = vm_normalize(vm_sub(s1->pos, s0->pos));
    const float cross = fmaxf(0.45f, fabsf(dir.x * flow.y - dir.y * flow.x));
    const bridge_t bridge = {
        .pos = vm_lerp(a, b, t),
        .dir = dir,
        .height = s0->level + 1.1f + 0.08f * fminf(s0->width, 8.0f),
        .span = s0->width / cross + 3.0f,
        .width = width + 0.6f,
    };
    // one bridge is enough where a creek with narrow bends crosses the road more than once
    for (int i = 0; i < state.num_bridges; i++) {
        bridge_t* other = &state.bridges[i];
        const float dist = vm_distance(other->pos, bridge.pos);
        if (dist < 0.5f * (other->span + bridge.span) + 6.0f && fabsf(vm_dot(other->dir, dir)) > 0.8f) {
            other->pos = vm_lerp(other->pos, bridge.pos, 0.5f);
            other->span = fmaxf(other->span, bridge.span) + dist;
            other->height = fmaxf(other->height, bridge.height);
            other->width = fmaxf(other->width, bridge.width);
            return;
        }
    }
    state.bridges[state.num_bridges++] = bridge;
}

// otherwise the bridge would be a lot longer than the river is wide
static void turn_to_river(const path_t* path, int first, vec2_t pos, vec2_t across) {
    path_point_t* p = &state.points[path->first];
    for (int side = -1; side <= 1; side += 2) {
        float dist = 0.0f;
        vec2_t prev = pos;
        for (int i = side > 0 ? first + 1 : first; i > 0 && i < path->num - 1; i += side) {
            const vec2_t cur = p[i].pos;
            dist += vm_distance(prev, cur);
            prev = cur;
            if (dist > TURN_DIST) {
                break;
            }
            const float t = smooth(TURN_DIST, 0.25f * TURN_DIST, dist);
            p[i].pos = vm_lerp(cur, vm_add(pos, vm_mul(across, dist * (float)side)), t);
        }
    }
}

static void turn_to_rivers(void) {
    const stream_point_t* s = streams_points();
    for (int i = 0; i < state.num_paths; i++) {
        const path_t* path = &state.paths[i];
        const path_point_t* p = &state.points[path->first];
        vec2_t last = vec2(1e6f, 1e6f);
        for (int j = 0; j < path->num - 1; j++) {
            if (!is_water_near(p[j].pos)) {
                continue;
            }
            // the next bridge would move this one again
            for (int n = 1; n < streams_num_points() - 2 && vm_distance(p[j].pos, last) > 1.5f * TURN_DIST; n++) {
                const vec2_t a = p[j].pos, b = p[j + 1].pos;
                float t;
                if (s[n].width < MIN_RIVER || vm_distancesq(a, s[n].pos) > 900.0f ||
                    vm_distancesq(s[n].pos, s[n + 1].pos) > 900.0f || !intersect(a, b, s[n].pos, s[n + 1].pos, &t)) {
                    continue;
                }
                const vec2_t flow = vm_normalize(vm_sub(s[n + 1].pos, s[n].pos)), dir = vm_normalize(vm_sub(b, a));
                const float cross = dir.x * flow.y - dir.y * flow.x;
                last = vm_lerp(a, b, t);
                if (fabsf(cross) < 0.85f) {
                    const float flip = cross > 0.0f ? 1.0f : -1.0f;
                    turn_to_river(path, j, last, vec2(flow.y * flip, -flow.x * flip));
                }
            }
        }
    }
}

// makes a bend wider until a cart can follow it
static void round_bends(vec2_t* p, int num, float radius) {
    for (int pass = 0; pass < 300; pass++) {
        bool done = true;
        for (int i = 1; i < num - 1; i++) {
            const vec2_t a = vm_sub(p[i], p[i - 1]), b = vm_sub(p[i + 1], p[i]);
            const float angle = fabsf(atan2f(a.x * b.y - a.y * b.x, vm_dot(a, b)));
            if (angle > 0.5f * (vm_length(a) + vm_length(b)) / radius) {
                p[i] = vm_lerp(p[i], vm_lerp(p[i - 1], p[i + 1], 0.5f), 0.5f);
                done = false;
            }
        }
        if (done) {
            break;
        }
    }
}

// the closest position on a path, returns the distance
static float closest_on_path(const path_t* path, vec2_t pos, vec2_t* out) {
    const path_point_t* p = &state.points[path->first];
    float best = 1e30f;
    for (int i = 0; i < path->num - 1; i++) {
        const vec2_t d = vm_sub(p[i + 1].pos, p[i].pos);
        const float t = sat(vm_dot(vm_sub(pos, p[i].pos), d) / fmaxf(vm_dot(d, d), 1e-4f));
        const vec2_t q = vm_lerp(p[i].pos, p[i + 1].pos, t);
        const float dist = vm_distance(pos, q);
        if (dist < best) {
            best = dist;
            *out = q;
        }
    }
    return best;
}

static int end_point(int path, int side) {
    return state.paths[path].first + (side == 0 ? 0 : state.paths[path].num - 1);
}

// The path which an end belongs to, or -1. The first one is the older one.
static int find_junction(int index, vec2_t end) {
    vec2_t pos;
    for (int i = 0; i < state.num_paths; i++) {
        if (i != index && closest_on_path(&state.paths[i], end, &pos) < 0.5f) {
            return i;
        }
    }
    return -1;
}

// away from the end
static vec2_t end_dir(int path, int side) {
    const int end = end_point(path, side), step = side == 0 ? 1 : -1;
    const int k = state.paths[path].num > 2 ? 2 : 1;
    return vm_normalize(vm_sub(state.points[end + k * step].pos, state.points[end].pos));
}

// Many roads consist of several paths. Returns the end (path * 2 + side) where this one continues, or -1.
static int find_partner(int path, int side) {
    const vec2_t pos = state.points[end_point(path, side)].pos;
    int best = -1;
    float best_turn = 0.2f;     // it doesn't go back
    for (int i = 0; i < state.num_paths; i++) {
        const path_t* other = &state.paths[i];
        const bool starts = vm_distance(state.points[end_point(i, 0)].pos, pos) < 1.0f;
        const bool ends = vm_distance(state.points[end_point(i, 1)].pos, pos) < 1.0f;
        vec2_t q;
        if (i == path) {
            continue;
        }
        if (!starts && !ends && closest_on_path(other, pos, &q) < 0.5f) {
            // a road which goes through
            return -1;
        }
        const float turn = starts || ends ? vm_dot(end_dir(path, side), end_dir(i, starts ? 0 : 1)) : 1.0f;
        if (turn < best_turn) {
            best_turn = turn;
            best = i * 2 + (starts ? 0 : 1);
        }
    }
    return best;
}

static void move_end(const path_t* path, bool last, vec2_t target) {
    path_point_t* p = &state.points[path->first];
    const vec2_t end = p[last ? path->num - 1 : 0].pos, move = vm_sub(target, end);
    for (int i = 0; i < path->num; i++) {
        const float t = smooth(40.0f, 0.0f, vm_distance(p[last ? path->num - 1 - i : i].pos, end));
        if (t <= 0.0f) {
            break;
        }
        vec2_t* pos = &p[last ? path->num - 1 - i : i].pos;
        *pos = vm_add(*pos, vm_mul(move, t));
    }
}

// one bend instead of a corner between two paths
static void round_node(int a, int b) {
    vec2_t run[2 * NODE_POINTS + 1];
    vec2_t* src[2 * NODE_POINTS + 1];
    const int ends[2] = { a, b };
    int num = 0, middle = 0;
    for (int k = 0; k < 2; k++) {
        const path_t* path = &state.paths[ends[k] / 2];
        const int first = end_point(ends[k] / 2, ends[k] & 1), step = (ends[k] & 1) == 0 ? 1 : -1;
        const int count = path->num - 1 < NODE_POINTS ? path->num - 1 : NODE_POINTS;
        middle = k == 0 ? count : middle;
        for (int i = k; i <= count; i++) {
            src[num++] = &state.points[first + step * (k == 0 ? count - i : i)].pos;
        }
    }
    for (int i = 0; i < num; i++) {
        run[i] = *src[i];
    }
    const bool is_street = state.paths[a / 2].is_street && state.paths[b / 2].is_street;
    smooth_points(run, num, 4);
    round_bends(run, num, is_street ? STREET_BEND : ROAD_BEND);
    for (int i = 0; i < num; i++) {
        *src[i] = run[i];
    }
    state.points[end_point(b / 2, b & 1)].pos = run[middle];
}

// The position on another road which is closest to an end, returns false if none is close.
static bool find_gap(int index, vec2_t end, vec2_t* out) {
    float best = GAP;
    // the end of another road is better than its side
    for (int i = 0; i < 2 * state.num_paths; i++) {
        const vec2_t pos = state.points[end_point(i / 2, i & 1)].pos;
        if (i / 2 != index && vm_distance(pos, end) < best) {
            best = vm_distance(pos, end);
            *out = pos;
        }
    }
    for (int i = 0; i < state.num_paths && best == GAP; i++) {
        if (i != index && closest_on_path(&state.paths[i], end, out) < GAP) {
            return true;
        }
    }
    return best < GAP;
}

static void close_gap(int index, int side) {
    vec2_t* end = &state.points[end_point(index, side)].pos;
    vec2_t pos;
    if (find_junction(index, *end) < 0 && find_gap(index, *end, &pos)) {
        *end = pos;
    }
}

// Some streets end on the other side of a river, but the next road doesn't start there.
static void cut_dead_end(int index, int side) {
    path_t* path = &state.paths[index];
    const stream_point_t* s = streams_points();
    const int end = end_point(index, side), step = side == 0 ? 1 : -1;
    vec2_t pos;
    if (find_junction(index, state.points[end].pos) >= 0 || find_gap(index, state.points[end].pos, &pos)) {
        return;
    }
    float len = 0.0f;
    for (int i = 0; i < path->num - 4 && len < DEAD_END; i++) {
        const vec2_t a = state.points[end + i * step].pos, b = state.points[end + (i + 1) * step].pos;
        len += vm_distance(a, b);
        for (int k = 0; k < state.num_paths * 2; k++) {
            const vec2_t start = state.points[end_point(k / 2, k & 1)].pos;
            if (k / 2 != index && line_distance(start, a, b) < 0.5f) {
                // another road starts here
                if (len < STUB) {
                    state.points[end + i * step].pos = start;
                    path->first += side == 0 ? i : 0;
                    path->num -= i;
                }
                return;
            }
        }
        for (int n = 0; n < streams_num_points() - 1; n++) {
            float t;
            if (vm_distancesq(s[n].pos, a) < 900.0f && vm_distancesq(s[n].pos, s[n + 1].pos) < 900.0f &&
                intersect(a, b, s[n].pos, s[n + 1].pos, &t)) {
                path->first += side == 0 ? i + 3 : 0;
                path->num -= i + 3;
                return;
            }
        }
    }
}

// The final course of all paths, with points in the same distance.
static void finish_courses(void) {
    static int junctions[MAX_PATHS][2], partners[MAX_PATHS][2];
    static path_point_t old[MAX_POINTS];
    static vec2_t run[MAX_POINTS];
    for (int i = 0; i < 2 * state.num_paths; i++) {
        cut_dead_end(i / 2, i & 1);
    }
    for (int i = 0; i < 2 * state.num_paths; i++) {
        close_gap(i / 2, i & 1);
    }
    for (int i = 0; i < 2 * state.num_paths; i++) {
        partners[i / 2][i & 1] = find_partner(i / 2, i & 1);
        junctions[i / 2][i & 1] = find_junction(i / 2, state.points[end_point(i / 2, i & 1)].pos);
    }
    for (int i = 0; i < 2 * state.num_paths; i++) {
        // both must agree
        int* partner = &partners[i / 2][i & 1];
        if (*partner >= 0 && partners[*partner / 2][*partner & 1] != i) {
            *partner = -1;
        }
    }
    turn_to_rivers();
    memcpy(old, state.points, (size_t)state.num_points * sizeof(path_point_t));
    state.num_points = 0;
    for (int i = 0; i < state.num_paths; i++) {
        path_t* path = &state.paths[i];
        const path_point_t* p = &old[path->first];
        float len = 0.0f;
        for (int j = 1; j < path->num; j++) {
            len += vm_distance(p[j].pos, p[j - 1].pos);
        }
        const int num = (int)fmaxf(ceilf(len / STEP), 2.0f) + 1;
        assert(state.num_points + num < MAX_POINTS);
        float start = 0.0f;
        for (int j = 0, k = 1; j < num; j++) {
            const float at = len * step01(j, num);
            float seg = vm_distance(p[k].pos, p[k - 1].pos);
            while (k < path->num - 1 && start + seg < at) {
                start += seg;
                k++;
                seg = vm_distance(p[k].pos, p[k - 1].pos);
            }
            run[j] = vm_lerp(p[k - 1].pos, p[k].pos, sat((at - start) / fmaxf(seg, 1e-3f)));
        }
        smooth_points(run, num, 4);
        round_bends(run, num, path->is_street ? STREET_BEND : ROAD_BEND);
        path->first = state.num_points;
        path->num = num;
        for (int j = 0; j < num; j++) {
            state.points[state.num_points++].pos = run[j];
        }
    }
    for (int i = 0; i < 2 * state.num_paths; i++) {
        if (partners[i / 2][i & 1] > i) {
            round_node(i, partners[i / 2][i & 1]);
        }
    }
    // the other paths have moved a bit
    for (int i = 0; i < 2 * state.num_paths; i++) {
        vec2_t pos;
        const int junction = junctions[i / 2][i & 1];
        const vec2_t end = state.points[end_point(i / 2, i & 1)].pos;
        if (partners[i / 2][i & 1] < 0 && junction >= 0 &&
            closest_on_path(&state.paths[junction], end, &pos) < JOIN_DIST) {
            move_end(&state.paths[i / 2], (i & 1) != 0, pos);
        }
    }
}

static void find_bridges(void) {
    const stream_point_t* points = streams_points();
    for (int i = 0; i < state.num_paths; i++) {
        const path_t* path = &state.paths[i];
        for (int j = path->first; j < path->first + path->num - 1; j++) {
            const vec2_t a = state.points[j].pos, b = state.points[j + 1].pos;
            for (int k = 0; k < streams_num() && is_water_near(a); k++) {
                const stream_t* s = streams_get(k);
                for (int n = s->first; n < s->first + s->num - 1; n++) {
                    if (fabsf(points[n].pos.x - a.x) < 40.0f && fabsf(points[n].pos.y - a.y) < 40.0f) {
                        add_bridge(a, b, &points[n], &points[n + 1], path->width);
                    }
                }
            }
        }
    }
}

static float path_slope(const path_t* path, int i) {
    const path_point_t* p = &state.points[path->first];
    const int a = i > 4 ? i - 4 : 0, b = i + 4 < path->num ? i + 4 : path->num - 1;
    const float ha = heightmap_sample(p[a].pos.x, p[a].pos.y), hb = heightmap_sample(p[b].pos.x, p[b].pos.y);
    return fabsf(hb - ha) / fmaxf(vm_distance(p[a].pos, p[b].pos), 1.0f);
}

static bool is_blocked(vec2_t p) {
    return state.blocked[cell_at(p)] != 0;
}

static bool is_near_stream(vec2_t p) {
    return ground_info(p.x, p.y).stream < GROUND_FAR;
}

// When a road on a slope became too bad, people made a new one beside it.
static void add_tracks(void) {
    static vec2_t run[PATHS_MAX_POINTS];
    const int num_paths = state.num_paths;
    for (int i = 0; i < num_paths; i++) {
        const path_t path = state.paths[i];
        int num = 0;
        for (int j = 1; j < path.num - 1 && path.tracks; j++) {
            const path_point_t* p = &state.points[path.first + j];
            const vec2_t dir = vm_normalize(vm_sub(p[1].pos, p[-1].pos));
            const float dist = 1.9f * path.width * ((i & 1) ? 1.0f : -1.0f);
            const vec2_t q = vec2(p->pos.x + dir.y * dist, p->pos.y - dir.x * dist);
            // not directly at a wall
            const bool good = path_slope(&path, j) > 0.05f && !is_near_stream(p->pos) && num < PATHS_MAX_POINTS &&
                              !is_blocked(p->pos) && !is_blocked(vm_lerp(p->pos, q, 2.5f));
            if (good) {
                run[num++] = q;
            }
            if (!good || j == path.num - 2) {
                if (num >= MIN_TRACKS) {
                    // the ends are on the road
                    run[0] = p[-num].pos;
                    run[num - 1] = p[-1].pos;
                    smooth_points(run, num, 12);
                    add_path(run, num, (path_t){
                        .width = 0.55f * path.width, .hollow = 0.8f * path.hollow, .is_track = true,
                    });
                }
                num = 0;
            }
        }
    }
}

static void dig_hollow_way(const path_t* path) {
    static float depth[PATHS_MAX_POINTS * MIN_SUBDIV];
    path_point_t* p = &state.points[path->first];
    const int num = path->num < COUNTOF(depth) ? path->num : COUNTOF(depth);
    for (int i = 0; i < num; i++) {
        const bool end = i < 6 || i > num - 7;
        depth[i] = end || is_near_stream(p[i].pos) ? 0.0f : path->hollow * smooth(0.04f, 0.10f, path_slope(path, i));
    }
    for (int pass = 0; pass < 32; pass++) {
        for (int i = 1; i < num - 1; i++) {
            depth[i] = 0.25f * (depth[i - 1] + depth[i + 1]) + 0.5f * depth[i];
        }
    }
    for (int i = 0; i < num; i++) {
        p[i].height -= depth[i];
    }
}

void paths_finish(void) {
    finish_courses();
    add_tracks();
    find_bridges();
    for (int i = 0; i < state.num_paths; i++) {
        const path_t* path = &state.paths[i];
        path_point_t* p = &state.points[path->first];
        for (int j = 0; j < path->num; j++) {
            p[j].height = heightmap_sample(p[j].pos.x, p[j].pos.y);
        }
        for (int pass = 0; pass < 40; pass++) {
            for (int j = 1; j < path->num - 1; j++) {
                p[j].height = 0.25f * (p[j - 1].height + p[j + 1].height) + 0.5f * p[j].height;
            }
        }
        if (path->hollow > 0.0f) {
            dig_hollow_way(path);
        }
        // ramps up to the bridges, they are higher than the banks
        for (int k = 0; k < state.num_bridges; k++) {
            const bridge_t* b = &state.bridges[k];
            for (int j = 0; j < path->num; j++) {
                const float d = vm_distance(b->pos, p[j].pos) - 0.5f * b->span;
                p[j].height = mix(p[j].height, b->height, smooth(22.0f, 4.0f, d));
            }
        }
    }
    // after all paths are complete, because the code above looks at the ground
    for (int i = 0; i < state.num_paths; i++) {
        const path_t* path = &state.paths[i];
        const path_point_t* p = &state.points[path->first];
        // two points are enough where it's straight
        for (int j = 0, next = 1; j < path->num - 1; j = next, next++) {
            const vec2_t dir = vm_normalize(vm_sub(p[next].pos, p[j].pos));
            while (next < path->num - 1 && next - j < 3 &&
                   vm_dot(dir, vm_normalize(vm_sub(p[next + 1].pos, p[next].pos))) > 0.997f) {
                next++;
            }
            ground_add(&(ground_feature_t){
                .type = GROUND_ROAD,
                .a = p[j].pos,
                .b = p[next].pos,
                .ha = p[j].height,
                .hb = p[next].height,
                .radius = 0.5f * path->width,
                .falloff = 5.0f,
                .wear = path->is_street ? 0.6f : 1.0f,
            });
        }
    }
}

int paths_num(void) {
    return state.num_paths;
}

const path_t* paths_get(int index) {
    return &state.paths[index];
}

const path_point_t* paths_points(void) {
    return state.points;
}

int paths_num_bridges(void) {
    return state.num_bridges;
}

const bridge_t* paths_bridge(int index) {
    return &state.bridges[index];
}

void paths_free_temp(void) {
    free(state.height);
    free(state.stream);
    free(state.bridge);
    free(state.beside);
    free(state.used);
    free(state.blocked);
    free(state.corridor);
    free(state.cost);
    free(state.prev);
    state.height = 0;
    state.stream = state.used = state.beside = state.blocked = state.corridor = 0;
    state.cost = state.bridge = 0;
    state.prev = 0;
}
