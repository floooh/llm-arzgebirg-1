// LLM maintained
// The picture is divided into columns. From front to back, each column remembers how high the terrain reaches so far,
// that's its horizon. Everything below it is hidden. All approximations are on the safe side: the terrain hides less
// than it does in reality, and a hidden piece must be clearly below the horizon. The horizon of each depth is kept, so
// that other things can be tested later.
#include <assert.h>
#include <string.h>
#include "render/horizon.h"

#define NUM_COLUMNS (256)
#define MAX_ITEMS (2048)
#define NUM_PARTS (HORIZON_PARTS * HORIZON_PARTS)
#define NUM_STEPS (128)             // of the depth, each one is 9 % further away than the last one, up to 65 km
#define STEPS_PER_OCTAVE (8)
#define MIN_DEPTH (1.0f)
#define MARGIN_HEIGHT (3.0f)        // in meters
#define MARGIN_SLOPE (0.0025f)      // about two pixels

// In the horizontal plane of the camera. 'x' is the column, 'depth' the distance in the direction of the view. A slope
// is a height divided by the depth, so in the same column, the larger slope is further up in the picture.
typedef struct { float x0, x1, depth0, depth1; } extent_t;

static struct {
    float horizon[NUM_COLUMNS];     // slope
    float steps[NUM_STEPS][NUM_COLUMNS];    // the horizon of everything in front of each step
    bool valid;                     // false: nothing is hidden
    float scale;                    // columns per slope to the side
    extent_t parts[MAX_ITEMS][NUM_PARTS];
    // lists of what starts (items) or ends (parts) in each step of the depth, -1 is the end of a list
    int first_item[NUM_STEPS], next_item[MAX_ITEMS];
    int first_part[NUM_STEPS], next_part[MAX_ITEMS * NUM_PARTS];
} state;

static int depth_step(float depth) {
    return clampi((int)(log2f(fmaxf(depth, MIN_DEPTH)) * STEPS_PER_OCTAVE), 0, NUM_STEPS - 1);
}

// returns the column, 'x' and 'z' are in the world
static float project(const view_t* v, float x, float z, float* depth) {
    const float dx = x - v->eye.x, dz = z - v->eye.z;
    *depth = dx * v->right.z - dz * v->right.x;
    return 0.5f * NUM_COLUMNS + state.scale * (dx * v->right.x + dz * v->right.z) / fmaxf(*depth, 0.01f);
}

// 'a' and 'b' are the first of two neighbours
static extent_t extent_of(const float* x, const float* depth, int a, int b) {
    return (extent_t){
        fminf(fminf(x[a], x[a + 1]), fminf(x[b], x[b + 1])),
        fmaxf(fmaxf(x[a], x[a + 1]), fmaxf(x[b], x[b + 1])),
        fminf(fminf(depth[a], depth[a + 1]), fminf(depth[b], depth[b + 1])),
        fmaxf(fmaxf(depth[a], depth[a + 1]), fmaxf(depth[b], depth[b + 1])),
    };
}

// Returns the smallest depth of the item.
static float find_extents(extent_t* parts, const horizon_item_t* item, const view_t* v) {
    enum { SIDE = HORIZON_PARTS + 1 };
    float x[SIDE * SIDE], depth[SIDE * SIDE];
    const float step = item->size / HORIZON_PARTS;
    for (int i = 0; i < SIDE * SIDE; i++) {
        x[i] = project(v, item->x + (float)(i % SIDE) * step, item->z + (float)(i / SIDE) * step, &depth[i]);
    }
    float nearest = 1e9f;
    for (int i = 0; i < NUM_PARTS; i++) {
        const int a = i / HORIZON_PARTS * SIDE + i % HORIZON_PARTS;
        parts[i] = extent_of(x, depth, a, a + SIDE);
        nearest = fminf(nearest, parts[i].depth0);
    }
    return nearest;
}

