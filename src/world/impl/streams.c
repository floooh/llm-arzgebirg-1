// LLM maintained
//
// Finds the rivers and creeks in the elevation data. Only the rivers which enter from outside of the map, and the
// weirs with their ditches are given, everything else follows from the shape of the terrain.
//
// The first two steps are known techniques from geographic information systems: priority flood and flow accumulation.
//
// 1. Flow direction, flood(): water rises from the border of the map and always continues at the lowest place. Each
//    sample is reached from one of its 8 neighbours, and this is where its water flows to. So all water finds a way out
//    of the map, also from flat areas and hollows.
// 2. Catchment area, accumulate(): each sample passes on its own area and everything it got from above, from the
//    springs to the mouth. The rivers from outside start with the area which is missing on the map.
// 3. Course, trace(): where the catchment area is large enough, there's a stream. It's followed from its mouth upwards,
//    always along the largest tributary. The other tributaries are streams of their own, and get their turn later. The
//    points are smoothed, because the grid only knows 8 directions.
// 4. Shape, add_stream(): the width follows from the catchment area. Bends are added, they are too small for the
//    elevation data.
// 5. Water level, init_levels(): close to the ground, but it never rises downstream.
// 6. Weirs, tributaries and ditches: add_weirs() lifts the water of a river, join_stream() connects a tributary with
//    the stream it flows into, and add_ditch() leads water from above a weir to the wheels of a hammer.
// 7. Ground, add_to_ground(): the streams, also the ditches, cut their beds into the terrain.
//
// The points of a stream always go from the mouth to the spring, so the next point is upstream. A stream comes before
// its tributaries in the list, so it's already finished when they are connected to it.
//
#include <assert.h>
#include <stdlib.h>
#include <string.h>
#include "world/streams.h"
#include "world/impl/streams_internal.h"
#include "world/world.h"
#include "world/heightmap.h"
#include "world/impl/coords.h"
#include "world/impl/ground_internal.h"
#include "world/impl/heightmap_internal.h"
#include "base/noise.h"
#include "base/priority_queue.h"

#define N HEIGHTMAP_SIZE
#define MAX_STREAMS (512)
#define MAX_POINTS (64 * 1024)
#define MAX_RAW (8 * 1024)
#define CELL_AREA_KM2 ((SOURCE_SIZE / N) * (SOURCE_SIZE / N) * 1e-6f)
#define MIN_AREA (0.45f)            // where a stream starts, in square kilometers
#define MIN_LENGTH (12)             // number of points before they are divided, 10 m between them
#define CELLS_PER_POINT (2)
#define MAX_SUBDIV (3)              // small streams have narrow bends
#define JOIN_DIST (60.0f)
#define NO_CELL (-1)

// rivers which come from outside of the map, with the catchment area which is missing there
static const struct { float e, n, area; } inflows[] = {
    { 339.05f, 5594.0f, 120.0f },   // Schwarzwasser
    { 344.40f, 5593.05f, 25.0f },   // Pöhlwasser
    { 351.50f, 5593.05f, 25.0f },   // Große Mittweida
};

// The ditch starts at the river above the weir, and the last two points are behind the wheels.
static const struct { utm_t weir; float drop; utm_line_t ditch; } hammers[] = {
    // Hammer Erla, the position of the hammer is known, the one of the ditch isn't
    { { 342899, 5598672 }, 0.7f, UTM_LINE(
        { 342873, 5598664 }, { 342907, 5598659 }, { 342938, 5598668 }, { 342968, 5598681 }, { 342995, 5598692 },
        { 343011, 5598701 }, { 343022, 5598713 }, { 343028, 5598727 }
    ) },
};
#define NUM_WEIRS (COUNTOF(hammers))
#define DITCH_WIDTH (1.5f)
#define DITCH_STEP (2.5f)           // between two points
#define DITCH_SLOPE (0.002f)

static struct {
    weir_t weirs[NUM_WEIRS];
    int num_weirs;
    stream_t streams[MAX_STREAMS];
    int num_streams;
    stream_point_t points[MAX_POINTS];
    int num_points;
    float* area;            // catchment area of each sample in square kilometers, only during streams_init()
} state;

static const int neighbours[8][2] = { { 1, 0 }, { -1, 0 }, { 0, 1 },  { 0, -1 },
                                      { 1, 1 }, { -1, 1 }, { 1, -1 }, { -1, -1 } };

