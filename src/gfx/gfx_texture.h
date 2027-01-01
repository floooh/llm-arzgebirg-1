// LLM maintained
#pragma once
// A texture with pixels from memory, and the view which is needed to use it in a shader.
#include <stdbool.h>
#include <stddef.h>
#include "sokol_gfx.h"

typedef enum {
    GFX_FORMAT_RGBA8,
    GFX_FORMAT_RG8,
    GFX_FORMAT_RGBA16F,
} gfx_format_t;

typedef struct {
    int width, height;          // of the first mip level
    int depth;                  // more than 1: a 3D texture
    int num_layers;             // more than 1: an array texture
    int num_mips;               // 0 is the same as 1
    int skip_mips;              // that many of the largest mip levels are left out, to save memory. Not for 3D textures
    gfx_format_t format;
    // the pixels change later, see the usage flags of sokol with the same names. Without 'data' then
    bool write_transient, copy_dst;
    const void* data;           // all mip levels, the largest one first. Isn't needed any more after it
    size_t size;                // in bytes
    const char* label;
} gfx_texture_desc_t;

typedef struct {
    sg_image img;
    sg_view view;
} gfx_texture_t;

gfx_texture_t gfx_texture_create(const gfx_texture_desc_t* desc);
// does nothing if it wasn't created yet
void gfx_texture_destroy(gfx_texture_t* tex);
