// LLM maintained
#include "vegetation/impl/foliage_map.h"
#include "gfx/gfx_texture.h"

// The largest mip level would take 40 MB, and is only visible for leaves closer than about 2 m.
#define SKIP_MIPS (1)

static struct {
    gfx_texture_t color, normal;
    sg_sampler smp;
} state;

void foliage_map_init(const pixels_t* color, const pixels_t* normal) {
    state.color = gfx_texture_create(&(gfx_texture_desc_t){
        .width = color->width,
        .height = color->height,
        .num_mips = color->num_mips,
        .skip_mips = SKIP_MIPS,
        .data = color->data,
        .size = color->size,
        .label = "foliage",
    });
    state.normal = gfx_texture_create(&(gfx_texture_desc_t){
        .width = normal->width,
        .height = normal->height,
        .num_mips = normal->num_mips,
        .skip_mips = SKIP_MIPS,
        .data = normal->data,
        .size = normal->size,
        .label = "foliage-normal",
    });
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
