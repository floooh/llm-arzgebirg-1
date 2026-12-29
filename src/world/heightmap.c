// LLM maintained
#include <stdlib.h>
#include <string.h>
#include <assert.h>
#include "world/heightmap.h"
#include "world/coords.h"
#include "height.h"

// must be the same as in tools/elevation.py
#define NUM_CTX (8)
#define PROB_BITS (12)
#define PROB_INIT (1 << (PROB_BITS - 1))
#define PROB_SHIFT (5)
#define NUM_UNARY (12)
#define NUM_EXP (20)
#define HEADER_SIZE (14)
#define N HEIGHTMAP_SIZE
#define OUTER_N (512)
#define OUTER_CELL (OUTER_SIZE / OUTER_N)
#define NUM_BORDER (4 * 256)        // points around the map
#define BORDER_FADE (2500.0f)       // where the surroundings have their real height again
#define DETAIL_FADE (350.0f)        // how far small details of the border continue

typedef struct {
    int zero[NUM_CTX], sign, unary[NUM_CTX][NUM_UNARY], exp[NUM_EXP], raw[NUM_EXP];
} probs_t;

static struct {
    float height[N * N];
    float outer[OUTER_N * OUTER_N];
    float lowest;
} state;

static struct {
    const uint8_t* ptr;
    const uint8_t* end;
    uint32_t range, code;
    int size;
    int* rec;
    uint8_t* mag;
    probs_t probs;
} dec;

static uint8_t next_byte(void) {
    return dec.ptr < dec.end ? *dec.ptr++ : 0;
}

static bool decode_bit(int* prob) {
    const uint32_t bound = (dec.range >> PROB_BITS) * (uint32_t)*prob;
    const bool bit = dec.code >= bound;
    if (bit) {
        dec.code -= bound;
        dec.range -= bound;
        *prob -= *prob >> PROB_SHIFT;
    } else {
        dec.range = bound;
        *prob += ((1 << PROB_BITS) - *prob) >> PROB_SHIFT;
    }
    while (dec.range < (1u << 24)) {
        dec.range <<= 8;
        dec.code = (dec.code << 8) | next_byte();
    }
    return bit;
}

static int decode_value(int ctx) {
    probs_t* p = &dec.probs;
    if (!decode_bit(&p->zero[ctx])) {
        return 0;
    }
    const int sign = decode_bit(&p->sign) ? -1 : 1;
    for (int i = 0; i < NUM_UNARY; i++) {
        if (!decode_bit(&p->unary[ctx][i])) {
            return sign * (i + 1);
        }
    }
    int bits = 0;
    while (bits < NUM_EXP - 1 && decode_bit(&p->exp[bits])) {
        bits++;
    }
    int value = 1;
    for (int i = bits - 1; i >= 0; i--) {
        value = (value << 1) | (decode_bit(&p->raw[i]) ? 1 : 0);
    }
    return sign * (value - 1 + NUM_UNARY + 1);
}

static void reset_probs(void) {
    int* p = (int*)&dec.probs;
    for (int i = 0; i < (int)(sizeof(probs_t) / sizeof(int)); i++) {
        p[i] = PROB_INIT;
    }
}

static void decode_sample(int x, int y, int s, int pred, int quant) {
    const int n = dec.size;
    int near_mag = 0;
    near_mag += x >= s ? dec.mag[y * n + x - s] : 0;
    near_mag += y >= s ? dec.mag[(y - s) * n + x] : 0;
    near_mag += (x >= s && y >= s) ? dec.mag[(y - s) * n + x - s] : 0;
    near_mag += (x + s < n && y >= s) ? dec.mag[(y - s) * n + x + s] : 0;
    const int m = near_mag;
    const int ctx = m < 4 ? m : (m < 7 ? 4 : (m < 12 ? 5 : (m < 24 ? 6 : 7)));
    const int r = decode_value(ctx);
    dec.rec[y * n + x] = pred + r * quant;
    dec.mag[y * n + x] = (uint8_t)clampi(abs(r), 0, 255);
}

typedef struct { bool valid; int value; } pred_t;

static pred_t get_known(int x, int y) {
    const int n = dec.size;
    const bool valid = x >= 0 && x < n && y >= 0 && y < n;
    return (pred_t){ .valid = valid, .value = valid ? dec.rec[y * n + x] : 0 };
}

