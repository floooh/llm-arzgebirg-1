// LLM maintained
#include "render/impl/post.h"
#include "post.glsl.h"

static struct {
    int width, height;
    sg_sampler smp;
    sg_pipeline pip;
} state;

void post_init(void) {
    state.smp = sg_make_sampler(&(sg_sampler_desc){
        .min_filter = SG_FILTER_LINEAR,
        .mag_filter = SG_FILTER_LINEAR,
        .wrap_u = SG_WRAP_CLAMP_TO_EDGE,
        .wrap_v = SG_WRAP_CLAMP_TO_EDGE,
        .label = "post-sampler",
    });
    state.pip = sg_make_pipeline(&(sg_pipeline_desc){
        .shader = sg_make_shader(post_shader_desc(sg_query_backend())),
        .label = "post-pipeline",
    });
}

void post_resize(int width, int height) {
    state.width = width;
    state.height = height;
}

void post_draw(sg_view scene, float fade) {
    const render_params_t* p = render_params();
    sg_apply_pipeline(state.pip);
    sg_apply_bindings(&(sg_bindings){
        .views[VIEW_scene] = scene,
        .samplers[SMP_scene_smp] = state.smp,
    });
    sg_apply_uniforms(UB_post_params, &SG_RANGE(((post_params_t){
        .params = { 1.0f / (float)state.width, 1.0f / (float)state.height, p->sharpen, fade },
        .grade = { p->white, p->contrast, p->saturation, p->tint },
        .border = { p->vignette, 0.0f, 0.0f, 0.0f },
    })));
    sg_draw(0, 3, 1);
}
