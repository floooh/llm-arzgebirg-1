// LLM maintained
#include "render/impl/gfx_target.h"

gfx_target_t gfx_target_create(int width, int height, sg_pixel_format format, const char* label) {
    gfx_target_t res = { .width = width, .height = height };
    res.img = sg_make_image(&(sg_image_desc){
        .usage.color_attachment = true,
        .width = width,
        .height = height,
        .pixel_format = format,
        .sample_count = 1,
        .label = label,
    });
    res.att = sg_make_view(&(sg_view_desc){ .color_attachment.image = res.img, .label = label });
    res.tex = sg_make_view(&(sg_view_desc){ .texture.image = res.img, .label = label });
    return res;
}

void gfx_target_destroy(gfx_target_t* target) {
    if (target->img.id != SG_INVALID_ID) {
        sg_destroy_view(target->att);
        sg_destroy_view(target->tex);
        sg_destroy_image(target->img);
    }
    *target = (gfx_target_t){ 0 };
}
