// LLM maintained
#include "render/gfx_texture.h"

gfx_texture_t gfx_texture_create(const pixels_t* pixels, const char* label) {
    gfx_texture_t res;
    res.img = sg_make_image(&(sg_image_desc){
        .type = pixels->num_layers > 1 ? SG_IMAGETYPE_ARRAY : SG_IMAGETYPE_2D,
        .width = pixels->width,
        .height = pixels->height,
        .num_slices = pixels->num_layers,
        .num_mipmaps = pixels->num_mips,
        .pixel_format = SG_PIXELFORMAT_RGBA8,
        .data = { pixels->data, pixels->size },
        .label = label,
    });
    res.view = sg_make_view(&(sg_view_desc){ .texture.image = res.img, .label = label });
    return res;
}
