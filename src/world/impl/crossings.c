// LLM maintained
//
// Changes the course of a road where it crosses streams. The search for a way in paths.c only knows a grid, so its
// roads cross the water at any angle, sometimes several times, or run in it for a while. crossings_straighten() repairs
// this for one road, which is a line with many points:
//
// 1. It collects all streams near the road. The largest ones come first, because a bridge over a creek can be moved
//    more easily.
// 2. avoid_confluence(): where a road crosses two streams just above the place where they meet, it's moved down, so
//    that one bridge is enough.
// 3. cross_stream(): for each point of the road, it finds the side of the stream. A crossing is where the side changes.
//    Several crossings close to each other become one if the road ends up on the other side, otherwise none.
// 4. find_place() looks for the best place for the bridge near the crossing, and lay_bridge() bends the road, so that
//    it goes straight over it. These points are fixed from now on.
// 5. All other points of the road which are too close to the water, or on the wrong side, are moved to the bank.
//
// The points of a stream go from its mouth upwards. So the direction of a segment (.flow) is against the water, and
// left and right are as seen by somebody who walks upstream.
//
// The streams are in a grid with cells of 20 m, to find the ones near a point. It only exists while the roads are
// created.
//
#include <assert.h>
#include <stdlib.h>
#include "world/impl/crossings.h"
#include "world/world.h"
#include "world/streams.h"

#define N (512)
#define CELL (WORLD_SIZE / N)
#define MAX_NEAR (48)               // streams close to one road
#define MAX_CROSSINGS (64)          // of one road with the same stream
#define SAME_PLACE (75.0f)          // crossings which are closer to each other become one, or none
#define SAME_REACH (20.0f)          // but not if the road goes further away from the stream between them
#define STRAIGHT (4.0f)             // the road is straight in front of a bridge
#define ROAD_SPACE (1.5f)           // between a road and the water
// Radians which a bridge can differ from a right angle, so that the road needs smaller bends.
#define RIVER_SKEW (0.05f)
#define CREEK_SKEW (0.20f)
#define CONFLUENCE (62.0f)          // one bridge is enough this close to the place where two streams meet
#define END_SPACE (10.0f)           // the ends of a road stay where they are

// The point of a stream which is closest to a position.
typedef struct {
    int point;                      // the segment starts here
    float t;
    float dist;                     // negative on the left side
    vec2_t pos, flow;
} shore_t;

static struct {
    int* first;                     // a grid: index + 1, of the segments which start in this cell
    int* next;
    short* stream;                  // for each point
    bool* mouth;
} state;

// Row or column of the grid for a coordinate.
static int cell_coord(float v) {
    return clampi((int)((v + WORLD_HALF) / CELL), 0, N - 1);
}

// A direction at a right angle to the stream, to the side where distances are positive.
static vec2_t side_of(vec2_t flow) {
    return vec2(-flow.y, flow.x);
}

// If this is the last point of its stream, the source.
static bool is_last(int point) {
    const stream_t* s = streams_get(state.stream[point]);
    return point == s->first + s->num - 1;
}

// Distance from p to the segment which starts at this point of a stream, 't' is the closest position on it (0 to 1).
static float segment_distance(int point, vec2_t p, float* t) {
    const stream_point_t* s = &streams_points()[point];
    const vec2_t d = vm_sub(s[1].pos, s[0].pos);
    *t = sat(vm_dot(vm_sub(p, s[0].pos), d) / fmaxf(vm_dot(d, d), 1e-4f));
    return vm_distance(p, vm_lerp(s[0].pos, s[1].pos, *t));
}

// Finds the closest point of a stream which is at most about one cell away. 'stream' is -1 for all except 'other'.
// Returns false if there's none, or if the position is behind one of the ends of the stream.
static bool find_shore(int stream, int other, vec2_t p, shore_t* res) {
    const int cx = cell_coord(p.x), cz = cell_coord(p.y);
    float best = 1e6f;
    res->point = -1;
    for (int z = clampi(cz - 1, 0, N - 1); z <= clampi(cz + 1, 0, N - 1); z++) {
        for (int x = clampi(cx - 1, 0, N - 1); x <= clampi(cx + 1, 0, N - 1); x++) {
            for (int i = state.first[z * N + x]; i > 0; i = state.next[i - 1]) {
                const int k = state.stream[i - 1];
                float t;
                if ((stream >= 0 && k != stream) || k == other) {
                    continue;
                }
                const float dist = segment_distance(i - 1, p, &t);
                if (dist < best) {
                    best = dist;
                    res->point = i - 1;
                    res->t = t;
                }
            }
        }
    }
    if (best > CELL) {
        return false;
    }
    assert(res->point >= 0);
    const stream_point_t* s = &streams_points()[res->point];
    const bool start = res->point == streams_get(state.stream[res->point])->first && res->t <= 0.0f;
    if (start || (is_last(res->point + 1) && res->t >= 1.0f)) {
        // it isn't beside the stream
        return false;
    }
    res->pos = vm_lerp(s[0].pos, s[1].pos, res->t);
    res->flow = vm_normalize(vm_sub(s[1].pos, s[0].pos));
    res->dist = vm_dot(side_of(res->flow), vm_sub(p, res->pos)) < 0.0f ? -best : best;
    return true;
}

