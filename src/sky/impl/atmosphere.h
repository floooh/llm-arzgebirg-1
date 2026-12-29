// LLM maintained
#pragma once
// Color and brightness of the sky, the sun and the ambient light, from a model of the air. No rendering.
#include "base/common.h"

// The sky as a table, see sky_color() in common.glsl. There are more pixels near to the sun and the horizon:
// x is sqrt(sin(a / 2)), a: angle to the sun around the vertical axis, 0 to 180 degrees
// y is sqrt(sin(b)), b: angle above the horizon, 0 to 90 degrees
#define ATMOSPHERE_WIDTH (64)
#define ATMOSPHERE_HEIGHT (48)

typedef struct {
    vec3_t sun;             // light on a surface which faces the sun
    // Light from the sky and the ground on a surface with the normal n:
    // ambient[0] + n.x * ambient[1] + n.y * ambient[2] + n.z * ambient[3]
    vec3_t ambient[4];
    vec3_t sky;             // average color of the sky
} atmosphere_t;

// It takes a few milliseconds, so it's calculated in parts: atmosphere_begin(), then atmosphere_step() for each part.
// The first 96 are for a table which only changes with the haze.
#define ATMOSPHERE_STEPS (96 + ATMOSPHERE_HEIGHT)
// 'haze': 1 is a normal day
void atmosphere_begin(vec3_t sun_dir, float haze);
void atmosphere_step(int step);
atmosphere_t atmosphere_result(void);
// color for each pixel of the table, row 0 is at the horizon
const vec3_t* atmosphere_pixels(void);