// One of the 8 cells around a cell, or NO_CELL outside of the map.
static int neighbour(int cell, int i) {
    const int x = cell % N + neighbours[i][0], y = cell / N + neighbours[i][1];
    return (x >= 0 && x < N && y >= 0 && y < N) ? y * N + x : NO_CELL;
}

#define INFLOW_REACH (80)       // cells

// If a river enters the map close to this cell.
static bool is_near_inflow(int x, int y) {
    for (int i = 0; i < COUNTOF(inflows); i++) {
        const vec2_t p = coords_from_km(inflows[i].e, inflows[i].n);
        const int cx = (int)((p.x + WORLD_HALF) / HEIGHTMAP_CELL), cy = (int)((p.y + WORLD_HALF) / HEIGHTMAP_CELL);
        if (abs(x - cx) < INFLOW_REACH && abs(y - cy) < INFLOW_REACH) {
            return true;
        }
    }
    return false;
}

// Floods the terrain from the border upwards ("priority flood"). 'down' is the next cell in flow direction, 'order'
// are all cells sorted from the mouth to the springs. The priority is the height of the water: in a hollow, it's a
// little higher with each cell, so that the hollow is filled up to its rim and drains over it.
static void flood(const float* height, int* down, int* order) {
    uint8_t* seen = calloc(N * N, 1);
    uint8_t* done = calloc(N * N, 1);
    priority_queue_t queue = { 0 };
    for (int i = 0; i < N * N; i++) {
        const int x = i % N, y = i / N;
        // Rivers must not leave the map where they come in. Without this, a dam of today behind the border is enough.
        if ((x == 0 || y == 0 || x == N - 1 || y == N - 1) && !is_near_inflow(x, y)) {
            priority_queue_push(&queue, height[i], i);
            seen[i] = 1;
        }
        down[i] = NO_CELL;
    }
    int num = 0;
    while (queue.num > 0) {
        const priority_item_t item = priority_queue_pop(&queue);
        const int cell = item.value;
        order[num++] = cell;
        done[cell] = 1;
        const int cx = cell % N, cy = cell / N;
        for (int i = 0; i < 8; i++) {
            const int x = cx + neighbours[i][0], y = cy + neighbours[i][1], next = y * N + x;
            if (x < 0 || x >= N || y < 0 || y >= N) {
                continue;
            }
            if (!seen[next]) {
                seen[next] = 1;
                down[next] = cell;
                priority_queue_push(&queue, fmaxf(height[next], item.key + 1e-4f), next);
            } else if (down[cell] == NO_CELL && done[next] && height[next] < height[cell]) {
                // a cell at the border where the water flows into the map
                down[cell] = next;
            }
        }
    }
    priority_queue_free(&queue);
    free(done);
    free(seen);
}

