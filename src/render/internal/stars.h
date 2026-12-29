// LLM maintained
#pragma once
// The stars and planets of 1450, and a meteor now and then.
#include "sokol_gfx.h"
#include "base/common.h"
#include "render/internal/ephemeris.h"

typedef struct {
    ephemeris_t sky;
    float brightness;               // factor
    float limit;                    // magnitude of the faintest visible star, less than STARS_NONE: nothing is drawn
    float moon_radius;              // radians
    int width, height;              // of the scene
    float yaw;                      // of the camera, meteors start in its direction
    float time;                     // seconds
} stars_t;

#define STARS_NONE (-4.0f)
#define STARS_ALL (6.5f)            // in a clear night without the moon

void stars_init(void);
// in the scene pass after the sky, with the bindings of the sky
void stars_draw(const stars_t* stars, const sg_bindings* bind);
