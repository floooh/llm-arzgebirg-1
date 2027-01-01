// LLM maintained
//
// Creates the network of streets, roads and paths, and the places of the bridges. This happens in two parts: first,
// each road is searched on a coarse grid with cells of 20 m. When all of them are known, they get their final shape.
//
// The search, paths_find():
//
// 1. It's an A* search for the cheapest way over the grid, with 16 directions. A meter on flat ground costs 1. It costs
//    more on a slope, far away from the known course of the road, and beside another road. Crossing a stream costs as
//    much as a long detour, and even more next to an existing bridge or above a confluence. A meter on an existing road
//    costs less than half, so roads join each other.
// 2. Only the parts of the result which don't exist yet become new paths. So one road can consist of several paths, and
//    the order of the calls matters: later roads use the older ones.
//
// The final shape, paths_finish():
//
// 1. Ends are cleaned up: cut_dead_end() removes useless ends, close_gap() connects the ones which nearly touch another
//    road.
// 2. Course, finish_chain(): paths which continue each other are handled together, as one line with a point every 4 m.
//    crossings.c makes it straight at the bridges, and round_bends() makes the bends wide enough for a cart. Then the
//    ends which join another road are moved to it, because it has a new course now, too.
// 3. add_tracks() adds more tracks beside some roads on slopes.
// 4. Height: the one of the terrain, but smoothed. Old roads are worn into the ground (dig_hollow_way()), and some
//    places have a fixed height (apply_heights()).
// 5. find_bridges() puts a bridge where a path crosses a stream. The road goes up or down to it (add_ramps()).
// 6. limit_grade() makes steep parts less steep, and join_heights() gives a junction the same height on both roads.
// 7. All roads change the ground, and add_approaches() fills it up behind the ends of the bridges.
//
#include <assert.h>
#include <stdlib.h>
#include <string.h>
#include "world/paths.h"
#include "world/impl/paths_internal.h"
#include "world/world.h"
#include "world/heightmap.h"
#include "world/ground.h"
#include "world/streams.h"
#include "world/impl/crossings.h"
#include "world/impl/ground_internal.h"
#include "procgen/building.h"
#include "base/priority_queue.h"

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
#define STEP (4.0f)                 // distance between the final points
#define ROAD_BEND (16.0f)           // smallest radius of a bend: a cart with four oxen needs a lot of space
#define STREET_BEND (8.0f)
#define COURSE_PASSES (4)
#define MIN_TRACKS (18)             // number of points
#define MAX_GRADE (0.16f)           // of the final road, the ground is cut or filled for it
#define MAX_PATH_GRADE (0.18f)      // people can climb better than carts
#define MAX_CUT (3.0f)              // but not more than this
#define RAMP (24.0f)                // from the road to a bridge
#define MAX_LIFT (1.6f)             // of a bridge between high banks
#define STONE_WIDTH (4.7f)          // with the parapets
#define MAX_HEIGHTS (8)
#define HEIGHT_REACH (45.0f)        // around a fixed height
#define APPROACH (7.0f)             // the ground is as high as the bridge behind its ends

static struct {
    path_t paths[MAX_PATHS];
    int num_paths;
    path_point_t points[MAX_POINTS];
    bool fixed[MAX_POINTS];         // the straight parts at bridges
    int num_points;
    bridge_t bridges[MAX_BRIDGES];
    int num_bridges;
    path_point_t heights[MAX_HEIGHTS];      // see paths_set_height()
    int num_heights;
    vec2_t stone_bridge;
    bool has_stone_bridge;
    float* height;                  // these are N x N
    uint8_t* stream;                // width of a stream in decimeters
    float* bridge;                  // factor for the cost of a new bridge
    uint8_t* used;                  // there is a path
    uint8_t* beside;                // close to a cell which is used
    uint8_t* blocked;               // see paths_block()
    uint8_t* corridor;              // distance to the known course in meters
    float* cost;                    // of the best way from the goal to this cell, only during a search
    int* prev;                      // the cell before it on this way
} state;

// Center of a cell in world space.
static vec2_t cell_pos(int cell) {
    return vec2(((float)(cell % N) + 0.5f) * CELL - WORLD_HALF, ((float)(cell / N) + 0.5f) * CELL - WORLD_HALF);
}

