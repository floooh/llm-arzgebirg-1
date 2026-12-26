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
