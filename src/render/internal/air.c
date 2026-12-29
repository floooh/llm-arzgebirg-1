// LLM maintained
#include "render/internal/air.h"
#include "air.glsl.h"

#define TILE_COLUMNS (8)            // AIR_COLUMNS in common.glsl

typedef struct {
    sg_image img;
    sg_view att, tex;
} target_t;

static struct {
    int width, height;
    target_t light, sum;
    sg_pipeline pip_light, pip_sum;
    sg_sampler smp;
} state;

static sg_pipeline make_pipeline(const sg_shader_desc* shader, const char* label) {
    return sg_make_pipeline(&(sg_pipeline_desc){
        .shader = sg_make_shader(shader),
        .colors[0].pixel_format = SG_PIXELFORMAT_RGB10A2,
        .depth.pixel_format = SG_PIXELFORMAT_NONE,
        .sample_count = 1,
        .label = label,
    });
}

void air_init(void) {
    state.pip_light = make_pipeline(air_light_shader_desc(sg_query_backend()), "air-light-pipeline");
    state.pip_sum = make_pipeline(air_sum_shader_desc(sg_query_backend()), "air-sum-pipeline");
    state.smp = sg_make_sampler(&(sg_sampler_desc){ .label = "air-sampler" });
}

static void init_target(target_t* t, int width, int height) {
    if (t->img.id != SG_INVALID_ID) {
        sg_destroy_view(t->att);
        sg_destroy_view(t->tex);
        sg_destroy_image(t->img);
    }
    // only one channel is used, but 8 bits are not enough for smooth haze
    t->img = sg_make_image(&(sg_image_desc){
        .usage.color_attachment = true,
        .width = width,
        .height = height,
        .pixel_format = SG_PIXELFORMAT_RGB10A2,
        .sample_count = 1,
        .label = "air",
    });
    t->att = sg_make_view(&(sg_view_desc){ .color_attachment.image = t->img, .label = "air-attachment" });
    t->tex = sg_make_view(&(sg_view_desc){ .texture.image = t->img, .label = "air-texture" });
}

static void draw_pass(const target_t* to, sg_pipeline pip, const sg_bindings* bind) {
    const view_t* v = render_view();
    // gl_FragCoord starts at the bottom in GL, and at the top everywhere else
    const sg_backend backend = sg_query_backend();
    const float down = backend == SG_BACKEND_GLCORE || backend == SG_BACKEND_GLES3 ? v->tan_y : -v->tan_y;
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
    if (width != state.width || height != state.height) {
        state.width = width;
        state.height = height;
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
