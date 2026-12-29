// LLM maintained
#include "render/impl/air.h"
#include "gfx/gfx_target.h"
#include "air.glsl.h"

#define TILE_COLUMNS (8)            // AIR_COLUMNS in common.glsl
// only two channels are used, but 8 bits are not enough for smooth haze
#define FORMAT (SG_PIXELFORMAT_RGB10A2)
#define KEEP (0.90f)                // how much of the last frame is used
#define MAX_JUMP (20.0f)            // when the camera moves further in one frame, it's another place

static struct {
    gfx_target_t light[2], sum;     // the light of this frame and of the last one
    int current;
    uint32_t frame;
    view_t last;
    bool has_last;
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

// numbers which are spread evenly between 0 and 1
static float halton(uint32_t i, uint32_t base) {
    float res = 0.0f, f = 1.0f;
    for (; i > 0; i /= base) {
        f /= (float)base;
        res += f * (float)(i % base);
    }
    return res;
}

static vec4_t scaled(vec3_t v, float s) {
    return vec4(v.x * s, v.y * s, v.z * s, 0.0f);
}

static void draw_pass(const gfx_target_t* to, sg_pipeline pip, const sg_bindings* bind) {
    const view_t *v = render_view(), *last = &state.last;
    const uint32_t i = state.frame % 64 + 1;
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
        .last_eye = { last->eye.x, last->eye.y, last->eye.z, state.has_last ? KEEP : 0.0f },
        .last_right = scaled(last->right, 1.0f / last->tan_x),
        .last_down = scaled(last->up, (down < 0.0f ? -1.0f : 1.0f) / last->tan_y),
        .last_fwd = scaled(last->fwd, 1.0f),
        .shift = { halton(i, 2), halton(i, 3), halton(i, 5), 0.0f },
    })));
    sg_draw(0, 3, 1);
    sg_end_pass();
}

void air_draw(int columns, int rows, int slices, bool all) {
    const int width = columns * TILE_COLUMNS, height = rows * (slices / TILE_COLUMNS);
    if (width != state.sum.width || height != state.sum.height) {
        for (int i = 0; i < COUNTOF(state.light); i++) {
            init_target(&state.light[i], width, height);
            // the first frame already reads one of them
            sg_begin_pass(&(sg_pass){ .attachments.colors[0] = state.light[i].att, .label = "air-clear-pass" });
            sg_end_pass();
        }
        init_target(&state.sum, width, height);
        state.has_last = false;
    }
    const view_t* v = render_view();
    if (all || !state.has_last || vm_distance(v->eye, state.last.eye) > MAX_JUMP) {
        state.has_last = false;
        state.last = *v;
    }
    const gfx_target_t* light = &state.light[state.current];
    sg_bindings bind = { 0 };
    render_bind(&bind);
    bind.views[VIEW_last_light] = state.light[1 - state.current].tex;
    draw_pass(light, state.pip_light, &bind);
    draw_pass(&state.sum, state.pip_sum, &(sg_bindings){
        .views[VIEW_light_map] = light->tex,
        .samplers[SMP_light_smp] = state.smp,
    });
    state.current = 1 - state.current;
    state.last = *v;
    state.has_last = true;
    state.frame++;
}

sg_view air_texture(void) {
    return state.sum.tex;
}
