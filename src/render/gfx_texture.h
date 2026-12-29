// LLM maintained
#pragma once
// Creates a texture with the pixels from procgen/pixels.h.
#include "sokol_gfx.h"
#include "procgen/pixels.h"

typedef struct {
    sg_image img;
    sg_view view;
} gfx_texture_t;

// An array texture if there's more than one layer. The pixels can be freed after it.
gfx_texture_t gfx_texture_create(const pixels_t* pixels, const char* label);
