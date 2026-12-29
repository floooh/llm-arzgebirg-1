// LLM maintained
#include <stdlib.h>
#include "world/internal/basalt.h"
#include "world/ground.h"
#include "world/crags.h"
#include "world/internal/builder.h"
#include "world/internal/coords.h"
#include "base/noise.h"
#include "base/rng.h"

#define SPACING (1.35f)             // between two columns
#define ROW (0.866f * SPACING)
#define STEP (1.0f)                 // between two points of the front
#define MAX_FRONT (400)
#define SECTION (20.0f)             // length of the cliff which is drawn at once
#define DEPTH (17.0f)               // from the front to where the columns disappear in the mountain
#define MAX_EDGES (12)
#define NUM_BLOCKS (1100)           // broken columns

// The rim of the mountain in the northwest. The famous part is a bit further in the east, already behind the border of
// the map, see docs/spec/places.md
static const utm_t rim[] = {
    { 352795, 5600566 }, { 352836, 5600625 }, { 352863, 5600655 }, { 352891, 5600681 }, { 352918, 5600699 },
    { 352945, 5600720 }, { 352973, 5600753 }, { 353000, 5600770 }, { 353041, 5600774 }, { 353085, 5600768 },
};

typedef struct {
    vec2_t pos, out;                // 'out' points away from the mountain
    float top;                      // height of the cliff's edge
} front_t;

typedef struct {
    vec2_t pos;
    float top, bottom;
    int section;                    // -1: no column
} cell_t;

static struct {
    front_t front[MAX_FRONT];
    int num_front;
    cell_t* cells;                  // a grid, also around the cliff
    int nx, nz;
    vec2_t origin;
} state;

float basalt_area(float x, float z) {
    const float dx = x - 5075.0f, dz = z + 400.0f;
    return smooth(330.0f, 290.0f, sqrtf(dx * dx + dz * dz));
}

//=== shape ====================================================================
static vec3_t point(vec2_t p, float y) {
    return vec3(p.x, y, p.y);
}

// the corners are known, everything else is calculated from them
static void finish(crag_column_t* c) {
    const int num = c->num_sides;
    vec3_t sum = vec3(0.0f, 0.0f, 0.0f);
    for (int i = 0; i < num; i++) {
        sum = vm_add(sum, vm_add(c->top[i], c->bottom[i]));
    }
    c->center = vm_mul(sum, 0.5f / (float)num);
    c->radius = 0.0f;
    for (int i = 0; i < num; i++) {
        c->radius = fmaxf(c->radius, vm_distance(c->center, c->top[i]));
        c->radius = fmaxf(c->radius, vm_distance(c->center, c->bottom[i]));
        const vec3_t along = vm_sub(c->bottom[(i + 1) % num], c->bottom[i]);
        const vec3_t n = vm_normalize(vm_cross(along, vm_sub(c->top[i], c->bottom[i])));
        c->planes[i] = (crag_plane_t){ .normal = n, .dist = vm_dot(vm_sub(c->bottom[i], c->center), n) };
    }
    const vec3_t* rings[2] = { c->top, c->bottom };
    for (int k = 0; k < 2; k++) {
        const vec3_t* r = rings[k];
        const vec3_t a = vm_sub(r[num / 3], r[0]), b = vm_sub(r[2 * num / 3], r[0]);
        const vec3_t n = vm_mul(vm_normalize(vm_cross(a, b)), k == 0 ? 1.0f : -1.0f);
        c->planes[num + k] = (crag_plane_t){ .normal = n, .dist = vm_dot(vm_sub(r[0], c->center), n) };
    }
    for (int i = num + 2; i < CRAG_PLANES; i++) {
        c->planes[i] = c->planes[num];
    }
}