// Creates the grid, and finds the points of all streams which are already inside of a larger one.
void crossings_init(void) {
    const stream_point_t* p = streams_points();
    const int num = streams_num_points();
    state.first = calloc(N * N, sizeof(int));
    state.next = calloc((size_t)num, sizeof(int));
    state.stream = calloc((size_t)num, sizeof(short));
    state.mouth = calloc((size_t)num, sizeof(bool));
    for (int i = 0; i < streams_num(); i++) {
        const stream_t* s = streams_get(i);
        for (int k = s->first; k < s->first + s->num; k++) {
            state.stream[k] = (short)i;
            if (k < s->first + s->num - 1) {
                int* cell = &state.first[cell_coord(p[k].pos.y) * N + cell_coord(p[k].pos.x)];
                state.next[k] = *cell;
                *cell = k + 1;
            }
        }
    }
    for (int k = 0; k < num; k++) {
        shore_t shore;
        if (find_shore(-1, state.stream[k], p[k].pos, &shore)) {
            const float width = p[shore.point].width;
            state.mouth[k] = width >= p[k].width && fabsf(shore.dist) < 0.5f * width + 1.0f;
        }
    }
}

// Frees the grid, when the courses of all roads are known.
void crossings_free(void) {
    free(state.first);
    free(state.next);
    free(state.stream);
    free(state.mouth);
    state.first = 0;
    state.next = 0;
    state.stream = 0;
    state.mouth = 0;
}

// If a point of a stream is inside of the river where it ends. A road only has to cross the river there.
bool crossings_is_mouth(int stream_point) {
    return state.mouth[stream_point];
}

// Goes along a stream, starting at a point: upstream, or downstream if 'dist' is negative. Stops at the ends.
static vec2_t walk_stream(const shore_t* from, float dist) {
    const stream_point_t* p = streams_points();
    const stream_t* s = streams_get(state.stream[from->point]);
    const int step = dist > 0.0f ? 1 : -1;
    vec2_t pos = from->pos;
    float left = fabsf(dist);
    for (int i = from->point + (dist > 0.0f ? 1 : 0); i >= s->first && i < s->first + s->num; i += step) {
        const float len = vm_distance(pos, p[i].pos);
        // both can be 0
        if (len > left) {
            return vm_lerp(pos, p[i].pos, left / len);
        }
        left -= len;
        pos = p[i].pos;
    }
    return pos;
}

// Cross product. It's positive if the turn from a to b goes in the direction from +x to +z.
static float cross(vec2_t a, vec2_t b) {
    return a.x * b.y - a.y * b.x;
}

// Turns a direction towards another one, by at most 'max' radians.
static vec2_t turn_towards(vec2_t dir, vec2_t target, float max) {
    const float a = vm_clamp(atan2f(cross(dir, target), vm_dot(dir, target)), -max, max);
    return vec2(dir.x * cosf(a) - dir.y * sinf(a), dir.x * sinf(a) + dir.y * cosf(a));
}

// the place of a bridge
typedef struct {
    vec2_t pos, dir;                // direction of the road
    float width;                    // of the water
    float straight;                 // length of the straight part, on each side
} crossing_t;

