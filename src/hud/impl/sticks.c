// LLM maintained
#include "sokol_app.h"
#include "sokol_gfx.h"
#include "hud/impl/sticks.h"
#include "player/input.h"
#include "sticks.glsl.h"

// where the rings are while no finger touches the screen, from the corner. The left one is above the logo
#define REST_X (92.0f)
#define REST_Y (102.0f)
#define BORDER (6.0f)               // for the dark edge
#define REST_ALPHA (0.4f)
#define ACTIVE_ALPHA (0.7f)

static struct {
    sg_pipeline pip;
} state;

void sticks_init(void) {
    state.pip = sg_make_pipeline(&(sg_pipeline_desc){
        .shader = sg_make_shader(sticks_shader_desc(sg_query_backend())),
        .primitive_type = SG_PRIMITIVETYPE_TRIANGLE_STRIP,
        .colors[0].blend = {
            .enabled = true,
            .src_factor_rgb = SG_BLENDFACTOR_SRC_ALPHA,
            .dst_factor_rgb = SG_BLENDFACTOR_ONE_MINUS_SRC_ALPHA,
            .src_factor_alpha = SG_BLENDFACTOR_ZERO,
            .dst_factor_alpha = SG_BLENDFACTOR_ONE,
        },
        .label = "sticks-pipeline",
    });
}

void sticks_draw(float scale) {
    const float w = sapp_widthf(), h = sapp_heightf();
    sg_apply_viewportf(0.0f, 0.0f, w, h, true);
    sg_apply_pipeline(state.pip);
    for (input_stick_id_t i = 0; i < INPUT_NUM_STICKS; i++) {
        const input_stick_t s = input_stick(i);
        const float rest_x = i == INPUT_STICK_MOVE ? REST_X * scale : w - REST_X * scale;
        const vec2_t center = s.active ? s.center : vec2(rest_x, h - REST_Y * scale);
        vec2_t knob = s.active ? vm_mul(vm_sub(s.pos, s.center), 1.0f / scale) : vec2(0, 0);
        const float dist = vm_length(knob);
        if (dist > INPUT_STICK_RADIUS) {
            knob = vm_mul(knob, INPUT_STICK_RADIUS / dist);
        }
        // the knob can be at the ring
        const float size = (INPUT_STICK_RADIUS + 21.0f + BORDER) * scale;
        const vs_params_t vs_params = {
            .rect = { center.x - size, center.y - size, center.x + size, center.y + size },
            .screen = { w, h, scale, 0.0f },
        };
        const fs_params_t fs_params = {
            .stick = { knob.x, knob.y, INPUT_STICK_RADIUS, scale },
            .look = { s.active ? ACTIVE_ALPHA : REST_ALPHA, i == INPUT_STICK_LOOK ? 1.0f : 0.0f, 0.0f, 0.0f },
        };
        sg_apply_uniforms(UB_vs_params, &SG_RANGE(vs_params));
        sg_apply_uniforms(UB_fs_params, &SG_RANGE(fs_params));
        sg_draw(0, 4, 1);
    }
}