crag_column_t basalt_block(float x, float z, float size, uint32_t seed) {
    rng_t rng = rng_init(seed);
    crag_column_t res = {
        .num_sides = rng_range(&rng, 0.0f, 1.0f) < 0.7f ? 6 : 5, .shade = rng_range(&rng, 0.1f, 0.7f),
    };
    // most of them lie on the slope, some lean against others
    const float yaw = rng_range(&rng, 0.0f, 2.0f * VECMATH_PI), lift = rng_range(&rng, -0.35f, 0.35f);
    const vec3_t axis = vm_normalize(vec3(cosf(yaw), lift, sinf(yaw)));
    const vec3_t u = vm_normalize(vm_cross(axis, vec3(0.0f, 1.0f, 0.0f))), v = vm_cross(u, axis);
    const float r = rng_range(&rng, 0.42f, 0.70f) * fminf(size, 1.2f), len = 0.9f * size;
    const vec3_t center = vec3(x, ground_height(x, z) + 0.3f * r, z);
    for (int i = 0; i < res.num_sides; i++) {
        const float a = step_angle(i, res.num_sides) + rng_range(&rng, -0.18f, 0.18f);
        const vec3_t q = mad3(mad3(center, u, r * cosf(a)), v, -r * sinf(a));
        res.top[i] = mad3(q, axis, len + 0.35f * r * sinf(a));
        res.bottom[i] = mad3(q, axis, -len);
        res.open[i] = 1.0f;
    }
    finish(&res);
    return res;
}

//=== cliff ====================================================================
static float front_drop(vec2_t p, vec2_t out, float t) {
    return ground_height(p.x + out.x * (t - 8.0f), p.y + out.y * (t - 8.0f)) -
           ground_height(p.x + out.x * (t + 3.0f), p.y + out.y * (t + 3.0f));
}

static void init_front(void) {
    static float shift[MAX_FRONT], top[MAX_FRONT];
    vec2_t line[16];
    const int num = line_from_utm(&(utm_line_t){ rim, COUNTOF(rim) }, line, COUNTOF(line));
    const float length = line_length(line, num);
    state.num_front = clampi((int)(length / STEP), 2, MAX_FRONT);
    for (int i = 0; i < state.num_front; i++) {
        // without the corners of the line
        vec2_t pos = vec2(0.0f, 0.0f), dir = vec2(0.0f, 0.0f);
        for (int k = -6; k <= 6; k++) {
            vec2_t d;
            pos = vm_add(pos, line_at(line, num, vm_clamp((float)i * STEP + 2.0f * (float)k, 0.0f, length), &d));
            dir = vm_add(dir, d);
        }
        const vec2_t d = vm_normalize(dir);
        front_t* f = &state.front[i];
        *f = (front_t){ .pos = vm_div(pos, 13.0f), .out = vec2(d.y, -d.x) };
        // the cliff is where the slope is steepest
        float best = -1.0f;
        for (float t = -8.0f; t <= 8.0f; t += 0.5f) {
            const float drop = front_drop(f->pos, f->out, t) - 0.05f * fabsf(t);
            if (drop > best) {
                best = drop;
                shift[i] = t;
            }
        }
    }
    for (int i = 0; i < state.num_front; i++) {
        float t = 0.0f;
        for (int k = -9; k <= 9; k++) {
            t += shift[clampi(i + k, 0, state.num_front - 1)] / 19.0f;
        }
        front_t* f = &state.front[i];
        f->pos = vm_add(f->pos, vm_mul(f->out, t + 1.4f * noise2((float)i * 0.045f, 0.5f, 811)));
        top[i] = ground_height(f->pos.x - 12.0f * f->out.x, f->pos.y - 12.0f * f->out.y);
    }
    for (int i = 0; i < state.num_front; i++) {
        float h = 0.0f;
        for (int k = -8; k <= 8; k++) {
            h += top[clampi(i + k, 0, state.num_front - 1)] / 17.0f;
        }
        state.front[i].top = h;
    }
}

