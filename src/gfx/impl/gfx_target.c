// LLM maintained
#include <assert.h>
#include "gfx/gfx_target.h"

gfx_target_t gfx_target_create(const gfx_target_desc_t* desc) {
    const bool is_depth = sg_query_pixelformat(desc->format).depth;
    const int sample_count = desc->sample_count > 1 ? desc->sample_count : 1;
    assert(!desc->resolve || (!is_depth && sample_count == 1));
    gfx_target_t res = { .width = desc->width, .height = desc->height };
    res.img = sg_make_image(&(sg_image_desc){
        .usage = {
            .color_attachment = !is_depth && !desc->resolve,
            .resolve_attachment = desc->resolve,
            .depth_stencil_attachment = is_depth,
        },
        .width = desc->width,
        .height = desc->height,
        .pixel_format = desc->format,
        .sample_count = sample_count,
        .label = desc->label,
    });
    sg_view_desc att = { .label = desc->label };
    if (is_depth) {
        att.depth_stencil_attachment.image = res.img;
    } else if (desc->resolve) {
        att.resolve_attachment.image = res.img;
    } else {
        att.color_attachment.image = res.img;
    }
    res.att = sg_make_view(&att);
    if (sample_count == 1) {
        res.tex = sg_make_view(&(sg_view_desc){ .texture.image = res.img, .label = desc->label });
    }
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

sg_pipeline gfx_target_make_pipeline(const sg_shader_desc* shader, sg_pixel_format format, const char* label) {
    return sg_make_pipeline(&(sg_pipeline_desc){
        .shader = sg_make_shader(shader),
        .colors[0].pixel_format = format,
        .depth.pixel_format = SG_PIXELFORMAT_NONE,
        .sample_count = 1,
        .label = label,
    });
}
