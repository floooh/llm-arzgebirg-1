// LLM maintained
#pragma once
// What is in the sky, and what light comes from it: the sun, the moon, the stars and the clouds.
#include "render/render.h"

typedef struct {
    render_quality_t quality;
} sky_init_t;

typedef struct {
    vec3_t eye;
    int day;                    // nights since 28 August 1450
    float hour;                 // time of day
    float weather;              // 0: clear sky, 1: heavy clouds
    float fog;                  // 0: none, 0.5: the valleys are full of it, 1: everywhere
    float time;                 // for animations, seconds
    bool all;                   // the screen is black, all clouds can be made at once
} sky_frame_t;

// Can be changed at any time, the default values are in sky.c.
typedef struct {
    float sun, moon, stars, milky_way;      // factors for the light
    float cloud_speed;                      // meters per second
} sky_params_t;

// after render_init()
void sky_init(const sky_init_t* desc);
// for the clouds
void sky_set_quality(render_quality_t quality);
sky_params_t* sky_params(void);
// Must be called before render_begin_frame(), which needs the result. Also draws a part of the clouds into a texture.
render_light_t sky_update(const sky_frame_t* frame);
// in the scene pass
void sky_draw(void);
// for sky_with_clouds() in sky.glsl, instead of the materials
void sky_bind_clouds(sg_bindings* bind);
