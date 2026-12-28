// LLM maintained
#pragma once
// Colors for textures: linear to sRGB with 8 bits.
#include "base/common.h"

static inline uint8_t srgb8_exact(float x) {
    return to_u8(powf(sat(x), 1.0f / 2.2f));
}

// The same result as above, but powf() is too slow for each pixel of a large texture.
static inline uint8_t linear_to_srgb8(float x) {
    enum { NUM_STARTS = 4096 };
    static uint8_t start[NUM_STARTS + 1];
    static float lowest[257];               // the lowest input for each result
    if (lowest[256] == 0.0f) {
        for (int i = 1; i < 256; i++) {
            float lo = 0.0f, hi = 1.0f;
            for (float mid = 0.5f; mid > lo && mid < hi; mid = 0.5f * (lo + hi)) {
                if (srgb8_exact(mid) >= i) {
                    hi = mid;
                } else {
                    lo = mid;
                }
            }
            lowest[i] = hi;
        }
        for (int i = 0; i <= NUM_STARTS; i++) {
            start[i] = srgb8_exact((float)i / (float)NUM_STARTS);
        }
        lowest[256] = 2.0f;
    }
    const float c = sat(x);
    int res = start[(int)(c * (float)NUM_STARTS)];
    while (c >= lowest[res + 1]) {
        res++;
    }
    return (uint8_t)res;
}