static pred_t predict_line(int x, int y, int dx, int dy) {
    const pred_t a = get_known(x - 3 * dx, y - 3 * dy);
    const pred_t b = get_known(x - dx, y - dy);
    const pred_t c = get_known(x + dx, y + dy);
    const pred_t d = get_known(x + 3 * dx, y + 3 * dy);
    if (!b.valid) {
        return c;
    }
    if (!c.valid) {
        return b;
    }
    if (!a.valid || !d.valid) {
        return (pred_t){ .valid = true, .value = (b.value + c.value + 1) >> 1 };
    }
    return (pred_t){ .valid = true, .value = (9 * (b.value + c.value) - a.value - d.value + 8) >> 4 };
}

static int predict(int x, int y, int dx0, int dy0, int dx1, int dy1) {
    const pred_t a = predict_line(x, y, dx0, dy0);
    const pred_t b = predict_line(x, y, dx1, dy1);
    if (!a.valid) {
        return b.value;
    }
    return b.valid ? (a.value + b.value + 1) >> 1 : a.value;
}

// returns the lowest elevation, the heights are relative to it
static float decode(const uint8_t* data, size_t num_bytes, int n, float* out) {
    assert(memcmp(data, "HGT1", 4) == 0);
    uint16_t size, unit;
    float lowest;
    memcpy(&size, data + 4, 2);
    memcpy(&unit, data + 6, 2);
    memcpy(&lowest, data + 8, 4);
    assert(size == n);
    (void)size;
    const int first_step = data[12], num_levels = data[13];
    const uint8_t* quant = data + HEADER_SIZE;
    dec.size = n;
    dec.ptr = quant + num_levels;
    dec.end = data + num_bytes;
    dec.range = 0xFFFFFFFF;
    dec.code = 0;
    for (int i = 0; i < 5; i++) {
        dec.code = (dec.code << 8) | next_byte();
    }
    dec.rec = calloc((size_t)(n * n), sizeof(int));
    dec.mag = calloc((size_t)(n * n), 1);
    reset_probs();
    int s = first_step;
    for (int y = 0; y < n; y += s) {
        for (int x = 0; x < n; x += s) {
            const int pred = x > 0 ? dec.rec[y * n + x - s] : (y > 0 ? dec.rec[(y - s) * n + x] : 0);
            decode_sample(x, y, s, pred, quant[0]);
        }
    }
    for (int level = 1; level < num_levels; level++) {
        const int h = s / 2, q = quant[level];
        reset_probs();
        for (int y = h; y < n; y += s) {
            for (int x = h; x < n; x += s) {
                decode_sample(x, y, s, predict(x, y, h, h, h, -h), q);
            }
        }
        reset_probs();
        for (int y = 0; y < n; y += h) {
            for (int x = (y / h) % 2 == 0 ? h : 0; x < n; x += s) {
                decode_sample(x, y, h, predict(x, y, h, 0, 0, h), q);
            }
        }
        s = h;
    }
    for (int i = 0; i < n * n; i++) {
        out[i] = (float)dec.rec[i] * HEIGHT_SCALE / (float)unit;
    }
    free(dec.rec);
    free(dec.mag);
    return lowest;
}

vec2_t world_from_utm(int e, int n) {
    return coords_from_utm((utm_t){ e, n });
}

const float* world_heightmap_data(void) {
    return state.height;
}

// Uniform cubic B-spline, this also removes the steps from the quantization. 'fx' and 'fz' are in samples.
static float sample(const float* height, int n, float fx, float fz) {
    const float ix = floorf(fx), iz = floorf(fz);
    const float tx = fx - ix, tz = fz - iz;
    const float sx = 1.0f - tx, sz = 1.0f - tz;
    const float wx[4] = {
        sx * sx * sx,
        3.0f * tx * tx * tx - 6.0f * tx * tx + 4.0f,
        3.0f * sx * sx * sx - 6.0f * sx * sx + 4.0f,
        tx * tx * tx,
    };
    const float wz[4] = {
        sz * sz * sz,
        3.0f * tz * tz * tz - 6.0f * tz * tz + 4.0f,
        3.0f * sz * sz * sz - 6.0f * sz * sz + 4.0f,
        tz * tz * tz,
    };
    int cx[4];
    for (int i = 0; i < 4; i++) {
        cx[i] = clampi((int)ix - 1 + i, 0, n - 1);
    }
    float sum = 0.0f;
    for (int j = 0; j < 4; j++) {
        const float* row = &height[clampi((int)iz - 1 + j, 0, n - 1) * n];
        sum += wz[j] * (wx[0] * row[cx[0]] + wx[1] * row[cx[1]] + wx[2] * row[cx[2]] + wx[3] * row[cx[3]]);
    }
    return sum / 36.0f;
}

static float sample_inner(float x, float z) {
    return sample(state.height, N, (x + WORLD_HALF) / HEIGHTMAP_CELL - 0.5f, (z + WORLD_HALF) / HEIGHTMAP_CELL - 0.5f);
}

