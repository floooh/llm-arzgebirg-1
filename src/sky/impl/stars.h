// LLM maintained
#pragma once
// The stars and planets of 1450, and a meteor now and then.
#include "sokol_gfx.h"
#include "sky/impl/ephemeris.h"

typedef struct {
    ephemeris_t sky;
    float brightness;               // factor
    float limit;                    // magnitude of the faintest visible star, less than STARS_NONE: nothing is drawn
    float moon_radius;              // radians
    float time;                     // seconds
} stars_t;

#define STARS_NONE (-4.0f)
#define STARS_ALL (6.5f)            // in a clear night without the moon

void stars_init(void);
// in the scene pass after the sky, with the bindings of the sky
void stars_draw(const stars_t* stars, const sg_bindings* bind);
