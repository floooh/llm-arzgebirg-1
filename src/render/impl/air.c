// LLM maintained
#include "render/impl/air.h"
#include "gfx/gfx_target.h"
#include "air.glsl.h"

#define TILE_COLUMNS (8)            // AIR_COLUMNS in common.glsl
// only one channel is used, but 8 bits are not enough for smooth haze
#define FORMAT (SG_PIXELFORMAT_RGB10A2)

static struct {
    gfx_target_t light, sum;
    sg_pipeline pip_light, pip_sum;
    sg_sampler smp;
} state;

void air_init(void) {
    state.pip_light = gfx_target_make_pipeline(air_light_shader_desc(sg_query_backend()), FORMAT, "air-light-pipeline");
    state.pip_sum = gfx_target_make_pipeline(air_sum_shader_desc(sg_query_backend()), FORMAT, "air-sum-pipeline");
    state.smp = sg_make_sampler(&(sg_sampler_desc){ .label = "air-sampler" });
}

static void init_target(gfx_target_t* t, int width, int height) {
    gfx_target_destroy(t);
    *t = gfx_target_create(&(gfx_target_desc_t){
        .width = width,
        .height = height,
        .format = FORMAT,
        .label = "air",
    });
}

static void draw_pass(const gfx_target_t* to, sg_pipeline pip, const sg_bindings* bind) {
    const view_t* v = render_view();
    // gl_FragCoord starts at the bottom in GL, and at the top everywhere else
    const float down = sg_query_features().origin_top_left ? -v->tan_y : v->tan_y;
    sg_begin_pass(&(sg_pass){
        .action.colors[0].load_action = SG_LOADACTION_DONTCARE,
        .attachments.colors[0] = to->att,
        .label = "air-pass",
    });
    sg_apply_pipeline(pip);
    sg_apply_bindings(bind);
    render_apply_fs_uniforms();
    sg_apply_uniforms(UB_air_params, &SG_RANGE(((air_params_t){
        .ray_right = { v->right.x * v->tan_x, v->right.y * v->tan_x, v->right.z * v->tan_x, 0.0f },
        .ray_down = { v->up.x * down, v->up.y * down, v->up.z * down, 0.0f },
        .ray_fwd = { v->fwd.x, v->fwd.y, v->fwd.z, 0.0f },
    })));
    sg_draw(0, 3, 1);
    sg_end_pass();
}

void air_draw(int columns, int rows, int slices) {
    const int width = columns * TILE_COLUMNS, height = rows * (slices / TILE_COLUMNS);
    if (width != state.sum.width || height != state.sum.height) {
        init_target(&state.light, width, height);
        init_target(&state.sum, width, height);
    }
    sg_bindings bind = { 0 };
    render_bind(&bind);
    draw_pass(&state.light, state.pip_light, &bind);
    draw_pass(&state.sum, state.pip_sum, &(sg_bindings){
        .views[VIEW_light_map] = state.light.tex,
        .samplers[SMP_light_smp] = state.smp,
    });
}

sg_view air_texture(void) {
    return state.sum.tex;
}
