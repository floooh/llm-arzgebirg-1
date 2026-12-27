// LLM maintained
#include <stdlib.h>
#include <string.h>
#include "world/streams.h"
#include "world/heightmap.h"
#include "base/noise.h"
#include "base/heap.h"

#define N HEIGHTMAP_SIZE
#define MAX_STREAMS (512)
#define MAX_POINTS (32 * 1024)
#define CELL_AREA_KM2 ((SOURCE_SIZE / N) * (SOURCE_SIZE / N) * 1e-6f)
#define MIN_AREA (0.45f)            // where a stream starts, in square kilometers
#define MIN_LENGTH (12)             // number of points, 10 m between them
#define CELLS_PER_POINT (2)
#define NO_CELL (-1)

// rivers which come from outside of the map, with the catchment area which is missing there
static const struct { float e, n, area; } inflows[] = {
    { 339.05f, 5594.0f, 120.0f },   // Schwarzwasser
    { 344.40f, 5593.05f, 25.0f },   // Pöhlwasser
    { 351.50f, 5593.05f, 25.0f },   // Große Mittweida
};

static struct {
    stream_t streams[MAX_STREAMS];
    int num_streams;
    stream_point_t points[MAX_POINTS];
    int num_points;
    float* area;
} state;

static const int neighbours[8][2] = { { 1, 0 }, { -1, 0 }, { 0, 1 },  { 0, -1 },
                                      { 1, 1 }, { -1, 1 }, { 1, -1 }, { -1, -1 } };

static int neighbour(int cell, int i) {
    const int x = cell % N + neighbours[i][0], y = cell / N + neighbours[i][1];
    return (x >= 0 && x < N && y >= 0 && y < N) ? y * N + x : NO_CELL;
}

// Floods the terrain from the border upwards ("priority flood"). 'down' is the next cell in flow direction, 'order'
// are all cells sorted from the mouth to the springs.
static void flood(const float* height, int* down, int* order) {
    uint8_t* seen = calloc(N * N, 1);
    uint8_t* done = calloc(N * N, 1);
    heap_t heap = { 0 };
    for (int i = 0; i < N * N; i++) {
        const int x = i % N, y = i / N;
        if (x == 0 || y == 0 || x == N - 1 || y == N - 1) {
            heap_push(&heap, height[i], i);
            seen[i] = 1;
        }
        down[i] = NO_CELL;
    }
    int num = 0;
    while (heap.num > 0) {
        const heap_item_t item = heap_pop(&heap);
        const int cell = item.value;
        order[num++] = cell;
        done[cell] = 1;
        for (int i = 0; i < 8; i++) {
            const int next = neighbour(cell, i);
            if (next == NO_CELL) {
                continue;
            }
            if (!seen[next]) {
                seen[next] = 1;
                down[next] = cell;
                heap_push(&heap, fmaxf(height[next], item.key + 1e-4f), next);
            } else if (down[cell] == NO_CELL && done[next] && height[next] < height[cell]) {
                // a cell at the border where the water flows into the map
                down[cell] = next;
            }
        }
    }
    heap_free(&heap);
    free(done);
    free(seen);
}

static void accumulate(const float* height, const int* down, const int* order) {
    for (int i = 0; i < N * N; i++) {
        state.area[i] = CELL_AREA_KM2;
    }
    for (int i = 0; i < COUNTOF(inflows); i++) {
        const vec2_t p = world_from_utm(inflows[i].e, inflows[i].n);
        const int cx = (int)((p.x + WORLD_HALF) / HEIGHTMAP_CELL), cy = (int)((p.y + WORLD_HALF) / HEIGHTMAP_CELL);
        int best = NO_CELL;
        for (int cell = 0; cell < N * N; cell++) {
            const int x = cell % N, y = cell / N;
            const bool border = x == 0 || y == 0 || x == N - 1 || y == N - 1;
            if (border && abs(x - cx) < 80 && abs(y - cy) < 80 && (best == NO_CELL || height[cell] < height[best])) {
                best = cell;
            }
        }
        if (best != NO_CELL) {
            state.area[best] += inflows[i].area;
        }
    }
    for (int i = N * N - 1; i >= 0; i--) {
        const int cell = order[i];
        if (down[cell] != NO_CELL) {
            state.area[down[cell]] += state.area[cell];
        }
    }
}

static float stream_width(float area) {
    return 0.9f + 0.62f * sqrtf(area);
}

// Only every second cell becomes a point, the last cell is always one. Returns the new number of cells.
static int thin_out(int* cells, int num) {
    int res = 0;
    for (int i = 0; i < num; i += CELLS_PER_POINT) {
        cells[res++] = cells[i];
    }
    if (num > 1 && (num - 1) % CELLS_PER_POINT != 0) {
        cells[res - 1] = cells[num - 1];
    }
    return res;
}

static vec2_t cell_pos(int cell) {
    return vec2(heightmap_pos(cell % N), heightmap_pos(cell / N));
}