static float sample_outer(float x, float z) {
    return sample(state.outer, OUTER_N, (x + OUTER_HALF) / OUTER_CELL - 0.5f, (z + OUTER_HALF) / OUTER_CELL - 0.5f);
}

static vec2_t border_point(float x, float z) {
    return vec2(vm_clamp(x, -WORLD_HALF, WORLD_HALF), vm_clamp(z, -WORLD_HALF, WORLD_HALF));
}

// position along the border, for a point on it
static float border_coord(vec2_t p) {
    const float u = (p.x + WORLD_HALF) / WORLD_SIZE, v = (p.y + WORLD_HALF) / WORLD_SIZE;
    if (p.y <= -WORLD_HALF) {
        return u;
    }
    if (p.x >= WORLD_HALF) {
        return 1.0f + v;
    }
    return p.y >= WORLD_HALF ? 3.0f - u : 4.0f - v;
}

// The outer data has another source, and it contains the trees. So it's moved to the height of the border.
static void fit_outer(void) {
    float offset[NUM_BORDER], smoothed[NUM_BORDER];
    for (int i = 0; i < NUM_BORDER; i++) {
        const float t = (float)(i % (NUM_BORDER / 4)) / (NUM_BORDER / 4) * WORLD_SIZE - WORLD_HALF;
        const vec2_t p[4] = {
            vec2(t, -WORLD_HALF), vec2(WORLD_HALF, t), vec2(-t, WORLD_HALF), vec2(-WORLD_HALF, -t),
        };
        const vec2_t q = p[i / (NUM_BORDER / 4)];
        offset[i] = sample_inner(q.x, q.y) - sample_outer(q.x, q.y);
    }
    for (int i = 0; i < NUM_BORDER; i++) {
        float sum = 0.0f;
        for (int k = -6; k <= 6; k++) {
            sum += offset[(i + k + NUM_BORDER) % NUM_BORDER];
        }
        smoothed[i] = sum / 13.0f;
    }
    for (int i = 0; i < OUTER_N * OUTER_N; i++) {
        const float x = ((float)(i % OUTER_N) + 0.5f) * OUTER_CELL - OUTER_HALF;
        const float z = ((float)(i / OUTER_N) + 0.5f) * OUTER_CELL - OUTER_HALF;
        const float dist = coords_outside(x, z);
        if (fmaxf(fabsf(x), fabsf(z)) < WORLD_HALF - 3.0f * OUTER_CELL) {
            // never used
            continue;
        }
        if (dist == 0.0f) {
            // the average, for the interpolation at the border
            float sum = 0.0f;
            for (int k = 0; k < 16; k++) {
                sum += sample_inner(x + ((float)(k % 4) - 1.5f) * 25.0f, z + ((float)(k / 4) - 1.5f) * 25.0f);
            }
            state.outer[i] = sum / 16.0f;
        } else if (dist < BORDER_FADE) {
            const float f = border_coord(border_point(x, z)) * (NUM_BORDER / 4);
            const int k = (int)f;
            const float o = mix(smoothed[k % NUM_BORDER], smoothed[(k + 1) % NUM_BORDER], f - (float)k);
            state.outer[i] += o * smooth(BORDER_FADE, 0.0f, dist);
        }
    }
}

void heightmap_init(void) {
    state.lowest = decode(embed_height_bin, sizeof(embed_height_bin), N, state.height);
    const float offset = decode(embed_outer_bin, sizeof(embed_outer_bin), OUTER_N, state.outer) - state.lowest;
    for (int i = 0; i < OUTER_N * OUTER_N; i++) {
        state.outer[i] += offset * HEIGHT_SCALE;
    }
    fit_outer();
}

float world_heightmap_sample(float x, float z) {
    const float dist = coords_outside(x, z);
    if (dist == 0.0f) {
        return sample_inner(x, z);
    }
    float h = sample_outer(x, z);
    if (dist < DETAIL_FADE) {
        // no step at the border
        const vec2_t p = border_point(x, z);
        h += (sample_inner(p.x, p.y) - sample_outer(p.x, p.y)) * smooth(DETAIL_FADE, 0.0f, dist);
    }
    // the end of the data disappears behind the last mountains
    const float end = fmaxf(fabsf(x), fabsf(z)) - OUTER_HALF;
    return end > -500.0f ? mix(h, -200.0f, smooth(-500.0f, 1500.0f, end)) : h;
}

float world_heightmap_altitude(float y) {
    return state.lowest + y / HEIGHT_SCALE;
}