// Computes the catchment area of each cell. The rivers from outside enter at the lowest cell of the border next to
// their position. Then the areas are added up in flow direction, 'order' backwards goes from the springs to the mouth.
static void accumulate(const float* height, const int* down, const int* order) {
    for (int i = 0; i < N * N; i++) {
        state.area[i] = CELL_AREA_KM2;
    }
    for (int i = 0; i < COUNTOF(inflows); i++) {
        const vec2_t p = coords_from_km(inflows[i].e, inflows[i].n);
        const int cx = (int)((p.x + WORLD_HALF) / HEIGHTMAP_CELL), cy = (int)((p.y + WORLD_HALF) / HEIGHTMAP_CELL);
        int best = NO_CELL;
        for (int cell = 0; cell < N * N; cell++) {
            const int x = cell % N, y = cell / N;
            const bool border = x == 0 || y == 0 || x == N - 1 || y == N - 1;
            const bool near = abs(x - cx) < INFLOW_REACH && abs(y - cy) < INFLOW_REACH;
            if (border && near && (best == NO_CELL || height[cell] < height[best])) {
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

// Width in meters for a catchment area in square kilometers.
static float stream_width(float area) {
    // rivers get deeper and faster instead of wider
    const float large = 28.0f, width = 5.85f;
    return area < large ? 0.8f + 0.58f * powf(area, 0.65f) : width * powf(area / large, 0.42f);
}

// 1: a creek, 0: a river
static float smallness(float width) {
    return smooth(6.0f, 2.5f, width);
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

// Center of a cell in world space.
static vec2_t cell_pos(int cell) {
    return vec2(heightmap_pos(cell % N), heightmap_pos(cell / N));
}

// Moves a point sideways, for bends which are too small for the elevation data. All streams get long bends, creeks also
// short ones. A creek winds through a flat valley, but has to follow a narrow one.
static vec2_t add_bend(vec2_t p, float width) {
    const float small = smallness(width);
    vec2_t res = p;
    const float large = fminf(3.5f, 1.0f + width * 0.4f);
    res.x += large * noise2(p.x * 0.022f, p.y * 0.022f, 11);
    res.y += large * noise2(p.x * 0.022f, p.y * 0.022f, 12);
    if (small > 0.0f) {
        const float r = 5.0f;
        float sides = 0.0f;
        for (int i = 0; i < 4; i++) {
            sides += 0.25f * heightmap_sample(p.x + r * cosf(step_angle(i, 4)), p.y + r * sinf(step_angle(i, 4)));
        }
        const float narrow = fmaxf(sides - heightmap_sample(p.x, p.y), 0.0f);
        const float a = small * 4.6f / (1.0f + 2.0f * narrow), b = small * 1.5f / (1.0f + narrow);
        res.x += a * noise2(p.x * 0.062f, p.y * 0.062f, 13) + b * noise2(p.x * 0.15f, p.y * 0.15f, 15);
        res.y += a * noise2(p.x * 0.062f, p.y * 0.062f, 14) + b * noise2(p.x * 0.15f, p.y * 0.15f, 16);
    }
    return res;
}

// Adds a stream to the list, 'raw' are its points without bends. Small streams get more points, for their narrow bends.
// The width is a bit irregular. The water levels are still missing.
static void add_stream(const stream_point_t* raw, int num, float area) {
    if (state.num_streams == MAX_STREAMS || state.num_points + num * MAX_SUBDIV > MAX_POINTS) {
        return;
    }
    stream_t* s = &state.streams[state.num_streams++];
    *s = (stream_t){ .first = state.num_points, .area = area };
    for (int i = 0; i < num; i++) {
        const stream_point_t *a = &raw[i], *b = &raw[i < num - 1 ? i + 1 : i];
        const int subdiv = i == num - 1 ? 1 : (a->width < 4.0f ? MAX_SUBDIV : (a->width < 9.0f ? 2 : 1));
        for (int k = 0; k < subdiv; k++) {
            const float t = (float)k / (float)subdiv;
            const vec2_t p = vm_lerp(a->pos, b->pos, t);
            const float width = mix(a->width, b->width, t);
            // the mouth stays where it is
            const vec2_t bent = vm_lerp(p, add_bend(p, width), smooth(0.0f, 5.0f, (float)i + t));
            const float irregular = 0.35f * smallness(width) * noise2(p.x * 0.09f, p.y * 0.09f, 17);
            state.points[state.num_points++] = (stream_point_t){ .pos = bent, .width = width * (1.0f + irregular) };
        }
    }
    s->num = state.num_points - s->first;
}

// Follows a stream from 'cell' upwards, always along the largest tributary, and adds it to the list if it's long
// enough. 'used' marks the cells which already belong to a stream. If it flows into another one, 'cells' already
// contains the cell of the other one ('num' and 'junction' are 1 then). Its width and area aren't taken from there,
// because the other stream is larger.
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
    if (num < MIN_LENGTH) {
        return;
    }
    static stream_point_t raw[MAX_RAW];
    num = num < MAX_RAW ? num : MAX_RAW;
    const float area = state.area[cells[junction ? 1 : 0]];
    for (int i = 0; i < num; i++) {
        raw[i].pos = cell_pos(cells[i]);
        raw[i].width = stream_width(i == 0 && junction ? area : state.area[cells[i]]);
    }
    // remove the 45 degree steps of the grid
    for (int pass = 0; pass < 6; pass++) {
        vec2_t prev = raw[0].pos;
        for (int i = 1; i < num - 1; i++) {
            const vec2_t cur = raw[i].pos;
            raw[i].pos.x = 0.25f * (prev.x + raw[i + 1].pos.x) + 0.5f * cur.x;
            raw[i].pos.y = 0.25f * (prev.y + raw[i + 1].pos.y) + 0.5f * cur.y;
            prev = cur;
        }
    }
    add_stream(raw, num, area);
}

// The water never flows uphill. A river cuts through dams and embankments, but a creek is too weak for this: it's only
// a little below the ground, and small holes in its way are filled. Both levels are computed, and mixed by the width.
static void init_levels(const stream_t* s) {
    float* fill = malloc((size_t)s->num * sizeof(float));
    stream_point_t* p = &state.points[s->first];
    for (int i = 0; i < s->num; i++) {
        const float reach = vm_clamp(1.2f + 0.5f * p[i].width, 2.0f, 7.0f);
        // the lowest ground at the point and around it
        float low = 1e6f;
        for (int j = 0; j < 9; j++) {
            const float r = j == 0 ? 0.0f : reach;
            const float a = step_angle(j, 8);
            low = fminf(low, heightmap_sample(p[i].pos.x + r * cosf(a), p[i].pos.y + r * sinf(a)));
        }
        p[i].level = low - 0.10f - 0.055f * p[i].width;
        fill[i] = fmaxf(p[i].level, i > 0 ? fill[i - 1] : -1e6f);
        fill[i] = fminf(fill[i], p[i].level + 0.35f);
    }
    // cut through everything which is higher than the water upstream
    for (int i = s->num - 2; i >= 0; i--) {
        p[i].level = fminf(p[i].level, p[i + 1].level - 0.003f);
    }
    for (int i = 0; i < s->num; i++) {
        p[i].level = mix(p[i].level, fmaxf(fill[i], p[i].level), 0.6f * smallness(p[i].width));
    }
    free(fill);
    // spread out the steps
    for (int pass = 0; pass < 12; pass++) {
        for (int i = 1; i < s->num - 1; i++) {
            const float middle = 0.5f * (p[i - 1].level + p[i + 1].level);
            p[i].level = mix(fminf(p[i].level, middle), mix(p[i].level, middle, 0.5f), smallness(p[i].width));
        }
    }
    // the steps above can make it flow uphill again
    for (int i = s->num - 2; i >= 0; i--) {
        p[i].level = fminf(p[i].level, p[i + 1].level - 0.003f);
    }
}

// Moves the end of a tributary to the final position of the stream it flows into, which has bends now. This is the
// closest point of all streams before it in the list. The points up to JOIN_DIST from the mouth move along, less and
// less with the distance.
static void join_stream(const stream_t* s) {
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
        return;
    }
    const vec2_t move = vm_sub(target->pos, p[0].pos), mouth = p[0].pos;
    for (int i = 0; i < s->num; i++) {
        const float t = fmaxf(1.0f - vm_distance(p[i].pos, mouth) / JOIN_DIST, 0.0f);
        p[i].pos.x += move.x * t;
        p[i].pos.y += move.y * t;
    }
    // a tributary can only be higher than the stream it flows into
    p[0].level = target->level;
    for (int i = 1; i < s->num; i++) {
        p[i].level = fmaxf(p[i].level, p[i - 1].level + 0.003f);
    }
}

// A smooth curve through all points, this is the part from p1 to p2 for t from 0 to 1.
static vec2_t catmull_rom(vec2_t p0, vec2_t p1, vec2_t p2, vec2_t p3, float t) {
    const float a = -0.5f * t + t * t - 0.5f * t * t * t, b = 1.0f - 2.5f * t * t + 1.5f * t * t * t;
    const float c = 0.5f * t + 2.0f * t * t - 1.5f * t * t * t, d = -0.5f * t * t + 0.5f * t * t * t;
    return vec2(a * p0.x + b * p1.x + c * p2.x + d * p3.x, a * p0.y + b * p1.y + c * p2.y + d * p3.y);
}

// Adds the weirs of a stream. Lifts the water above the crest, and moves the next point downstream to the foot of the
// weir. Only the next weir in hammers[] is checked, so they must be in the order of the streams.
static void add_weirs(int index) {
    const stream_t* s = &state.streams[index];
    stream_point_t* p = &state.points[s->first];
    while (state.num_weirs < (int)NUM_WEIRS) {
        const vec2_t pos = coords_from_utm(hammers[state.num_weirs].weir);
        int best = 0;
        for (int i = 1; i < s->num; i++) {
            best = vm_distancesq(p[i].pos, pos) < vm_distancesq(p[best].pos, pos) ? i : best;
        }
        if (best < 2 || p[best].width < 6.0f || vm_distance(p[best].pos, pos) > 20.0f) {
            return;
        }
        const float drop = hammers[state.num_weirs].drop, crest = p[best].level + drop;
        p[best - 1].pos = vm_lerp(p[best].pos, p[best - 1].pos, 2.6f / vm_distance(p[best].pos, p[best - 1].pos));
        p[best - 1].level = p[best].level - 0.02f;
        for (int i = best; i < s->num; i++) {
            p[i].level = fmaxf(p[i].level, crest + 0.004f * (float)(i - best));
        }
        state.weirs[state.num_weirs++] = (weir_t){ .river = index, .point = s->first + best, .drop = drop };
    }
}

// The point of a stream which is closest to a position.
static const stream_point_t* closest_point(const stream_t* s, vec2_t pos) {
    const stream_point_t* best = &state.points[s->first];
    for (int i = s->first; i < s->first + s->num; i++) {
        best = vm_distancesq(state.points[i].pos, pos) < vm_distancesq(best->pos, pos) ? &state.points[i] : best;
    }
    return best;
}

// Adds the ditch of a weir, a stream like the others, from the mouth upwards. Both ends are in the river. The water
// comes from above the weir and hardly falls up to the wheels. The rest is the tail, only a little above the river.
static void add_ditch(weir_t* weir, const utm_line_t* line) {
    enum { MAX_CORNERS = 16 };
    const stream_t* river = &state.streams[weir->river];
    vec2_t corners[MAX_CORNERS];
    const int num = line->num < MAX_CORNERS ? line->num : MAX_CORNERS;
    assert(num >= 2);
    for (int i = 0; i < num; i++) {
        corners[num - 1 - i] = coords_from_utm(line->points[i]);
    }
    const stream_point_t *mouth = closest_point(river, corners[0]), *source = closest_point(river, corners[num - 1]);
    corners[0] = mouth->pos;
    corners[num - 1] = source->pos;
    if (state.num_streams == MAX_STREAMS || state.num_points + 400 > MAX_POINTS) {
        return;
    }
    weir->ditch = state.num_streams;
    stream_t* s = &state.streams[state.num_streams++];
    *s = (stream_t){ .first = state.num_points };
    for (int i = 0; i < num - 1; i++) {
        const int steps = (int)(vm_distance(corners[i], corners[i + 1]) / DITCH_STEP) + 1;
        const vec2_t p0 = corners[i > 0 ? i - 1 : 0], p3 = corners[i + 2 < num ? i + 2 : num - 1];
        if (i == 2) {
            weir->tail = state.num_points;
        }
        for (int k = 0; k < steps + (i == num - 2 ? 1 : 0); k++) {
            state.points[state.num_points++] = (stream_point_t){
                .pos = catmull_rom(p0, corners[i], corners[i + 1], p3, (float)k / (float)steps),
                .width = DITCH_WIDTH,
            };
        }
    }
    s->num = state.num_points - s->first;
    float level = source->level;
    for (int i = state.num_points - 1; i >= s->first; i--) {
        state.points[i].level = i >= weir->tail ? level : mouth->level + 0.04f * (float)(i - s->first);
        level -= DITCH_SLOPE * DITCH_STEP;
    }
}

// Each part of a stream between two points changes the ground: it gets a bed, and banks at both sides.
static void add_to_ground(void) {
    const stream_point_t* p = state.points;
    for (int k = 0; k < state.num_streams; k++) {
        const stream_t* s = &state.streams[k];
        for (int i = s->first; i < s->first + s->num - 1; i++) {
            ground_add(&(ground_feature_t){
                .type = GROUND_STREAM,
                .a = p[i].pos,
                .b = p[i + 1].pos,
                .ha = p[i].level,
                .hb = p[i + 1].level,
                .radius = 0.25f * (p[i].width + p[i + 1].width),
            });
        }
    }
}

// Number of weirs which were found on a river.
int streams_num_weirs(void) {
    return state.num_weirs;
}

// One of the weirs, with its ditch.
const weir_t* streams_weir(int index) {
    return &state.weirs[index];
}

// Creates all streams, in the steps which are described at the start of this file.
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
    for (int i = 0; i < state.num_streams; i++) {
        init_levels(&state.streams[i]);
        add_weirs(i);
        join_stream(&state.streams[i]);
    }
    for (int i = 0; i < state.num_weirs; i++) {
        add_ditch(&state.weirs[i], &hammers[i].ditch);
    }
    add_to_ground();
    free(state.area);
    state.area = 0;
    free(used);
    free(cells);
    free(order);
    free(down);
}

// Number of streams, also with the ditches.
int streams_num(void) {
    return state.num_streams;
}

// One of the streams, its points are in streams_points().
const stream_t* streams_get(int index) {
    return &state.streams[index];
}

// The points of all streams, one stream after the other.
const stream_point_t* streams_points(void) {
    return state.points;
}

// Number of points of all streams together.
int streams_num_points(void) {
    return state.num_points;
}