// Follows the largest tributary upwards, 'cells' already contains the place where it flows into the next stream.
static void trace(int cell, const int* down, uint8_t* used, int* cells, int num, int junction) {
    while (cell != NO_CELL) {
        used[cell] = 1;
        cells[num++] = cell;
        int best = NO_CELL;
        for (int i = 0; i < 8; i++) {
            const int next = neighbour(cell, i);
            if (next != NO_CELL && down[next] == cell && !used[next] && state.area[next] >= MIN_AREA) {
                if (best == NO_CELL || state.area[next] > state.area[best]) {
                    best = next;
                }
            }
        }
        cell = best;
    }
    num = thin_out(cells, num);
    if (num < MIN_LENGTH || state.num_streams == MAX_STREAMS || state.num_points + num > MAX_POINTS) {
        return;
    }
    stream_t* s = &state.streams[state.num_streams++];
    *s = (stream_t){ .first = state.num_points, .num = num, .area = state.area[cells[junction ? 1 : 0]] };
    stream_point_t* p = &state.points[s->first];
    state.num_points += num;
    for (int i = 0; i < num; i++) {
        p[i].pos = cell_pos(cells[i]);
        p[i].width = stream_width(i == 0 && junction ? s->area : state.area[cells[i]]);
    }
    // remove the 45 degree steps of the grid, and add small bends
    for (int pass = 0; pass < 6; pass++) {
        vec2_t prev = p[0].pos;
        for (int i = 1; i < num - 1; i++) {
            const vec2_t cur = p[i].pos;
            p[i].pos.x = 0.25f * (prev.x + p[i + 1].pos.x) + 0.5f * cur.x;
            p[i].pos.y = 0.25f * (prev.y + p[i + 1].pos.y) + 0.5f * cur.y;
            prev = cur;
        }
    }
    for (int i = 1; i < num - 1; i++) {
        const float bend = fminf(3.5f, 1.0f + p[i].width * 0.4f) * smooth(0.0f, 6.0f, (float)i);
        const vec2_t c = p[i].pos;
        p[i].pos.x += bend * noise2(c.x * 0.022f, c.y * 0.022f, 11);
        p[i].pos.y += bend * noise2(c.x * 0.022f, c.y * 0.022f, 12);
    }
}

// The water never flows uphill, this also cuts through dams and embankments.
static void init_levels(void) {
    for (int k = 0; k < state.num_streams; k++) {
        const stream_t* s = &state.streams[k];
        stream_point_t* p = &state.points[s->first];
        for (int i = 0; i < s->num; i++) {
            float low = 1e6f;
            for (int j = 0; j < 9; j++) {
                const float r = j == 0 ? 0.0f : 6.0f;
                const float a = step_angle(j, 8);
                low = fminf(low, heightmap_sample(p[i].pos.x + r * cosf(a), p[i].pos.y + r * sinf(a)));
            }
            p[i].level = low - 0.35f - 0.04f * p[i].width;
        }
        for (int i = s->num - 2; i >= 0; i--) {
            p[i].level = fminf(p[i].level, p[i + 1].level - 0.01f);
        }
        // spread out the steps
        for (int pass = 0; pass < 12; pass++) {
            for (int i = 1; i < s->num - 1; i++) {
                p[i].level = fminf(p[i].level, 0.5f * (p[i - 1].level + p[i + 1].level));
            }
        }
    }
}

// moves the end of each tributary to the final position of the stream it flows into
static void join_streams(void) {
    for (int k = 0; k < state.num_streams; k++) {
        const stream_t* s = &state.streams[k];
        stream_point_t* p = &state.points[s->first];
        float best = 30.0f * 30.0f;
        const stream_point_t* target = 0;
        for (int i = 0; i < s->first; i++) {
            const float d = vm_distancesq(state.points[i].pos, p[0].pos);
            if (d < best) {
                best = d;
                target = &state.points[i];
            }
        }
        if (!target) {
            continue;
        }
        const vec2_t move = vm_sub(target->pos, p[0].pos);
        for (int i = 0; i < s->num && i < 6; i++) {
            const float t = 1.0f - (float)i / 6.0f;
            p[i].pos.x += move.x * t;
            p[i].pos.y += move.y * t;
        }
        // a tributary can only be higher than the stream it flows into
        p[0].level = target->level;
        for (int i = 1; i < s->num; i++) {
            p[i].level = fmaxf(p[i].level, p[i - 1].level + 0.01f);
        }
    }
}

void streams_init(void) {
    const float* height = heightmap_data();
    int* down = malloc(N * N * sizeof(int));
    int* order = malloc(N * N * sizeof(int));
    int* cells = malloc(N * N * sizeof(int));
    uint8_t* used = calloc(N * N, 1);
    state.area = malloc(N * N * sizeof(float));
    flood(height, down, order);
    accumulate(height, down, order);
    // the downstream cells come first in this order, so each stream starts at its mouth
    for (int i = 0; i < N * N; i++) {
        const int cell = order[i];
        if (state.area[cell] < MIN_AREA || used[cell]) {
            continue;
        }
        int num = 0;
        if (down[cell] != NO_CELL) {
            cells[num++] = down[cell];
        }
        trace(cell, down, used, cells, num, num);
    }
    init_levels();
    join_streams();
    free(used);
    free(cells);
    free(order);
    free(down);
}

int streams_num(void) {
    return state.num_streams;
}

const stream_t* streams_get(int index) {
    return &state.streams[index];
}

const stream_point_t* streams_points(void) {
    return state.points;
}

int streams_num_points(void) {
    return state.num_points;
}

float streams_area(int x, int y) {
    return state.area[y * N + x];
}

void streams_free_temp(void) {
    free(state.area);
    state.area = 0;
}
