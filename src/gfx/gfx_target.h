// LLM maintained
#pragma once
// A texture which is drawn in a render pass, and then used in a shader.
#include "sokol_gfx.h"

typedef struct {
    int width, height;
    sg_image img;
    sg_view att, tex;           // for drawing into it, and for using it in a shader
} gfx_target_t;

gfx_target_t gfx_target_create(int width, int height, sg_pixel_format format, const char* label);
// does nothing if it wasn't created yet
void gfx_target_destroy(gfx_target_t* target);
// for a shader which fills a whole target with one triangle, without vertex buffers
sg_pipeline gfx_target_make_pipeline(const sg_shader_desc* shader, sg_pixel_format format, const char* label);
