// LLM maintained
#pragma once
// Small building blocks for computing samples.
#include "base/common.h"

#define BLOCK_SIZE (64)         // samples which are computed at once, parameters only change in between
#define TWO_PI (2.0f * VECMATH_PI)

typedef struct {
    float left[BLOCK_SIZE], right[BLOCK_SIZE];
    float echo[BLOCK_SIZE];     // what the surroundings reflect, see echo.h
} block_t;

typedef struct { float left, right; } stereo_t;

//=== noise ====================================================================
typedef struct { uint32_t state; } noise_t;

// -1 to 1, all frequencies are equally loud
static inline float noise_next(noise_t* n) {
    // a linear congruential generator is fast, and only its highest bits are used
    n->state = n->state * 1664525u + 1013904223u;
    return (float)(int32_t)n->state * (1.0f / 2147483648.0f);
}

//=== filters ==================================================================
// A state variable filter. It stays stable when its frequency changes. See "The Art of VA Filter Design" by
// V. Zavalishin.
typedef struct { float g, k, a; } filter_params_t;
typedef struct { float s1, s2; } filter_t;
typedef struct { float low, band, high; } filter_out_t;

// 'q': 0.5 to 0.7 for a soft edge, more is a narrow band
static inline filter_params_t filter_params(float freq, float q, float rate) {
    const float g = tanf(VECMATH_PI * fminf(freq / rate, 0.45f)), k = 1.0f / q;
    return (filter_params_t){ .g = g, .k = k, .a = 1.0f / (1.0f + g * (g + k)) };
}

// 'band' has the gain 1 in its center
static inline filter_out_t filter_next(filter_t* f, const filter_params_t* p, float x) {
    const float high = (x - (p->g + p->k) * f->s1 - f->s2) * p->a;
    const float v1 = p->g * high, band = v1 + f->s1;
    const float v2 = p->g * band, low = v2 + f->s2;
    f->s1 = band + v1;
    f->s2 = low + v2;
    return (filter_out_t){ .low = low, .band = band * p->k, .high = high };
}

// a simple lowpass, factor for: y += a * (x - y)
static inline float lowpass_factor(float freq, float rate) {
    return 1.0f - expf(-TWO_PI * fminf(freq / rate, 0.5f));
}

// very small numbers are slow on some CPUs
static inline float flush(float x) {
    return fabsf(x) < 1e-15f ? 0.0f : x;
}

//=== waves ====================================================================
// 'phase' is 0 to 1 for one period. The error is below 0.1 %, and it's much faster than sinf().
static inline float fast_sin(float phase) {
    const float x = 4.0f * (phase - floorf(phase + 0.5f)), y = x * (2.0f - fabsf(x));
    return y * (0.775f + 0.225f * fabsf(y));
}

static inline float db_to_gain(float db) {
    return powf(10.0f, db / 20.0f);
}
