// LLM maintained
#include "render/internal/post.h"
#include "post.glsl.h"

#define LEVELS (6)

typedef struct {
    int width, height;
    sg_image img;
    sg_view att, tex;
} target_t;

static struct {
    int width, height;
    target_t down[LEVELS];      // each one has half the size of the one before, the first one is half of the scene
    target_t up[LEVELS - 1];
    sg_sampler smp;
    sg_pipeline pip_down, pip_up, pip_post;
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

void post_init(void) {
    const sg_backend backend = sg_query_backend();
    state.smp = sg_make_sampler(&(sg_sampler_desc){
        .min_filter = SG_FILTER_LINEAR,
        .mag_filter = SG_FILTER_LINEAR,
        .wrap_u = SG_WRAP_CLAMP_TO_EDGE,
        .wrap_v = SG_WRAP_CLAMP_TO_EDGE,
        .label = "post-sampler",
    });
    state.pip_down = make_pipeline(bloom_down_shader_desc(backend), "bloom-down-pipeline");
    state.pip_up = make_pipeline(bloom_up_shader_desc(backend), "bloom-up-pipeline");
    state.pip_post = sg_make_pipeline(&(sg_pipeline_desc){
        .shader = sg_make_shader(post_shader_desc(backend)),
        .label = "post-pipeline",
    });
}

static void init_target(target_t* t, int width, int height) {
    if (t->width > 0) {
        sg_destroy_view(t->att);
        sg_destroy_view(t->tex);
        sg_destroy_image(t->img);
    }
    t->width = width;
    t->height = height;
    t->img = sg_make_image(&(sg_image_desc){
        .usage.color_attachment = true,
        .width = width,
        .height = height,
        .pixel_format = SG_PIXELFORMAT_RGB10A2,
        .sample_count = 1,
        .label = "bloom",
    });
    t->att = sg_make_view(&(sg_view_desc){ .color_attachment.image = t->img, .label = "bloom-attachment" });
    t->tex = sg_make_view(&(sg_view_desc){ .texture.image = t->img, .label = "bloom-texture" });
}

void post_resize(int width, int height) {
    state.width = width;
    state.height = height;
    for (int i = 0; i < LEVELS; i++) {
        const int w = width >> (i + 1), h = height >> (i + 1);
        init_target(&state.down[i], w > 0 ? w : 1, h > 0 ? h : 1);
        if (i < LEVELS - 1) {
            init_target(&state.up[i], state.down[i].width, state.down[i].height);
        }
    }
}

// 'larger' is only for the way up
static void draw_pass(const target_t* to, sg_pipeline pip, sg_view from, vec2_t texel, sg_view larger, float mix) {
    sg_begin_pass(&(sg_pass){
        .action.colors[0].load_action = SG_LOADACTION_DONTCARE,
        .attachments.colors[0] = to->att,
        .label = "bloom-pass",
    });
    sg_apply_pipeline(pip);
    sg_apply_bindings(&(sg_bindings){
        .views = { [VIEW_source] = from, [VIEW_larger] = larger },
        .samplers[SMP_source_smp] = state.smp,
    });
    sg_apply_uniforms(UB_bloom_params, &SG_RANGE(((bloom_params_t){ .texel = { texel.x, texel.y, mix, 0.0f } })));
    sg_draw(0, 3, 1);
    sg_end_pass();
}

static vec2_t texel_size(int width, int height) {
    return vec2(1.0f / (float)width, 1.0f / (float)height);
}

void post_draw_bloom(sg_view scene) {
    if (render_params()->bloom <= 0.0f) {
        return;
    }
    const sg_view none = { SG_INVALID_ID };
    for (int i = 0; i < LEVELS; i++) {
        const target_t* from = &state.down[i > 0 ? i - 1 : 0];
        const vec2_t texel = i > 0 ? texel_size(from->width, from->height) : texel_size(state.width, state.height);
        draw_pass(&state.down[i], state.pip_down, i > 0 ? from->tex : scene, texel, none, 0.0f);
    }
    for (int i = LEVELS - 2; i >= 0; i--) {
        const target_t* from = i == LEVELS - 2 ? &state.down[i + 1] : &state.up[i + 1];
        const vec2_t texel = texel_size(from->width, from->height);
        draw_pass(&state.up[i], state.pip_up, from->tex, texel, state.down[i].tex, 0.62f);
    }
}

void post_draw(sg_view scene, float fade) {
    const render_params_t* p = render_params();
    sg_apply_pipeline(state.pip_post);
    sg_apply_bindings(&(sg_bindings){
        .views = { [VIEW_scene] = scene, [VIEW_bloom] = state.up[0].tex },
        .samplers[SMP_scene_smp] = state.smp,
    });
    sg_apply_uniforms(UB_post_params, &SG_RANGE(((post_params_t){
        .params = { 1.0f / (float)state.width, 1.0f / (float)state.height, p->sharpen, fade },
        .grade = { p->white, p->contrast, p->saturation, p->tint },
        .border = { p->vignette, p->bloom, 0.0f, 0.0f },
    })));
    sg_draw(0, 3, 1);
}