// The cell at a position, or the closest one when it is outside of the map.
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

// For around(): a new bridge is more expensive here.
static void mark_bridge(int cell) {
    state.bridge[cell] = BRIDGE_NEAR;
}

// For around(): a new road is more expensive here, if it only runs beside the old one.
static void mark_beside(int cell) {
    state.beside[cell] = 1;
}

// Marks a cell of a path, and what this means for the cells around it. In a stream, this is a bridge.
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

// Makes bridges more expensive on the first part of a stream above this point, for the place where two streams meet.
static void mark_confluence(const stream_t* s, int index, float factor) {
    const stream_point_t* p = streams_points();
    const vec2_t start = p[index].pos;
    // not the point itself, the bridge can be there
    for (int i = index + 1; i < s->first + s->num && vm_distance(p[i].pos, start) < CONFLUENCE_DIST; i++) {
        float* f = &state.bridge[cell_at(p[i].pos)];
        *f = fmaxf(*f, factor);
    }
}

// Draws all streams into the grid, and marks the places where they meet.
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

// Allocates the grid, and fills in what is known before the first search: the terrain and the streams.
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

// The directions of the search. The ones like a knight in chess make the paths less angular.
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

// Calculates how far each cell is away from the known course. A free road has none, so it's 0 everywhere.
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

// The cost of the water between two cells, 0 if there is none.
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

// Finds the cheapest way between two positions with A*, see the start of this file for the costs. Returns the number of
// cells. The estimate for the rest of the way is the straight line with the lowest cost, so it's never too high.
static int search(vec2_t from, vec2_t to, int* cells, int max_cells) {
    const int start = cell_at(from), goal = cell_at(to);
    for (int i = 0; i < N * N; i++) {
        state.cost[i] = 1e30f;
        state.prev[i] = -1;
    }
    priority_queue_t queue = { 0 };
    // searches from the goal to the start, so that the result is in the right order
    state.cost[goal] = 0.0f;
    priority_queue_push(&queue, 0.0f, goal);
    const vec2_t target = cell_pos(start);
    const float min_cost = 0.45f;       // must not be higher than the lowest cost per meter
    while (queue.num > 0) {
        const int cell = priority_queue_pop(&queue).value;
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
                priority_queue_push(&queue, total + min_cost * vm_distance(target, cell_pos(next)), next);
            }
        }
    }
    priority_queue_free(&queue);
    int num = 0;
    for (int cell = start; cell != -1 && num < max_cells; cell = state.prev[cell]) {
        cells[num++] = cell;
    }
    return num;
}

// The closest point of all existing paths, or the position itself if none is near.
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

// A smooth curve through all points, this is the part from b to c for t from 0 to 1.
static vec2_t catmull_rom(vec2_t a, vec2_t b, vec2_t c, vec2_t d, float t) {
    const float t2 = t * t, t3 = t2 * t;
    const float wa = -0.5f * t3 + t2 - 0.5f * t, wb = 1.5f * t3 - 2.5f * t2 + 1.0f;
    const float wc = -1.5f * t3 + 2.0f * t2 + 0.5f * t, wd = 0.5f * t3 - 0.5f * t2;
    return vec2(wa * a.x + wb * b.x + wc * c.x + wd * d.x, wa * a.y + wb * b.y + wc * c.y + wd * d.y);
}

// Adds a path to the list, as a smooth curve through these points. 'desc' has its properties. The points aren't the
// final ones, see finish_courses().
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

// Adds a street with a known course, without a search.
void paths_add_street(const vec2_t* points, int num, float width) {
    add_path(points, num, (path_t){ .width = width, .is_street = true });
}

// Moves each point towards the middle of its neighbours. The first and the last one stay where they are.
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

// Finds the cells of a whole road, returns their number. The known course is only a hint for a single search, but a
// free road goes through all of its points, with a search between each two of them.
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

// Finds the way for a road, and adds the parts which don't exist yet as new paths. Each new part starts and ends at the
// existing road which it leaves or joins. 'out' is the whole way, returns the number of its points.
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

// New roads avoid the inside of this polygon. Existing ones can still be used, for instance through a gate.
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

// If there's a stream in this cell or next to it. A quick test, there are too many points of streams to look at all of
// them.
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