static cell_t make_cell(int ix, int iz) {
    const uint32_t h = hash3(ix, iz, 812);
    const float jx = hash_float(h) - 0.5f, jz = hash_float(hash_u32(h)) - 0.5f;
    cell_t res = {
        .pos = vec2(
            state.origin.x + ((float)ix + (iz & 1 ? 0.5f : 0.0f) + 0.42f * jx) * SPACING,
            state.origin.y + (float)iz * ROW + 0.42f * jz * SPACING
        ),
        .section = -1,
    };
    int best = 0;
    float dist = 1e6f;
    for (int i = 0; i < state.num_front; i++) {
        const float d = vm_distance(state.front[i].pos, res.pos);
        if (d < dist) {
            dist = d;
            best = i;
        }
    }
    if (best == 0 || best == state.num_front - 1 || dist > DEPTH) {
        return res;
    }
    const front_t* f = &state.front[best];
    const float s = (float)best * STEP, ground = ground_height(res.pos.x, res.pos.y);
    // some columns stand in front of the others, and there are gaps where columns have fallen down
    const float behind = vm_dot(vm_sub(f->pos, res.pos), f->out) + 1.3f * noise2(s * 0.11f, 0.5f, 813);
    if (behind < 0.0f) {
        return res;
    }
    const float edge = f->top - 1.5f + 0.6f * noise2(s * 0.07f, 0.5f, 814), n = hash_float(hash_u32(h + 1));
    // at the back they disappear below the meadow
    const float rest = edge + 0.05f * behind + 0.55f * (n - 0.5f) - ground;
    res.top = ground + rest * smooth(0.2f, 2.2f, rest);
    const float broken = noise2(res.pos.x * 0.13f, res.pos.y * 0.13f, 815) + 0.5f * (n - 0.5f);
    if (behind < 2.4f && broken > 0.18f + 0.1f * behind) {
        // only the lower part is left
        res.top = mix(ground, res.top, 0.12f + 0.6f * hash_float(hash_u32(h + 2)));
    }
    if (res.top > ground + 0.05f) {
        res.bottom = ground - 2.0f;
        res.section = (int)(s / SECTION);
    }
    return res;
}

static const cell_t* cell_at(int ix, int iz) {
    static const cell_t empty = { .section = -1 };
    return ix < 0 || iz < 0 || ix >= state.nx || iz >= state.nz ? &empty : &state.cells[iz * state.nx + ix];
}

// The cracks start halfway between the points where the lava became solid first, this makes a Voronoi cell.
static bool make_column(int ix, int iz, crag_column_t* res) {
    const cell_t* c = cell_at(ix, iz);
    vec2_t p[MAX_EDGES] = {
        vec2(SPACING, SPACING), vec2(SPACING, -SPACING), vec2(-SPACING, -SPACING), vec2(-SPACING, SPACING),
    };
    float above[MAX_EDGES] = { 0 };     // the next column hides the side up to this height
    int num = 4;
    for (int k = 0; k < 25; k++) {
        const int nx = ix + k % 5 - 2, nz = iz + k / 5 - 2;
        if (nx == ix && nz == iz) {
            continue;
        }
        // cells without a column have a position, too
        const cell_t* next = cell_at(nx, nz);
        if (next->pos.x == 0.0f) {
            return false;
        }
        const vec2_t d = vm_sub(next->pos, c->pos);
        const float limit = 0.5f * vm_dot(d, d), height = next->section < 0 ? -1e6f : next->top;
        vec2_t q[MAX_EDGES];
        float above_q[MAX_EDGES];
        int n = 0;
        for (int i = 0; i < num && n < MAX_EDGES - 1; i++) {
            const vec2_t a = p[i], b = p[(i + 1) % num];
            const float da = vm_dot(a, d) - limit, db = vm_dot(b, d) - limit;
            if (da <= 0.0f) {
                q[n] = a;
                above_q[n++] = above[i];
            }
            if ((da <= 0.0f) != (db <= 0.0f)) {
                q[n] = vm_lerp(a, b, da / (da - db));
                above_q[n++] = da <= 0.0f ? height : above[i];
            }
        }
        num = n;
        for (int i = 0; i < num; i++) {
            p[i] = q[i];
            above[i] = above_q[i];
        }
    }
    // sides which are too small to be visible
    for (int i = 0; i < num && num > 3; i++) {
        if (vm_distance(p[i], p[(i + 1) % num]) < 0.06f || num > CRAG_SIDES) {
            for (int k = i; k < num - 1; k++) {
                p[k] = p[k + 1];
                above[k] = above[k + 1];
            }
            num--;
            i--;
        }
    }
    const uint32_t h = hash3(ix, iz, 816);
    const vec2_t tilt = vec2(0.16f * (hash_float(h) - 0.5f), 0.16f * (hash_float(hash_u32(h)) - 0.5f));
    *res = (crag_column_t){ .num_sides = num, .shade = 0.1f + 0.9f * hash_float(hash_u32(h + 1)) };
    for (int i = 0; i < num; i++) {
        const vec2_t q = vm_add(c->pos, p[i]);
        // they aren't exactly vertical, but next to each other they have the same direction
        const float lx = noise2(q.x * 0.02f, q.y * 0.02f, 817), lz = noise2(q.x * 0.02f, q.y * 0.02f, 818);
        const vec2_t lean = vec2(0.10f * lx, 0.10f * lz);
        const float height = c->top - c->bottom;
        res->top[i] = point(q, c->top + vm_dot(p[i], tilt));
        res->bottom[i] = point(vm_add(q, vm_mul(lean, height)), c->bottom);
        res->hidden[i] = sat((above[i] - 0.1f - c->bottom) / height);
        const bool before = above[(i + num - 1) % num] < c->top - 1.0f, after = above[i] < c->top - 1.0f;
        res->open[i] = 0.5f * ((before ? 1.0f : 0.0f) + (after ? 1.0f : 0.0f));
    }
    finish(res);
    return true;
}