// Looks for the best place around the point where the road reaches the water: where the road has to turn as little as
// possible, not in a bend of the river, and not where another stream joins it. It tries a place every 2 m, and takes
// the one with the lowest cost. 'side' is the side from which the road comes.
static crossing_t find_place(const course_t* c, int before, const shore_t* shore, float side) {
    const float width = streams_points()[shore->point].width;
    const float straight = 0.5f * width + CROSSING_BANK + STRAIGHT, reach = straight + 6.0f;
    const float average = fmaxf(6.0f, 0.8f * width), range = width > 5.0f ? 24.0f : 14.0f;
    const int points = (int)(reach / vm_distance(c->points[before], c->points[before + 1]) + 0.5f);
    const vec2_t from = c->points[clampi(before - points, 0, c->num - 1)];
    const vec2_t to = c->points[clampi(before + 1 + points, 0, c->num - 1)];
    const vec2_t road = vm_sub(to, from);
    const float skew = width > 5.0f ? RIVER_SKEW : CREEK_SKEW;
    crossing_t res = { .width = width, .straight = straight };
    float best = 1e6f;
    for (float d = -range; d <= range; d += 2.0f) {
        const vec2_t pos = walk_stream(shore, d);
        const vec2_t down = walk_stream(shore, d - average), up = walk_stream(shore, d + average);
        const vec2_t dir = turn_towards(vm_mul(side_of(vm_normalize(vm_sub(up, down))), -side), road, skew);
        const vec2_t in = vm_normalize(vm_sub(pos, down)), out = vm_normalize(vm_sub(up, pos));
        float cost = vm_distance(vm_sub(pos, vm_mul(dir, reach)), from) +
                     vm_distance(vm_add(pos, vm_mul(dir, reach)), to) +
                     0.3f * fabsf(d) + 20.0f * (1.0f - vm_dot(in, out));
        shore_t other;
        for (int k = -1; k <= 1; k++) {
            const vec2_t p = vm_add(pos, vm_mul(dir, (float)k * straight));
            if (find_shore(-1, state.stream[shore->point], p, &other)) {
                const float width = streams_points()[other.point].width;
                cost += 25.0f * smooth(9.0f, 3.0f, fabsf(other.dist) - 0.5f * width);
            }
        }
        if (cost < best) {
            best = cost;
            res.pos = pos;
            res.dir = dir;
        }
    }
    return res;
}

// 1 except close to the ends of the road
static float is_movable(const course_t* c, int i) {
    const vec2_t p = c->points[i];
    return smooth(1.0f, END_SPACE, fminf(vm_distance(p, c->points[0]), vm_distance(p, c->points[c->num - 1])));
}

// Moves the points of the road on both sides of a bridge. The road goes straight over it, and gets there with a gentle
// bend.
static void lay_bridge(const course_t* c, int before, const crossing_t* place) {
    for (int side = -1; side <= 1; side += 2) {
        const int first = side > 0 ? before + 1 : before;
        float dist = vm_dot(vm_sub(c->points[first], place->pos), place->dir) * (float)side;
        dist = vm_clamp(dist, 0.5f, 4.0f);
        // the further it has to move, the longer is the bend
        const vec2_t target = vm_add(place->pos, vm_mul(place->dir, dist * (float)side));
        const float turn = vm_clamp(14.0f + 3.0f * vm_distance(target, c->points[first]), 20.0f, 60.0f);
        vec2_t prev = c->points[first];
        for (int i = first; i > 0 && i < c->num - 1 && !c->fixed[i]; i += side) {
            const vec2_t cur = c->points[i];
            dist += vm_distance(prev, cur);
            prev = cur;
            const float t = smooth(place->straight + turn, place->straight, dist);
            if (t <= 0.0f) {
                break;
            }
            const vec2_t line = vm_add(place->pos, vm_mul(place->dir, dist * (float)side));
            c->points[i] = vm_lerp(cur, line, t * is_movable(c, i));
            c->fixed[i] = dist < place->straight;
        }
    }
}

// Repairs all crossings of the road with one stream: at most one bridge at each place, and the road stays on the bank
// everywhere else.
static void cross_stream(const course_t* c, int stream) {
    static signed char sides[8192];
    assert(c->num <= COUNTOF(sides));
    int crossings[MAX_CROSSINGS], num = 0;
    float dist = 0.0f, prev = 0.0f;
    // how far the road was away since the last crossing
    float reach[MAX_CROSSINGS] = { 0 }, start[MAX_CROSSINGS];
    for (int i = 0; i < c->num; i++) {
        shore_t shore;
        const bool near = find_shore(stream, -1, c->points[i], &shore) && !state.mouth[shore.point];
        sides[i] = near ? (shore.dist < 0.0f ? -1 : 1) : 0;
        const float len = i > 0 ? vm_distance(c->points[i], c->points[i - 1]) : 0.0f;
        dist += len;
        // the nearest point can also jump to the other side of a bend
        if (i > 0 && sides[i] * sides[i - 1] < 0 && fabsf(prev) + fabsf(shore.dist) < 1.5f * len + 1.0f &&
            num < MAX_CROSSINGS) {
            crossings[num] = i - 1;
            start[num++] = dist;
        }
        prev = near ? shore.dist : 1e6f;
        if (num > 0) {
            reach[num - 1] = fmaxf(reach[num - 1], near ? fabsf(shore.dist) : CELL);
        }
    }
    for (int k = 0; k < num;) {
        int last = k;
        while (last + 1 < num && start[last + 1] - start[last] < SAME_PLACE && reach[last] < SAME_REACH) {
            last++;
        }
        // nobody crosses a creek three times, and when the road comes back there's no need for a bridge
        const signed char from = sides[crossings[k]], to = sides[crossings[last] + 1];
        const int middle = from == to ? crossings[last] : crossings[(k + last) / 2];
        shore_t shore;
        if (from != to && find_shore(stream, -1, vm_lerp(c->points[middle], c->points[middle + 1], 0.5f), &shore)) {
            const crossing_t place = find_place(c, middle, &shore, (float)from);
            lay_bridge(c, middle, &place);
        }
        for (int i = crossings[k] + 1; i <= crossings[last]; i++) {
            sides[i] = i <= middle ? from : to;
        }
        k = last + 1;
    }
    // the road stays on its side of the water
    for (int i = 1; i < c->num - 1; i++) {
        shore_t shore;
        if (sides[i] == 0 || c->fixed[i] || !find_shore(stream, -1, c->points[i], &shore)) {
            continue;
        }
        const float side = (float)sides[i];
        const float min_dist = 0.5f * (streams_points()[shore.point].width + c->width[i]) + ROAD_SPACE;
        if (shore.dist * side < min_dist) {
            const vec2_t target = vm_add(shore.pos, vm_mul(side_of(shore.flow), side * min_dist));
            c->points[i] = vm_lerp(c->points[i], target, is_movable(c, i));
        }
    }
}