// If the line from a to b crosses the one from c to d. 't' is the position on the first one, from 0 to 1.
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

// Remembers a height for apply_heights().
void paths_set_height(vec2_t pos, float height) {
    assert(state.num_heights < MAX_HEIGHTS);
    state.heights[state.num_heights++] = (path_point_t){ .pos = pos, .height = height };
}

// Remembers the place of the stone bridge for add_bridge().
void paths_stone_bridge(vec2_t pos) {
    state.stone_bridge = pos;
    state.has_stone_bridge = true;
}

// Makes bends wider until a cart can follow them: where the direction changes too much for the radius, the point moves
// towards the middle of its neighbours. This is repeated, because it makes the bend next to it narrower.
static void round_bends(vec2_t* p, const bool* fixed, const float* radius, int num) {
    for (int pass = 0; pass < 300; pass++) {
        bool done = true;
        for (int i = 1; i < num - 1; i++) {
            if (fixed[i]) {
                continue;
            }
            const vec2_t a = vm_sub(p[i], p[i - 1]), b = vm_sub(p[i + 1], p[i]);
            const float angle = fabsf(atan2f(a.x * b.y - a.y * b.x, vm_dot(a, b)));
            if (angle > 0.5f * (vm_length(a) + vm_length(b)) / radius[i]) {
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

// If there's a stream between two positions. Points which are far away from each other belong to different streams.
static bool is_crossing_water(vec2_t a, vec2_t b) {
    const stream_point_t* s = streams_points();
    for (int i = 0; i < streams_num_points() - 1; i++) {
        float t;
        if (fabsf(s[i].pos.x - a.x) < JOIN_DIST && fabsf(s[i].pos.y - a.y) < JOIN_DIST &&
            vm_distancesq(s[i].pos, s[i + 1].pos) < 900.0f && intersect(a, b, s[i].pos, s[i + 1].pos, &t)) {
            return true;
        }
    }
    return false;
}

// Where a road ends at another one: at the closest position, but not on a bridge, and not on the other side of the
// river. 'pos' is the end, 'from' a point of the same road before it. Returns false if there is no such place.
static bool find_end(const path_t* path, vec2_t pos, vec2_t from, vec2_t* out) {
    const path_point_t* p = &state.points[path->first];
    float best = JOIN_DIST;
    bool found = false;
    for (int i = 0; i < path->num - 1; i++) {
        if (state.fixed[path->first + i] || state.fixed[path->first + i + 1]) {
            continue;
        }
        const vec2_t d = vm_sub(p[i + 1].pos, p[i].pos);
        const float t = sat(vm_dot(vm_sub(pos, p[i].pos), d) / fmaxf(vm_dot(d, d), 1e-4f));
        const vec2_t q = vm_lerp(p[i].pos, p[i + 1].pos, t);
        const float dist = vm_distance(pos, q);
        if (dist < best && !is_crossing_water(from, q)) {
            best = dist;
            found = true;
            *out = q;
        }
    }
    return found;
}

// Index of the first (side 0) or the last point (side 1) of a path.
static int end_point(int path, int side) {
    return state.paths[path].first + (side == 0 ? 0 : state.paths[path].num - 1);
}

// The path which an end touches, or -1. The first one is the older one.
static int find_junction(int index, vec2_t end) {
    vec2_t pos;
    for (int i = 0; i < state.num_paths; i++) {
        if (i != index && closest_on_path(&state.paths[i], end, &pos) < 0.5f) {
            return i;
        }
    }
    return -1;
}

// Direction of a path at one of its ends, away from the end.
static vec2_t end_dir(int path, int side) {
    const int end = end_point(path, side), step = side == 0 ? 1 : -1;
    const int k = state.paths[path].num > 2 ? 2 : 1;
    return vm_normalize(vm_sub(state.points[end + k * step].pos, state.points[end].pos));
}

// Many roads consist of several paths. Returns the end (path * 2 + side) where this one continues, or -1. If several
// paths end here, it's the one which goes straight on.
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

// Moves one end of a path to a new position. The points up to 40 m from it move along, less and less with the distance,
// but the ones at a bridge stay where they are.
static void move_end(const path_t* path, bool last, vec2_t target) {
    path_point_t* p = &state.points[path->first];
    const vec2_t end = p[last ? path->num - 1 : 0].pos, move = vm_sub(target, end);
    for (int i = 0; i < path->num; i++) {
        const float t = smooth(40.0f, 0.0f, vm_distance(p[last ? path->num - 1 - i : i].pos, end));
        if (t <= 0.0f) {
            break;
        }
        const int k = last ? path->num - 1 - i : i;
        if (i > 0 && state.fixed[path->first + k]) {
            break;
        }
        p[k].pos = vm_add(p[k].pos, vm_mul(move, t));
    }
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

// Connects an end with another road, if it nearly touches it.
static void close_gap(int index, int side) {
    vec2_t* end = &state.points[end_point(index, side)].pos;
    vec2_t pos;
    if (find_junction(index, *end) < 0 && find_gap(index, *end, &pos)) {
        *end = pos;
    }
}

// Some streets end on the other side of a river, but the next road doesn't start there. Then the street ends in front
// of the river instead. A short end behind the start of another road is also removed.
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

// Several paths as a single line, for finish_chain(). 'line' are the old points, 'run' the new ones.
typedef struct {
    vec2_t line[MAX_POINTS], run[MAX_POINTS];
    float width[MAX_POINTS], radius[MAX_POINTS];
    bool fixed[MAX_POINTS];
} chain_t;

// Paths which continue each other get their final course together, with points in the same distance. 'end' is where it
// starts: path * 2 + side.
static void finish_chain(int end, int (*partners)[2], bool* done, const path_point_t* old) {
    chain_t* chain = malloc(sizeof(chain_t));
    vec2_t *line = chain->line, *run = chain->run;
    float *width = chain->width, *radius = chain->radius;
    bool* fixed = chain->fixed;
    struct { int end, node; float len; } parts[MAX_PATHS];
    int num_parts = 0, num_line = 0;
    float len = 0.0f;
    // put the old points of all paths into one line
    while (end >= 0 && !done[end / 2]) {
        const path_t* path = &state.paths[end / 2];
        const bool back = (end & 1) != 0;
        done[end / 2] = true;
        // the first point is the last one of the path before
        for (int j = num_parts > 0 ? 1 : 0; j < path->num; j++) {
            line[num_line] = old[path->first + (back ? path->num - 1 - j : j)].pos;
            len += num_line > 0 ? vm_distance(line[num_line - 1], line[num_line]) : 0.0f;
            num_line++;
        }
        parts[num_parts].end = end;
        parts[num_parts++].len = len;
        end = partners[end / 2][back ? 0 : 1];
    }
    assert(num_line >= 2);
    const int num = (int)ceilf(len / STEP) + 1 + 2 * num_parts;
    assert(num <= MAX_POINTS);
    // new points in the same distance
    float start = 0.0f;
    for (int j = 0, k = 1; j < num; j++) {
        const float at = len * step01(j, num);
        float seg = vm_distance(line[k], line[k - 1]);
        while (k < num_line - 1 && start + seg < at) {
            start += seg;
            k++;
            seg = vm_distance(line[k], line[k - 1]);
        }
        run[j] = vm_lerp(line[k - 1], line[k], sat((at - start) / fmaxf(seg, 1e-3f)));
        fixed[j] = false;
    }
    // where each path ends in the new line
    for (int k = 0, first = 0; k < num_parts; k++) {
        const path_t* path = &state.paths[parts[k].end / 2];
        // at least three points for each path
        const int node = (int)(parts[k].len / len * (float)(num - 1) + 0.5f);
        parts[k].node = k == num_parts - 1 ? num - 1 : clampi(node, first + 2, num - 1 - 2 * (num_parts - 1 - k));
        for (int j = first; j <= parts[k].node; j++) {
            width[j] = path->width;
            radius[j] = path->is_street ? STREET_BEND : ROAD_BEND;
        }
        first = parts[k].node;
    }
    smooth_points(run, num, 4);
    // each step changes the result of the other one
    for (int pass = 0; pass < COURSE_PASSES; pass++) {
        crossings_straighten(&(course_t){ .points = run, .fixed = fixed, .width = width, .num = num });
        round_bends(run, fixed, radius, num);
    }
    // divide it into the paths again
    for (int k = 0, first = 0; k < num_parts; k++) {
        path_t* path = &state.paths[parts[k].end / 2];
        const bool back = (parts[k].end & 1) != 0;
        path->first = state.num_points;
        path->num = parts[k].node - first + 1;
        assert(state.num_points + path->num < MAX_POINTS);
        for (int j = 0; j < path->num; j++) {
            const int src = back ? parts[k].node - j : first + j;
            state.fixed[state.num_points] = fixed[src];
            state.points[state.num_points++].pos = run[src];
        }
        first = parts[k].node;
    }
    free(chain);
}

// The final course of all paths, with points in the same distance. The connections between the paths are found first,
// because the paths don't touch each other anymore when they have moved.
static void finish_courses(void) {
    static int junctions[MAX_PATHS][2], partners[MAX_PATHS][2];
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
    const size_t size = (size_t)state.num_points * sizeof(path_point_t);
    path_point_t* old = malloc(size);
    memcpy(old, state.points, size);
    state.num_points = 0;
    static bool done[MAX_PATHS];
    // first the ones which start at an end, then the ones which are a circle
    for (int i = 0; i < 4 * state.num_paths; i++) {
        const int end = i % (2 * state.num_paths);
        if (!done[end / 2] && (partners[end / 2][end & 1] < 0 || i != end)) {
            finish_chain(end, partners, done, old);
        }
    }
    free(old);
    // the other paths have moved a bit
    for (int i = 0; i < 2 * state.num_paths; i++) {
        vec2_t pos;
        const path_t* path = &state.paths[i / 2];
        const int junction = junctions[i / 2][i & 1], end = end_point(i / 2, i & 1);
        const int inside = (path->num - 1 < 4 ? path->num - 1 : 4) * ((i & 1) == 0 ? 1 : -1);
        if (partners[i / 2][i & 1] < 0 && junction >= 0 &&
            find_end(&state.paths[junction], state.points[end].pos, state.points[end + inside].pos, &pos)) {
            move_end(path, (i & 1) != 0, pos);
        }
    }
}

// How steep the terrain is along a path at one of its points, measured over about 30 m.
static float path_slope(const path_t* path, int i) {
    const path_point_t* p = &state.points[path->first];
    const int a = i > 4 ? i - 4 : 0, b = i + 4 < path->num ? i + 4 : path->num - 1;
    const float ha = heightmap_sample(p[a].pos.x, p[a].pos.y);
    const float hb = heightmap_sample(p[b].pos.x, p[b].pos.y);
    return fabsf(hb - ha) / fmaxf(vm_distance(p[a].pos, p[b].pos), 1.0f);
}

// If this is inside of a polygon from paths_block().
static bool is_blocked(vec2_t p) {
    return state.blocked[cell_at(p)] != 0;
}

// If the ground is changed by a stream here.
static bool is_near_stream(vec2_t p) {
    return ground_info(p.x, p.y).stream < GROUND_FAR;
}

// When a road on a slope became too bad, people made a new one beside it. These tracks are paths of their own, narrower
// than the road, and both ends are on it. Only for roads with .tracks.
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

// Lowers a road where it's steep: carts and rain have worn it into the ground. Not at its ends and next to streams.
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

// Adds a bridge at 'pos', where a path crosses the stream between s[0] and s[1]. 'index' is the first point of the path
// behind this place.
static void add_bridge(const path_t* path, int index, const stream_point_t* s, vec2_t pos) {
    const path_point_t* p = &state.points[path->first];
    const bool is_stone = state.has_stone_bridge && vm_distance(pos, state.stone_bridge) < 60.0f;
    const vec2_t dir = vm_normalize(vm_sub(p[index].pos, p[index - 1].pos));
    const vec2_t flow = vm_normalize(vm_sub(s[1].pos, s->pos));
    const float cross = fmaxf(0.45f, fabsf(dir.x * flow.y - dir.y * flow.x));
    bridge_t bridge = {
        .pos = pos,
        .dir = dir,
        .water = s->level,
        .span = s->width / cross + 2.0f * (is_stone ? STONE_BANK : CROSSING_BANK),
        .width = is_stone ? STONE_WIDTH : path->width + 0.6f,
        .is_stone = is_stone,
        .upstream = vm_dot(vec2(-dir.y, dir.x), flow) > 0.0f ? 1.0f : -1.0f,
    };
    // higher above the water where the road is high on both sides
    const int reach = (int)((0.5f * bridge.span + APPROACH) / STEP) + 1;
    const float road = fminf(
        p[clampi(index - 1 - reach, 0, path->num - 1)].height, p[clampi(index + reach, 0, path->num - 1)].height
    );
    // the road on the stone bridge is almost level, so its ends must be high enough for the arches
    const float low = s->level + (is_stone ? 2.6f : 1.1f + 0.08f * fminf(s->width, 8.0f));
    bridge.height = vm_clamp(road, low, low + (is_stone ? 0.3f : 1.0f) * MAX_LIFT);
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
    if (state.num_bridges < MAX_BRIDGES) {
        state.bridges[state.num_bridges++] = bridge;
    }
}

// Adds a bridge at each place where a path crosses a stream.
static void find_bridges(void) {
    const stream_point_t* s = streams_points();
    for (int i = 0; i < state.num_paths; i++) {
        const path_t* path = &state.paths[i];
        const path_point_t* p = &state.points[path->first];
        for (int j = 0; j < path->num - 1; j++) {
            const int num = is_water_near(p[j].pos) ? streams_num_points() - 1 : 0;
            for (int n = 0; n < num; n++) {
                float t;
                if (fabsf(s[n].pos.x - p[j].pos.x) < 40.0f && fabsf(s[n].pos.y - p[j].pos.y) < 40.0f &&
                    vm_distancesq(s[n].pos, s[n + 1].pos) < 900.0f && !crossings_is_mouth(n) &&
                    intersect(p[j].pos, p[j + 1].pos, s[n].pos, s[n + 1].pos, &t)) {
                    add_bridge(path, j + 1, &s[n], vm_lerp(p[j].pos, p[j + 1].pos, t));
                }
            }
        }
    }
}

// Changes the height of a path around each bridge, so that it has the same height as the bridge at its ends.
static void add_ramps(const path_t* path) {
    path_point_t* p = &state.points[path->first];
    for (int k = 0; k < state.num_bridges; k++) {
        const bridge_t* b = &state.bridges[k];
        for (int j = 0; j < path->num; j++) {
            const float d = vm_distance(b->pos, p[j].pos) - 0.5f * b->span;
            p[j].height = mix(p[j].height, b->height, smooth(RAMP, 3.0f, d));
        }
    }
}

// If this position is on a bridge, or directly in front of it.
static bool is_on_bridge(vec2_t p) {
    for (int k = 0; k < state.num_bridges; k++) {
        if (vm_distance(state.bridges[k].pos, p) < 0.5f * state.bridges[k].span + 2.0f) {
            return true;
        }
    }
    return false;
}

// People have cut a road into a steep slope, or made a dam. Where the road is too steep between two points, both move
// towards each other, until it's good everywhere or the cut is too deep. The ends and bridges stay at their height.
static void limit_grade(const path_t* path) {
    const int num = path->num;
    assert(num >= 2);
    bool* fixed = malloc((size_t)num * sizeof(bool));
    float* natural = malloc((size_t)num * sizeof(float));
    path_point_t* p = &state.points[path->first];
    for (int j = 0; j < num; j++) {
        fixed[j] = j == 0 || j == num - 1 || is_on_bridge(p[j].pos);
        natural[j] = p[j].height;
    }
    const float grade = path->width < 2.6f ? MAX_PATH_GRADE : MAX_GRADE;
    bool changed = true;
    for (int pass = 0; pass < 200 && changed; pass++) {
        changed = false;
        for (int j = 0; j < num - 1; j++) {
            const float rise = p[j + 1].height - p[j].height, max = grade * vm_distance(p[j].pos, p[j + 1].pos);
            const float move = 0.5f * (rise - vm_clamp(rise, -max, max));
            if (move == 0.0f) {
                continue;
            }
            changed = true;
            if (!fixed[j]) {
                p[j].height = vm_clamp(p[j].height + move, natural[j] - MAX_CUT, natural[j] + MAX_CUT);
            }
            if (!fixed[j + 1]) {
                p[j + 1].height = vm_clamp(p[j + 1].height - move, natural[j + 1] - MAX_CUT, natural[j + 1] + MAX_CUT);
            }
        }
    }
    free(natural);
    free(fixed);
}

// Both ends of a path get the height of the road which they join.
static void join_heights(int index) {
    for (int side = 0; side < 2; side++) {
        path_point_t* end = &state.points[end_point(index, side)];
        const int junction = find_junction(index, end->pos);
        const path_t* other = junction >= 0 ? &state.paths[junction] : 0;
        for (int i = 0; other && i < other->num - 1; i++) {
            const path_point_t* p = &state.points[other->first + i];
            if (line_distance(end->pos, p[0].pos, p[1].pos) < 0.5f) {
                const float len = fmaxf(vm_distance(p[0].pos, p[1].pos), 1e-3f);
                end->height = mix(p[0].height, p[1].height, sat(vm_distance(p[0].pos, end->pos) / len));
                break;
            }
        }
    }
}

// The banks of a river are lower than the road. Behind both ends of a bridge, the ground is filled up, from the height
// of the bridge to the height of the road.
static void add_approaches(void) {
    for (int k = 0; k < state.num_bridges; k++) {
        const bridge_t* b = &state.bridges[k];
        for (int side = -1; side <= 1; side += 2) {
            const float s = (float)side, start = 0.5f * b->span - 0.4f;
            const vec2_t a = vm_add(b->pos, vm_mul(b->dir, s * start));
            const vec2_t c = vm_add(b->pos, vm_mul(b->dir, s * (start + APPROACH)));
            float height = b->height, best = 1e6f;
            for (int i = 0; i < state.num_points; i++) {
                const float dist = vm_distance(state.points[i].pos, c);
                if (dist < best) {
                    best = dist;
                    height = state.points[i].height;
                }
            }
            ground_add(&(ground_feature_t){
                .type = GROUND_DAM, .a = a, .b = c, .ha = b->height - 0.03f, .hb = best < 6.0f ? height : b->height,
                .radius = 0.5f * b->width + 0.2f, .falloff = 2.6f,
            });
        }
    }
}

// Changes the height of a path around the places from paths_set_height(), if it goes through them.
static void apply_heights(const path_t* path) {
    path_point_t* p = &state.points[path->first];
    for (int i = 0; i < state.num_heights; i++) {
        const path_point_t* fix = &state.heights[i];
        vec2_t pos;
        const bool hit = closest_on_path(path, fix->pos, &pos) < 2.0f;
        for (int j = 0; hit && j < path->num; j++) {
            p[j].height = mix(p[j].height, fix->height, smooth(HEIGHT_REACH, 3.0f, vm_distance(p[j].pos, fix->pos)));
        }
    }
}

// Gives all paths their final course and height, finds the bridges, and changes the ground. The steps are described at
// the start of this file.
void paths_finish(void) {
    crossings_init();
    finish_courses();
    add_tracks();
    for (int i = 0; i < state.num_paths; i++) {
        const path_t* path = &state.paths[i];
        path_point_t* p = &state.points[path->first];
        for (int j = 0; j < path->num; j++) {
            p[j].height = heightmap_sample(p[j].pos.x, p[j].pos.y);
        }
        // a road doesn't follow each bump
        for (int pass = 0; pass < 40; pass++) {
            for (int j = 1; j < path->num - 1; j++) {
                p[j].height = 0.25f * (p[j - 1].height + p[j + 1].height) + 0.5f * p[j].height;
            }
        }
        if (path->hollow > 0.0f) {
            dig_hollow_way(path);
        }
        apply_heights(path);
    }
    find_bridges();
    crossings_free();
    for (int i = 0; i < state.num_paths; i++) {
        add_ramps(&state.paths[i]);
        limit_grade(&state.paths[i]);
    }
    for (int i = 0; i < state.num_paths; i++) {
        join_heights(i);
        limit_grade(&state.paths[i]);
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
    add_approaches();
}

// Number of paths, also the additional tracks.
int paths_num(void) {
    return state.num_paths;
}

// One of the paths, its points are in paths_points().
const path_t* paths_get(int index) {
    return &state.paths[index];
}

// The points of all paths.
const path_point_t* paths_points(void) {
    return state.points;
}

// Number of bridges, only after paths_finish().
int paths_num_bridges(void) {
    return state.num_bridges;
}

// One of the bridges.
const bridge_t* paths_bridge(int index) {
    return &state.bridges[index];
}

// Frees the grid, it's only needed while the world is created.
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
