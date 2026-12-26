// LLM maintained
#include <stdlib.h>
#include <string.h>
#include <assert.h>
#include "world/heightmap.h"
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

typedef struct {
    int zero[NUM_CTX], sign, unary[NUM_CTX][NUM_UNARY], exp[NUM_EXP], raw[NUM_EXP];
} probs_t;

static struct {
    float height[N * N];
    float lowest;
} state;

static struct {
    const uint8_t* ptr;
    const uint8_t* end;
    uint32_t range, code;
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
    int near_mag = 0;
    near_mag += x >= s ? dec.mag[y * N + x - s] : 0;
    near_mag += y >= s ? dec.mag[(y - s) * N + x] : 0;
    near_mag += (x >= s && y >= s) ? dec.mag[(y - s) * N + x - s] : 0;
    near_mag += (x + s < N && y >= s) ? dec.mag[(y - s) * N + x + s] : 0;
    const int m = near_mag;
    const int ctx = m < 4 ? m : (m < 7 ? 4 : (m < 12 ? 5 : (m < 24 ? 6 : 7)));
    const int r = decode_value(ctx);
    dec.rec[y * N + x] = pred + r * quant;
    dec.mag[y * N + x] = (uint8_t)clampi(abs(r), 0, 255);
}

typedef struct { bool valid; int value; } pred_t;

static pred_t get_known(int x, int y) {
    const bool valid = x >= 0 && x < N && y >= 0 && y < N;
    return (pred_t){ .valid = valid, .value = valid ? dec.rec[y * N + x] : 0 };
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

void heightmap_init(void) {
    const uint8_t* data = embed_height_bin;
    assert(memcmp(data, "HGT1", 4) == 0);
    uint16_t size, unit;
    memcpy(&size, data + 4, 2);
    memcpy(&unit, data + 6, 2);
    memcpy(&state.lowest, data + 8, 4);
    assert(size == N);
    const int first_step = data[12], num_levels = data[13];
    const uint8_t* quant = data + HEADER_SIZE;
    dec.ptr = quant + num_levels;
    dec.end = data + sizeof(embed_height_bin);
    dec.range = 0xFFFFFFFF;
    for (int i = 0; i < 5; i++) {
        dec.code = (dec.code << 8) | next_byte();
    }
    dec.rec = calloc(N * N, sizeof(int));
    dec.mag = calloc(N * N, 1);
    reset_probs();
    int s = first_step;
    for (int y = 0; y < N; y += s) {
        for (int x = 0; x < N; x += s) {
            const int pred = x > 0 ? dec.rec[y * N + x - s] : (y > 0 ? dec.rec[(y - s) * N + x] : 0);
            decode_sample(x, y, s, pred, quant[0]);
        }
    }
    for (int level = 1; level < num_levels; level++) {
        const int h = s / 2, q = quant[level];
        reset_probs();
        for (int y = h; y < N; y += s) {
            for (int x = h; x < N; x += s) {
                decode_sample(x, y, s, predict(x, y, h, h, h, -h), q);
            }
        }
        reset_probs();
        for (int y = 0; y < N; y += h) {
            for (int x = (y / h) % 2 == 0 ? h : 0; x < N; x += s) {
                decode_sample(x, y, h, predict(x, y, h, 0, 0, h), q);
            }
        }
        s = h;
    }
    for (int i = 0; i < N * N; i++) {
        state.height[i] = (float)dec.rec[i] * HEIGHT_SCALE / (float)unit;
    }
    free(dec.rec);
    free(dec.mag);
}

float* heightmap_data(void) {
    return state.height;
}

static int mirror(int i) {
    i &= 2 * N - 1;
    return i < N ? i : 2 * N - 1 - i;
}

float heightmap_sample(float x, float z) {
    // uniform cubic B-spline, this also removes the steps from the quantization
    const float fx = (x + WORLD_HALF) / HEIGHTMAP_CELL - 0.5f, fz = (z + WORLD_HALF) / HEIGHTMAP_CELL - 0.5f;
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
        cx[i] = mirror((int)ix - 1 + i);
    }
    float sum = 0.0f;
    for (int j = 0; j < 4; j++) {
        const float* row = &state.height[mirror((int)iz - 1 + j) * N];
        sum += wz[j] * (wx[0] * row[cx[0]] + wx[1] * row[cx[1]] + wx[2] * row[cx[2]] + wx[3] * row[cx[3]]);
    }
    return sum / 36.0f;
}

float heightmap_altitude(float y) {
    return state.lowest + y / HEIGHT_SCALE;
}
