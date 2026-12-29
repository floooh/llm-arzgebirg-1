// LLM maintained
#pragma once
// A color or depth buffer for a render pass, which can then be used as a texture in a shader.
#include "sokol_gfx.h"

typedef struct {
    int width, height;
    sg_pixel_format format;     // a depth format: this is a depth buffer
    int sample_count;           // 0 is the same as 1
    bool resolve;               // gets the result of a pass with more than one sample
    const char* label;
} gfx_target_desc_t;

typedef struct {
    int width, height;
    sg_image img;
    sg_view att;                // for the attachments of a pass
    sg_view tex;                // for shaders. Doesn't exist with more than one sample
} gfx_target_t;

gfx_target_t gfx_target_create(const gfx_target_desc_t* desc);
// does nothing if it wasn't created yet
void gfx_target_destroy(gfx_target_t* target);
// for a shader which fills a whole target with one triangle, without vertex buffers
sg_pipeline gfx_target_make_pipeline(const sg_shader_desc* shader, sg_pixel_format format, const char* label);