// 'height' is the highest point, relative to the eye
static bool is_hidden(const float* horizon, const extent_t* e, float height) {
    if (e->depth0 < MIN_DEPTH) {
        return false;
    }
    if (e->x1 < -1.0f || e->x0 > NUM_COLUMNS + 1.0f) {
        // beside the picture
        return true;
    }
    const float top = height + MARGIN_HEIGHT;
    const float slope = top / (top > 0.0f ? e->depth0 : e->depth1) + MARGIN_SLOPE;
    // also the columns beside it
    const int from = clampi((int)floorf(vm_clamp(e->x0, 0.0f, (float)NUM_COLUMNS)) - 1, 0, NUM_COLUMNS - 1);
    const int to = clampi((int)ceilf(vm_clamp(e->x1, 0.0f, (float)NUM_COLUMNS)) + 1, 0, NUM_COLUMNS - 1);
    for (int i = from; i <= to; i++) {
        if (horizon[i] < slope) {
            return false;
        }
    }
    return true;
}

static void raise_horizon(const extent_t* e, float height) {
    if (e->depth0 < MIN_DEPTH || e->x1 < 0.0f || e->x0 > NUM_COLUMNS) {
        return;
    }
    const float slope = height / (height > 0.0f ? e->depth1 : e->depth0);
    const int from = (int)ceilf(fmaxf(e->x0, 0.0f)), to = (int)floorf(fminf(e->x1, NUM_COLUMNS - 1));
    for (int i = from; i <= to; i++) {
        state.horizon[i] = fmaxf(state.horizon[i], slope);
    }
}

void horizon_find_hidden(horizon_item_t* items, int num) {
    assert(num <= MAX_ITEMS);
    const view_t* v = render_view();
    for (int i = 0; i < num; i++) {
        items[i].hidden = false;
    }
    // When the camera looks steeply up or down, the corners of the picture are in nearly all directions
    const float ahead = vm_length(vec2(v->fwd.x, v->fwd.z)) - fabsf(v->fwd.y) * v->tan_y;
    state.valid = ahead >= 0.25f;
    if (!state.valid) {
        return;
    }
    state.scale = 0.5f * NUM_COLUMNS * ahead / v->tan_x;
    for (int i = 0; i < NUM_COLUMNS; i++) {
        state.horizon[i] = -1e9f;
    }
    for (int i = 0; i < NUM_STEPS; i++) {
        state.first_item[i] = state.first_part[i] = -1;
    }
    for (int i = 0; i < num; i++) {
        const int step = depth_step(find_extents(state.parts[i], &items[i], v));
        state.next_item[i] = state.first_item[step];
        state.first_item[step] = i;
        for (int k = 0; k < NUM_PARTS; k++) {
            const int part = i * NUM_PARTS + k, end = depth_step(state.parts[i][k].depth1);
            state.next_part[part] = state.first_part[end];
            state.first_part[end] = part;
        }
    }
    for (int step = 0; step < NUM_STEPS; step++) {
        // the horizon only contains what is completely in front of these items
        memcpy(state.steps[step], state.horizon, sizeof(state.horizon));
        for (int i = state.first_item[step]; i >= 0; i = state.next_item[i]) {
            bool hidden = true;
            for (int k = 0; k < NUM_PARTS && hidden; k++) {
                hidden = is_hidden(state.horizon, &state.parts[i][k], items[i].heights->hi[k] - v->eye.y);
            }
            items[i].hidden = hidden;
        }
        for (int part = state.first_part[step]; part >= 0; part = state.next_part[part]) {
            const int i = part / NUM_PARTS, k = part % NUM_PARTS;
            if (!items[i].hidden) {
                raise_horizon(&state.parts[i][k], items[i].heights->lo[k] - v->eye.y);
            }
        }
    }
}

bool horizon_is_hidden(vec3_t lo, vec3_t hi) {
    if (!state.valid) {
        return false;
    }
    const view_t* v = render_view();
    float x[4], depth[4];
    for (int i = 0; i < 4; i++) {
        x[i] = project(v, i & 1 ? hi.x : lo.x, i & 2 ? hi.z : lo.z, &depth[i]);
    }
    const extent_t e = extent_of(x, depth, 0, 2);
    return is_hidden(state.steps[depth_step(e.depth0)], &e, hi.y - v->eye.y);
}
