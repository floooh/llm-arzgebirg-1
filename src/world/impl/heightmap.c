// LLM maintained
//
// Decodes the elevation data which is embedded into the program, and interpolates it. There are two square grids in the
// same format: height.bin is the map, outer.bin the surroundings. The encoder is encode() in tools/elevation.py, both
// must be changed together.
//
// The format is our own, but uses known techniques: hierarchical interpolation with context-adaptive range coding.
//
// The file, all values are little endian:
//
//      char[4]     magic 'HGT1'
//      uint16      size of the grid in samples
//      uint16      unit, steps per meter
//      float32     lowest elevation in meters, the samples are relative to it
//      uint8       step of the coarsest grid in samples
//      uint8       number of levels
//      uint8[]     quantizer of each level, in units
//      ...         the bits from the range coder, up to the end
//
// The decoder goes from coarse to fine, and works with integers in units:
//
// 1. Level 0 has only each 64th sample in both directions ('first step' in the file). A sample is predicted from the
//    one to the left, the first one in a row from the one above.
// 2. Each further level halves the step, in two passes. The first one adds the centers of the squares (x), predicted
//    along both diagonals. The second one adds the middle of the edges (+), predicted along the row and the column:
//
//      o . o       o . o       o + o
//      . . .  ->   . x .  ->   + x +
//      o . o       o . o       o + o
//
// 3. The data only contains the difference to the prediction, divided by the quantizer and rounded. So a sample is
//    prediction + difference * quantizer, and its error is at most half of the quantizer. The encoder predicts from
//    the decoded values, not from the original ones, so errors don't add up.
// 4. Terrain is smooth, so most differences are zero or small. A difference is stored as a few yes/no decisions, see
//    decode_value(). The range coder needs much less than one bit for a decision which is easy to guess. For this, it
//    keeps a probability for each kind of decision, and adapts it after each one.
// 5. Rough places are next to other rough places. So there are 8 sets of probabilities for the size of a difference,
//    and the differences of the neighbours select one of them (the context).
//
#include <stdlib.h>
#include <string.h>
#include <assert.h>
#include "world/heightmap.h"
#include "world/impl/heightmap_internal.h"
#include "world/world.h"
#include "world/impl/coords.h"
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

// Probabilities of all decisions in decode_value(): how likely a 0 is, in 1/4096.
typedef struct {
    int zero[NUM_CTX], sign, unary[NUM_CTX][NUM_UNARY], exp[NUM_EXP], raw[NUM_EXP];
} probs_t;

static struct {
    float height[N * N];
    float outer[OUTER_N * OUTER_N];
    float lowest;
} state;

// only used while decoding
static struct {
    const uint8_t* ptr;
    const uint8_t* end;
    uint32_t range, code;   // current interval, and the position of the data in it
    int size;
    int* rec;               // decoded samples, in units
    uint8_t* mag;           // size of the stored difference of each sample, for the context
    probs_t probs;
} dec;

// Next byte of the data, or 0 after the end.
static uint8_t next_byte(void) {
    return dec.ptr < dec.end ? *dec.ptr++ : 0;
}

// Decodes one decision with the binary range coder from LZMA. The probability splits the current interval into a part
// for 0 and a part for 1, and the data says which one it is. Then the probability moves by 1/32 towards the result.
// When the interval gets too small, the next byte makes it larger again.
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

// Decodes a difference, in steps of the quantizer. The decisions are: is it 0, the sign, then for each size from 1 to
// 12 if it's larger. The rare values from 13 on are an Exp-Golomb code: first the number of bits, then the bits.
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

// Forgets everything about the probabilities. Each pass starts with this, because its differences have another size.
static void reset_probs(void) {
    int* p = (int*)&dec.probs;
    for (int i = 0; i < (int)(sizeof(probs_t) / sizeof(int)); i++) {
        p[i] = PROB_INIT;
    }
}

// Decodes the sample at (x,y), 'pred' is its prediction. The context comes from the differences of the neighbours to
// the left and above with a distance of 's', they are always decoded before this one.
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

// A sample or a prediction, not valid when it would be outside of the grid.
typedef struct { bool valid; int value; } pred_t;

// The decoded sample at (x,y).
static pred_t get_known(int x, int y) {
    const int n = dec.size;
    const bool valid = x >= 0 && x < n && y >= 0 && y < n;
    return (pred_t){ .valid = valid, .value = valid ? dec.rec[y * n + x] : 0 };
}