// Returns the first point of the road which is on the other side of a stream, or -1.
static int find_crossing(const course_t* c, int stream) {
    float prev = 0.0f;
    for (int i = 0; i < c->num; i++) {
        shore_t shore;
        const float dist = find_shore(stream, -1, c->points[i], &shore) ? shore.dist : 0.0f;
        if (dist * prev < 0.0f && fabsf(dist) + fabsf(prev) < 8.0f) {
            return i;
        }
        prev = dist;
    }
    return -1;
}

// A road which crosses two streams just above the place where they meet goes over the larger one below it instead.
static void avoid_confluence(const course_t* c, int stream) {
    const stream_point_t* mouth = &streams_points()[streams_get(stream)->first];
    shore_t shore;
    if (!find_shore(-1, stream, mouth->pos, &shore) || fabsf(shore.dist) > 2.0f) {
        return;
    }
    const int a = find_crossing(c, stream);
    const int b = a < 0 ? -1 : find_crossing(c, state.stream[shore.point]);
    if (b < 0 || vm_distance(c->points[a], mouth->pos) > CONFLUENCE ||
        vm_distance(c->points[b], mouth->pos) > CONFLUENCE) {
        return;
    }
    const vec2_t down = walk_stream(&shore, -8.0f - streams_points()[shore.point].width);
    const vec2_t move = vm_sub(down, vm_lerp(c->points[a], c->points[b], 0.5f));
    // it already crosses the river below
    const vec2_t flow = vm_normalize(vm_sub(shore.pos, down));
    if (vm_dot(vm_sub(c->points[b], mouth->pos), flow) < 0.0f) {
        return;
    }
    const float reach = 25.0f + 2.5f * vm_length(move);
    for (int side = -1; side <= 1; side += 2) {
        const int first = (a + b) / 2 + (side > 0 ? 1 : 0);
        float dist = 0.0f;
        vec2_t prev = c->points[first < c->num ? first : c->num - 1];
        for (int i = first; i > 0 && i < c->num - 1; i += side) {
            dist += vm_distance(prev, c->points[i]);
            prev = c->points[i];
            const float t = smooth(reach, 0.0f, dist) * is_movable(c, i);
            c->points[i] = vm_add(c->points[i], vm_mul(move, t));
        }
    }
}

// Repairs one road, see the start of this file.
void crossings_straighten(const course_t* c) {
    int near[MAX_NEAR], num = 0;
    for (int i = 0; i < c->num; i++) {
        c->fixed[i] = false;
        const int cx = cell_coord(c->points[i].x), cz = cell_coord(c->points[i].y);
        for (int z = clampi(cz - 1, 0, N - 1); z <= clampi(cz + 1, 0, N - 1); z++) {
            for (int x = clampi(cx - 1, 0, N - 1); x <= clampi(cx + 1, 0, N - 1); x++) {
                for (int k = state.first[z * N + x]; k > 0; k = state.next[k - 1]) {
                    int j = 0;
                    while (j < num && near[j] != state.stream[k - 1]) {
                        j++;
                    }
                    if (j == num && num < MAX_NEAR) {
                        near[num++] = state.stream[k - 1];
                    }
                }
            }
        }
    }
    // large rivers first, a bridge over a creek can be moved more easily
    for (int i = 1; i < num; i++) {
        const int stream = near[i];
        int k = i;
        for (; k > 0 && streams_get(near[k - 1])->area < streams_get(stream)->area; k--) {
            near[k] = near[k - 1];
        }
        near[k] = stream;
    }
    for (int i = 0; i < num; i++) {
        avoid_confluence(c, near[i]);
    }
    for (int i = 0; i < num; i++) {
        cross_stream(c, near[i]);
    }
}
