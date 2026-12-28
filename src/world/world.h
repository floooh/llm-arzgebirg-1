// LLM maintained
#pragma once
// Coordinates: x is east, y is up, z is south, in meters. The origin is the center of the map.
#include "base/common.h"

#define WORLD_SIZE (10240.0f)
#define WORLD_HALF (0.5f * WORLD_SIZE)
// The surroundings are only for the view, 20 km in each direction.
#define OUTER_SIZE (5.0f * WORLD_SIZE)
#define OUTER_HALF (0.5f * OUTER_SIZE)

// The source area is 14x14 km, distances are compressed to 73%, heights only to 90%.
#define SOURCE_SIZE (14000.0f)
#define SOURCE_CENTER_E (346000.0f)
#define SOURCE_CENTER_N (5600000.0f)
#define WORLD_SCALE (WORLD_SIZE / SOURCE_SIZE)
#define HEIGHT_SCALE (0.9f)

// from ETRS89 / UTM zone 33, in kilometers without the leading digits: E 3xx.xxx, N 5xxx.xxx
static inline vec2_t world_from_utm(float e_km, float n_km) {
    return vec2((e_km - 346.0f) * 1000.0f * WORLD_SCALE, (5600.0f - n_km) * 1000.0f * WORLD_SCALE);
}

// a position in full meters, E 3xxxxx, N 5xxxxxx
typedef struct { int e, n; } utm_t;
typedef struct { const utm_t* points; int num; } utm_line_t;
// for constant tables
#define UTM_LINE(...) { (const utm_t[]){ __VA_ARGS__ }, sizeof((const utm_t[]){ __VA_ARGS__ }) / sizeof(utm_t) }

// how far a position is outside of the map, 0 inside
static inline float world_outside(float x, float z) {
    const float dx = fmaxf(fabsf(x) - WORLD_HALF, 0.0f), dz = fmaxf(fabsf(z) - WORLD_HALF, 0.0f);
    return sqrtf(dx * dx + dz * dz);
}

static inline vec2_t world_from_utm_m(utm_t p) {
    return vec2(((float)p.e - SOURCE_CENTER_E) * WORLD_SCALE, (SOURCE_CENTER_N - (float)p.n) * WORLD_SCALE);
}
