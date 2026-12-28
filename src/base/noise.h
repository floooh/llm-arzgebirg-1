// LLM maintained
#pragma once
// Hashes and gradient noise. The same functions exist in shader code (noise.glsl), but they don't return the same
// numbers.
#include "base/common.h"

static inline uint32_t hash_u32(uint32_t x) {
    x ^= x >> 16;
    x *= 0x7FEB352Du;
    x ^= x >> 15;
    x *= 0x846CA68Bu;
    x ^= x >> 16;
    return x;
}

static inline uint32_t hash2(int x, int y) {
    return hash_u32((uint32_t)x * 0x9E3779B1u ^ hash_u32((uint32_t)y));
}

static inline uint32_t hash3(int x, int y, int z) {
    return hash_u32(hash2(x, y) ^ ((uint32_t)z * 0x85EBCA77u));
}

// 0 <= x < 1
static inline float hash_float(uint32_t h) {
    return (float)(h >> 8) / 16777216.0f;
}

static inline float noise_grad(uint32_t h, float x, float y) {
    static const float grad[8][2] = {
        { 1, 0 }, { -1, 0 }, { 0, 1 }, { 0, -1 },
        { 0.7071f, 0.7071f }, { -0.7071f, 0.7071f }, { 0.7071f, -0.7071f }, { -0.7071f, -0.7071f },
    };
    const float* g = grad[h >> 29];
    return g[0] * x + g[1] * y;
}

// about -1..1, the periods are the numbers of cells until it repeats, must be powers of two
static inline float noise2_tiled(float x, float y, int period_x, int period_y, int seed) {
    const float fx = floorf(x), fy = floorf(y);
    const int mask_x = period_x - 1, mask_y = period_y - 1;
    const int x0 = (int)fx & mask_x, y0 = (int)fy & mask_y;
    const int x1 = (x0 + 1) & mask_x, y1 = (y0 + 1) & mask_y;
    const float tx = x - fx, ty = y - fy;
    const float ux = tx * tx * tx * (tx * (tx * 6.0f - 15.0f) + 10.0f);
    const float uy = ty * ty * ty * (ty * (ty * 6.0f - 15.0f) + 10.0f);
    const float a = noise_grad(hash3(x0, y0, seed), tx, ty);
    const float b = noise_grad(hash3(x1, y0, seed), tx - 1.0f, ty);
    const float c = noise_grad(hash3(x0, y1, seed), tx, ty - 1.0f);
    const float d = noise_grad(hash3(x1, y1, seed), tx - 1.0f, ty - 1.0f);
    return 1.5f * mix(mix(a, b, ux), mix(c, d, ux), uy);
}

static inline float noise2(float x, float y, int seed) {
    return noise2_tiled(x, y, 1 << 16, 1 << 16, seed);
}

static inline float fbm2(float x, float y, int octaves, int seed) {
    float sum = 0.0f, amp = 0.5f;
    for (int i = 0; i < octaves; i++) {
        sum += amp * noise2(x, y, seed + i);
        x = x * 2.0f + 17.3f;
        y = y * 2.0f - 9.1f;
        amp *= 0.5f;
    }
    return sum;
}

// noise2_tiled(x[i] * scale, y, ...) for many points, the result is the same. This is much faster when several points
// are in the same cell, because the hashes are the expensive part.
static inline void noise2_tiled_row(
    const float* x, float scale, float y, int num, int period_x, int period_y, int seed, float* out
) {
    static const float grad[8][2] = {
        { 1, 0 }, { -1, 0 }, { 0, 1 }, { 0, -1 },
        { 0.7071f, 0.7071f }, { -0.7071f, 0.7071f }, { 0.7071f, -0.7071f }, { -0.7071f, -0.7071f },
    };
    const float fy = floorf(y), ty = y - fy;
    const float uy = ty * ty * ty * (ty * (ty * 6.0f - 15.0f) + 10.0f);
    const int mask_x = period_x - 1, mask_y = period_y - 1;
    const int y0 = (int)fy & mask_y, y1 = (y0 + 1) & mask_y;
    float last = 1e9f;
    // the part of each corner which doesn't change within a cell
    float ax = 0.0f, ay = 0.0f, bx = 0.0f, by = 0.0f, cx = 0.0f, cy = 0.0f, dx = 0.0f, dy = 0.0f;
    for (int i = 0; i < num; i++) {
        const float px = x[i] * scale, fx = floorf(px), tx = px - fx;
        if (fx != last) {
            last = fx;
            const int x0 = (int)fx & mask_x, x1 = (x0 + 1) & mask_x;
            const float *a = grad[hash3(x0, y0, seed) >> 29], *b = grad[hash3(x1, y0, seed) >> 29];
            const float *c = grad[hash3(x0, y1, seed) >> 29], *d = grad[hash3(x1, y1, seed) >> 29];
            ax = a[0];
            ay = a[1] * ty;
            bx = b[0];
            by = b[1] * ty;
            cx = c[0];
            cy = c[1] * (ty - 1.0f);
            dx = d[0];
            dy = d[1] * (ty - 1.0f);
        }
        const float ux = tx * tx * tx * (tx * (tx * 6.0f - 15.0f) + 10.0f);
        const float top = mix(ax * tx + ay, bx * (tx - 1.0f) + by, ux);
        const float bottom = mix(cx * tx + cy, dx * (tx - 1.0f) + dy, ux);
        out[i] = 1.5f * mix(top, bottom, uy);
    }
}

static inline void noise2_row(const float* x, float scale, float y, int num, int seed, float* out) {
    noise2_tiled_row(x, scale, y, num, 1 << 16, 1 << 16, seed, out);
}
