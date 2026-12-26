// LLM maintained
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
#define SUBDIV (3)
#define MAX_SLOPE (0.12f)           // steeper paths become a lot more expensive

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

static int search(const path_desc_t* desc, int* cells) {
    const int start = cell_at(desc->from), goal = cell_at(desc->to);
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
            float cost = len * (reuse ? min_cost : 1.0f + slope * slope);
            if (!reuse) {
                cost += (float)state.stream[next] * 1.6f + (state.blocked[next] ? 30.0f * len : 0.0f);
                cost += len * desc->valley * 0.03f * fmaxf(0.0f, state.height[next] - state.height[goal]);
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
    for (int cell = start; cell != -1 && num < PATHS_MAX_POINTS; cell = state.prev[cell]) {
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
    return best < 60.0f * 60.0f ? res : p;
}

static vec2_t catmull_rom(vec2_t a, vec2_t b, vec2_t c, vec2_t d, float t) {
    const float t2 = t * t, t3 = t2 * t;
    const float wa = -0.5f * t3 + t2 - 0.5f * t, wb = 1.5f * t3 - 2.5f * t2 + 1.0f;
    const float wc = -1.5f * t3 + 2.0f * t2 + 0.5f * t, wd = 0.5f * t3 - 0.5f * t2;
    return vec2(wa * a.x + wb * b.x + wc * c.x + wd * d.x, wa * a.y + wb * b.y + wc * c.y + wd * d.y);
}

void paths_add(const vec2_t* points, int num, float width, bool is_street) {
    if (num < 2 || state.num_paths == MAX_PATHS || state.num_points + num * SUBDIV > MAX_POINTS) {
        return;
    }
    path_t* path = &state.paths[state.num_paths++];
    *path = (path_t){ .first = state.num_points, .width = width, .is_street = is_street };
    for (int i = 0; i < num - 1; i++) {
        const vec2_t a = points[i > 0 ? i - 1 : 0], d = points[i + 2 < num ? i + 2 : num - 1];
        for (int j = 0; j < SUBDIV; j++) {
            state.points[state.num_points++].pos = catmull_rom(a, points[i], points[i + 1], d, (float)j / SUBDIV);
        }
    }
    state.points[state.num_points++].pos = points[num - 1];
    path->num = state.num_points - path->first;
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

int paths_find(const path_desc_t* desc, vec2_t* out) {
    static int cells[PATHS_MAX_POINTS];
    static vec2_t run[PATHS_MAX_POINTS];
    const int num = search(desc, cells);
    int num_run = 0;
    for (int i = 0; i < num; i++) {
        out[i] = cell_pos(cells[i]);
        const bool used = state.used[cells[i]];
        if (!used) {
            if (num_run == 0 && i > 0) {
                run[num_run++] = closest_point(cell_pos(cells[i - 1]));
            }
            run[num_run++] = out[i];
        }
        if (num_run > 0 && (used || i == num - 1)) {
            if (used) {
                run[num_run++] = closest_point(out[i]);
            }
            smooth_points(run, num_run, 3);
            paths_add(run, num_run, desc->width, desc->is_street);
            num_run = 0;
        }
    }
    for (int i = 0; i < num; i++) {
        state.used[cells[i]] = 1;
    }
    smooth_points(out, num, 3);
    return num;
}

void paths_block(vec2_t center, float radius) {
    for (int i = 0; i < N * N; i++) {
        if (vm_distance(cell_pos(i), center) < radius) {
            state.blocked[i] = 1;
        }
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

void paths_finish(void) {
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
        // ramps up to the bridges, they are higher than the banks
        for (int k = 0; k < state.num_bridges; k++) {
            const bridge_t* b = &state.bridges[k];
            for (int j = 0; j < path->num; j++) {
                const float d = vm_distance(b->pos, p[j].pos) - 0.5f * b->span;
                p[j].height = mix(p[j].height, b->height, smooth(22.0f, 4.0f, d));
            }
        }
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
    free(state.cost);
    free(state.prev);
    state.height = 0;
    state.stream = state.used = state.blocked = 0;
    state.cost = 0;
    state.prev = 0;
}
