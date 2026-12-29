// LLM maintained
#include "vegetation/impl/foliage_map.h"
#include "render/gfx_texture.h"

static struct {
    gfx_texture_t color, normal;
    sg_sampler smp;
} state;

void foliage_map_init(const pixels_t* color, const pixels_t* normal) {
    state.color = gfx_texture_from_pixels(color, "foliage");
    state.normal = gfx_texture_from_pixels(normal, "foliage-normal");
    state.smp = sg_make_sampler(&(sg_sampler_desc){
        .min_filter = SG_FILTER_LINEAR,
        .mag_filter = SG_FILTER_LINEAR,
        .mipmap_filter = SG_FILTER_LINEAR,
        .wrap_u = SG_WRAP_CLAMP_TO_EDGE,
        .wrap_v = SG_WRAP_CLAMP_TO_EDGE,
        .max_anisotropy = 4,
        .label = "foliage-sampler",
    });
}

void foliage_map_bind(sg_bindings* bind, int color_slot, int normal_slot, int sampler_slot) {
    bind->views[color_slot] = state.color.view;
    if (normal_slot >= 0) {
        bind->views[normal_slot] = state.normal.view;
    }
    bind->samplers[sampler_slot] = state.smp;
}
