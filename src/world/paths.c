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
#define MAX_POINTS (32 * 1024)
#define MAX_BRIDGES (256)
#define MIN_SUBDIV (3)
#define POINT_DIST (8.0f)
#define MAX_SLOPE (0.12f)           // steeper paths become a lot more expensive
#define CORRIDOR (160.0f)           // how far away from the known course a path can be
#define JOIN_DIST (60.0f)
#define MIN_TRACKS (9)              // number of points

static struct {
    path_t paths[MAX_PATHS];
    int num_paths;
    path_point_t points[MAX_POINTS];
    int num_points;
    bridge_t bridges[MAX_BRIDGES];
    int num_bridges;
    float* height;                  // these are N x N
    uint8_t* stream;                // width of a stream in decimeters
    uint8_t* used;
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

void paths_init(void) {
    state.height = malloc(N * N * sizeof(float));
    state.stream = calloc(N * N, 1);
    state.used = calloc(N * N, 1);
    state.blocked = calloc(N * N, 1);
    state.corridor = malloc(N * N);
    state.cost = malloc(N * N * sizeof(float));
    state.prev = malloc(N * N * sizeof(int));
    for (int i = 0; i < N * N; i++) {
        const vec2_t p = cell_pos(i);
        state.height[i] = heightmap_sample(p.x, p.y);
    }
    const stream_point_t* points = streams_points();
    for (int i = 0; i < streams_num_points(); i++) {
        uint8_t* s = &state.stream[cell_at(points[i].pos)];
        *s = (uint8_t)fmaxf(*s, fminf(points[i].width * 10.0f, 255.0f));
    }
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
                cost += (float)state.stream[next] * 1.6f + (state.blocked[next] ? 30.0f * len : 0.0f);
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
        const int subdiv = (int)fmaxf(MIN_SUBDIV, vm_distance(points[i], points[i + 1]) / POINT_DIST);
        assert(state.num_points + subdiv < MAX_POINTS);
        for (int j = 0; j < subdiv; j++) {
            const vec2_t p = catmull_rom(a, points[i], points[i + 1], d, (float)j / (float)subdiv);
            state.points[state.num_points++].pos = p;
            state.used[cell_at(p)] = 1;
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
        state.used[cells[i]] = 1;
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
    state.bridges[state.num_bridges++] = (bridge_t){
        .pos = vm_lerp(a, b, t),
        .dir = dir,
        .height = s0->level + 1.1f + 0.08f * s0->width,
        .span = s0->width / cross + 3.0f,
        .width = width + 0.6f,
    };
}

static void find_bridges(void) {
    const stream_point_t* points = streams_points();
    for (int i = 0; i < state.num_paths; i++) {
        const path_t* path = &state.paths[i];
        for (int j = path->first; j < path->first + path->num - 1; j++) {
            const vec2_t a = state.points[j].pos, b = state.points[j + 1].pos;
            for (int k = 0; k < streams_num(); k++) {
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
    const int a = i > 2 ? i - 2 : 0, b = i + 2 < path->num ? i + 2 : path->num - 1;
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
                    smooth_points(run, num, 3);
                    add_path(run, num, (path_t){ .width = 0.55f * path.width, .hollow = 0.8f * path.hollow });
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
        const bool end = i < 3 || i > num - 4;
        depth[i] = end || is_near_stream(p[i].pos) ? 0.0f : path->hollow * smooth(0.04f, 0.10f, path_slope(path, i));
    }
    for (int pass = 0; pass < 8; pass++) {
        for (int i = 1; i < num - 1; i++) {
            depth[i] = 0.25f * (depth[i - 1] + depth[i + 1]) + 0.5f * depth[i];
        }
    }
    for (int i = 0; i < num; i++) {
        p[i].height -= depth[i];
    }
}

void paths_finish(void) {
    add_tracks();
    find_bridges();
    for (int i = 0; i < state.num_paths; i++) {
        const path_t* path = &state.paths[i];
        path_point_t* p = &state.points[path->first];
        for (int j = 0; j < path->num; j++) {
            p[j].height = heightmap_sample(p[j].pos.x, p[j].pos.y);
        }
        for (int pass = 0; pass < 10; pass++) {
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
        for (int j = 0; j < path->num - 1; j++) {
            ground_add(&(ground_feature_t){
                .type = GROUND_ROAD,
                .a = p[j].pos,
                .b = p[j + 1].pos,
                .ha = p[j].height,
                .hb = p[j + 1].height,
                .radius = 0.5f * path->width,
                .falloff = 5.0f,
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
    free(state.used);
    free(state.blocked);
    free(state.corridor);
    free(state.cost);
    free(state.prev);
    state.height = 0;
    state.stream = state.used = state.blocked = state.corridor = 0;
    state.cost = 0;
    state.prev = 0;
}
