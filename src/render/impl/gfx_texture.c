// LLM maintained
#include <assert.h>
#include "render/gfx_texture.h"

static sg_pixel_format pixel_format(gfx_format_t format) {
    switch (format) {
        case GFX_FORMAT_RG8: return SG_PIXELFORMAT_RG8;
        case GFX_FORMAT_RGBA16F: return SG_PIXELFORMAT_RGBA16F;
        default: return SG_PIXELFORMAT_RGBA8;
    }
}

gfx_texture_t gfx_texture_create(const gfx_texture_desc_t* desc) {
    assert(desc->depth <= 1 || desc->num_layers <= 1);
    const bool is_3d = desc->depth > 1, is_array = desc->num_layers > 1;
    gfx_texture_t res;
    res.img = sg_make_image(&(sg_image_desc){
        .type = is_3d ? SG_IMAGETYPE_3D : (is_array ? SG_IMAGETYPE_ARRAY : SG_IMAGETYPE_2D),
        .width = desc->width,
        .height = desc->height,
        .num_slices = is_3d ? desc->depth : desc->num_layers,
        .num_mipmaps = desc->num_mips,
        .pixel_format = pixel_format(desc->format),
        .data = { desc->data, desc->size },
        .label = desc->label,
    });
    res.view = sg_make_view(&(sg_view_desc){ .texture.image = res.img, .label = desc->label });
    return res;
}

gfx_texture_t gfx_texture_from_pixels(const pixels_t* pixels, const char* label) {
    return gfx_texture_create(&(gfx_texture_desc_t){
        .width = pixels->width,
        .height = pixels->height,
        .num_layers = pixels->num_layers,
        .num_mips = pixels->num_mips,
        .data = pixels->data,
        .size = pixels->size,
        .label = label,
    });
}

void gfx_texture_destroy(gfx_texture_t* tex) {
    if (tex->img.id != SG_INVALID_ID) {
        sg_destroy_view(tex->view);
        sg_destroy_image(tex->img);
    }
    *tex = (gfx_texture_t){ 0 };
}