// Predicts the sample at (x,y) from the four known ones on a line through it, at -3, -1, 1 and 3 times (dx,dy). This is
// a cubic curve through them with the weights -1, 9, 9, -1. Near the border, it's the average of the two next to the
// sample, or only one of them.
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

// Predicts the sample at (x,y) as the average of two lines through it.
static int predict(int x, int y, int dx0, int dy0, int dx1, int dy1) {
    const pred_t a = predict_line(x, y, dx0, dy0);
    const pred_t b = predict_line(x, y, dx1, dy1);
    if (!a.valid) {
        return b.value;
    }
    return b.valid ? (a.value + b.value + 1) >> 1 : a.value;
}

// Decodes a whole grid with n*n samples, see the start of this file. 'out' is in world space units, relative to the
// lowest elevation. Returns the lowest elevation in meters above sea level.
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
    // the first byte is always 0, like in LZMA
    for (int i = 0; i < 5; i++) {
        dec.code = (dec.code << 8) | next_byte();
    }
    dec.rec = calloc((size_t)(n * n), sizeof(int));
    dec.mag = calloc((size_t)(n * n), 1);
    reset_probs();
    // the coarsest grid
    int s = first_step;
    for (int y = 0; y < n; y += s) {
        for (int x = 0; x < n; x += s) {
            const int pred = x > 0 ? dec.rec[y * n + x - s] : (y > 0 ? dec.rec[(y - s) * n + x] : 0);
            decode_sample(x, y, s, pred, quant[0]);
        }
    }
    for (int level = 1; level < num_levels; level++) {
        const int h = s / 2, q = quant[level];
        // the centers of the squares
        reset_probs();
        for (int y = h; y < n; y += s) {
            for (int x = h; x < n; x += s) {
                decode_sample(x, y, s, predict(x, y, h, h, h, -h), q);
            }
        }
        // the middle of the edges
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

// All samples of the map, row by row from north to south.
const float* heightmap_data(void) {
    return state.height;
}

// Interpolates a grid with a uniform cubic B-spline over 4x4 samples, this also removes the steps from the
// quantization. 'fx' and 'fz' are in samples, a full number is the center of a sample.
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

// Height from the data of the map, for a position in world space.
static float sample_inner(float x, float z) {
    return sample(state.height, N, (x + WORLD_HALF) / HEIGHTMAP_CELL - 0.5f, (z + WORLD_HALF) / HEIGHTMAP_CELL - 0.5f);
}

// Height from the data of the surroundings, for a position in world space.
static float sample_outer(float x, float z) {
    return sample(state.outer, OUTER_N, (x + OUTER_HALF) / OUTER_CELL - 0.5f, (z + OUTER_HALF) / OUTER_CELL - 0.5f);
}

// The closest point on the border of the map, for a point outside.
static vec2_t border_point(float x, float z) {
    return vec2(vm_clamp(x, -WORLD_HALF, WORLD_HALF), vm_clamp(z, -WORLD_HALF, WORLD_HALF));
}

// Position along the border for a point on it: 0 to 4, one for each side, clockwise from the corner in the north-west.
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

// The outer data has another source, and it contains the trees. So it's moved to the height of the border: this
// measures the difference between both along the border, smooths it, and adds it to the samples outside, less and less
// with the distance. The samples just inside of the border are replaced with the heights of the map.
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

// Decodes both grids. Afterwards, the heights of both are relative to the lowest point of the map.
void heightmap_init(void) {
    state.lowest = decode(embed_height_bin, sizeof(embed_height_bin), N, state.height);
    const float offset = decode(embed_outer_bin, sizeof(embed_outer_bin), OUTER_N, state.outer) - state.lowest;
    for (int i = 0; i < OUTER_N * OUTER_N; i++) {
        state.outer[i] += offset * HEIGHT_SCALE;
    }
    fit_outer();
}

// Height at any position in world space: from the map, or from the surroundings outside of it. Close to the map, the
// surroundings are adjusted so that both have the same height at the border.
float heightmap_sample(float x, float z) {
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

// From the height in world space back to meters above sea level.
float heightmap_altitude(float y) {
    return state.lowest + y / HEIGHT_SCALE;
}
