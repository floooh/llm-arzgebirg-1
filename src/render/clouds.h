// LLM maintained
#pragma once
// Clouds with volume. They are too expensive for each frame, so there's a picture of the whole sky, and a new one is
// always being made, a small part in each frame.
#include "render/render.h"

// how the clouds look at some point in time
typedef struct {
    vec3_t eye, sun;
    float cover;
    vec2_t movement;
    float change;           // of the shapes, in meters
} clouds_t;

// For sky_with_clouds() in common.glsl: the pictures 'a' and 'b' were made with these clouds, and 'mix' is between
// them.
typedef struct {
    clouds_t a, b;
    float mix;
} clouds_state_t;

void clouds_init(void);
// Before the scene pass. 'size': pixels in each direction. 'all': the screen is black, make everything at once
clouds_state_t clouds_draw(const clouds_t* now, int size, int steps, bool all);
sg_view clouds_map(void);
sg_view clouds_picture(int i);
