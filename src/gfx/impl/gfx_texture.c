// LLM maintained
#include <assert.h>
#include <stdint.h>
#include "gfx/gfx_texture.h"

static sg_pixel_format pixel_format(gfx_format_t format) {
    switch (format) {
        case GFX_FORMAT_RG8: return SG_PIXELFORMAT_RG8;
        case GFX_FORMAT_RGBA16F: return SG_PIXELFORMAT_RGBA16F;
        default: return SG_PIXELFORMAT_RGBA8;
    }
}

static size_t pixel_size(gfx_format_t format) {
    switch (format) {
        case GFX_FORMAT_RG8: return 2;
        case GFX_FORMAT_RGBA16F: return 8;
        default: return 4;
    }
}

gfx_texture_t gfx_texture_create(const gfx_texture_desc_t* desc) {
    assert(desc->depth <= 1 || desc->num_layers <= 1);
    const bool is_3d = desc->depth > 1, is_array = desc->num_layers > 1;
    assert(desc->skip_mips >= 0);
    assert(desc->skip_mips == 0 || (!is_3d && desc->data && desc->skip_mips < desc->num_mips));
    size_t start = 0;
    for (int i = 0; i < desc->skip_mips; i++) {
        const size_t layers = is_array ? (size_t)desc->num_layers : 1;
        start += (size_t)(desc->width >> i) * (size_t)(desc->height >> i) * layers * pixel_size(desc->format);
    }
    gfx_texture_t res;
    res.img = sg_make_image(&(sg_image_desc){
        .type = is_3d ? SG_IMAGETYPE_3D : (is_array ? SG_IMAGETYPE_ARRAY : SG_IMAGETYPE_2D),
        .width = desc->width >> desc->skip_mips,
        .height = desc->height >> desc->skip_mips,
        .num_slices = is_3d ? desc->depth : desc->num_layers,
        .num_mipmaps = desc->num_mips - desc->skip_mips,
        .pixel_format = pixel_format(desc->format),
        .usage = { .write_transient = desc->write_transient, .copy_dst = desc->copy_dst },
        .data = { desc->data ? (const uint8_t*)desc->data + start : 0, desc->size - start },
        .label = desc->label,
    });
    res.view = sg_make_view(&(sg_view_desc){ .texture.image = res.img, .label = desc->label });
    return res;
}

void gfx_texture_destroy(gfx_texture_t* tex) {
    if (tex->img.id != SG_INVALID_ID) {
        sg_destroy_view(tex->view);
        sg_destroy_image(tex->img);
    }
    *tex = (gfx_texture_t){ 0 };
}
