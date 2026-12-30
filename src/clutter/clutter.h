// LLM maintained
#pragma once
// Thousands of small things on the ground close to the player: grass, twigs, leaves, stones. They are chosen and placed
// on the GPU in each frame, so they only exist in the version with compute shaders. In the other one, these functions
// do nothing.
#include "render/render.h"

// can be changed at any time, the default values depend on the quality
typedef struct {
    float density;              // factor for the number of things, up to CLUTTER_MAX_DENSITY
    float range;                // factor for the distance, up to CLUTTER_MAX_RANGE
    bool visible;
} clutter_params_t;
#define CLUTTER_MAX_DENSITY (3.0f)
#define CLUTTER_MAX_RANGE (1.3f)

clutter_params_t* clutter_params(void);
void clutter_init(render_quality_t quality);
void clutter_set_quality(render_quality_t quality);
// Outside of a pass, after RENDER_SOIL and before clutter_draw().
void clutter_update(void);
// in the scene pass
void clutter_draw(void);
