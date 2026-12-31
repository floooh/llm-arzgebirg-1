// LLM maintained
#pragma once
// Converts real positions to the coordinates of the world. Other directories only need world_from_utm() in world.h.
#include "world/world.h"

// The source area is 14x14 km, distances are compressed to 73%, heights only to 90%.
#define SOURCE_SIZE (14000.0f)
#define SOURCE_CENTER_E (346000.0f)
#define SOURCE_CENTER_N (5600000.0f)
#define WORLD_SCALE (WORLD_SIZE / SOURCE_SIZE)
#define HEIGHT_SCALE (0.9f)

#define OUTER_SIZE (2.0f * OUTER_HALF)

// ETRS89 / UTM zone 33 in full meters, E 3xxxxx, N 5xxxxxx
typedef struct { int e, n; } utm_t;
typedef struct { const utm_t* points; int num; } utm_line_t;
// for constant tables
#define UTM_LINE(...) { (const utm_t[]){ __VA_ARGS__ }, sizeof((const utm_t[]){ __VA_ARGS__ }) / sizeof(utm_t) }

// from a real position to the world
static inline vec2_t coords_from_utm(utm_t p) {
    return vec2(((float)p.e - SOURCE_CENTER_E) * WORLD_SCALE, (SOURCE_CENTER_N - (float)p.n) * WORLD_SCALE);
}

// in kilometers without the leading digits: E 3xx.xxx, N 5xxx.xxx
static inline vec2_t coords_from_km(float e_km, float n_km) {
    return vec2((e_km - 346.0f) * 1000.0f * WORLD_SCALE, (5600.0f - n_km) * 1000.0f * WORLD_SCALE);
}

// how far a position is outside of the map, 0 inside
static inline float coords_outside(float x, float z) {
    const float dx = fmaxf(fabsf(x) - WORLD_HALF, 0.0f), dz = fmaxf(fabsf(z) - WORLD_HALF, 0.0f);
    return sqrtf(dx * dx + dz * dz);
}