static int add_blocks(crag_column_t* columns, int max, int section) {
    int num = 0;
    const int first = (int)((float)section * SECTION / STEP), count = (int)(SECTION / STEP);
    if (first >= state.num_front) {
        return 0;
    }
    const int part = (int)((float)NUM_BLOCKS * SECTION / ((float)state.num_front * STEP));
    for (int i = 0; i < part && num < max; i++) {
        const uint32_t h = hash3(section, i, 819);
        const front_t* f = &state.front[clampi(first + (int)(h % (uint32_t)count), 0, state.num_front - 1)];
        const float r = hash_float(hash_u32(h)), side = 6.0f * (hash_float(hash_u32(h + 1)) - 0.5f);
        const float down = 0.6f + 34.0f * r * r * r, size = 0.22f + 1.5f * powf(hash_float(hash_u32(h + 2)), 4.0f);
        const vec2_t p = mad2(mad2(f->pos, f->out, down), vec2(-f->out.y, f->out.x), side);
        const ground_info_t g = ground_info(p.x, p.y);
        // they collect in heaps, and further down there are only a few
        const bool heap = noise2(p.x * 0.09f, p.y * 0.09f, 820) > 0.02f * down - 0.25f;
        if (heap && g.road > 1.5f && g.stream > 1.0f) {
            columns[num++] = basalt_block(p.x, p.y, size, h);
        }
    }
    return num;
}

int basalt_cliff(crag_column_t* columns, int max) {
    init_front();
    vec2_t lo = state.front[0].pos, hi = lo;
    for (int i = 1; i < state.num_front; i++) {
        lo = vm_min(lo, state.front[i].pos);
        hi = vm_max(hi, state.front[i].pos);
    }
    state.origin = vec2(lo.x - DEPTH - 4.0f, lo.y - DEPTH - 4.0f);
    state.nx = (int)((hi.x - lo.x + 2.0f * DEPTH + 8.0f) / SPACING);
    state.nz = (int)((hi.y - lo.y + 2.0f * DEPTH + 8.0f) / ROW);
    state.cells = malloc((size_t)(state.nx * state.nz) * sizeof(cell_t));
    for (int i = 0; i < state.nx * state.nz; i++) {
        state.cells[i] = make_cell(i % state.nx, i / state.nx);
    }
    int num = 0;
    const int num_sections = (int)((float)state.num_front * STEP / SECTION) + 1;
    for (int section = 0; section < num_sections; section++) {
        const int first = num;
        for (int i = 0; i < state.nx * state.nz && num < max; i++) {
            if (state.cells[i].section == section && make_column(i % state.nx, i / state.nx, &columns[num])) {
                num++;
            }
        }
        num += add_blocks(&columns[num], max - num, section);
        for (int i = first; i < num; i++) {
            columns[i].section = section;
        }
    }
    free(state.cells);
    state.cells = 0;
    return num;
}
