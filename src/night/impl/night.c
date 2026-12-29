// LLM maintained
#include <string.h>
#include "night/night.h"
#include "base/rng.h"
#include "world/ground.h"
#include "world/settlement.h"
#include "procgen/mesh.h"
#include "gfx/gfx_mesh.h"
#include "render/render.h"
#include "collision/collision.h"
#include "night.glsl.h"

#define LEGEND "Gespenstischer Bergmann"
#define AREA (130.0f)               // radius around the place of the legend
#define HOURS (0.75f)               // before and after midnight
#define VANISH_DIST (4.5f)          // nobody can touch it
#define SNEAK_DIST (6.0f)           // comes as close as this while nobody looks
#define LAMP_HEIGHT (1.93f)

static struct {
    gfx_mesh_t mesh;
    sg_pipeline body, light;
    vec2_t place;
    bool has_place;
    rng_t rng;
    bool is_here;
    vec3_t pos;
    float yaw;
    float fade;                     // 1: completely visible
    float wait;                     // seconds until it appears
    float stay;                     // seconds until it disappears
} state;

static float rnd(float lo, float hi) {
    return rng_range(&state.rng, lo, hi);
}

// Feet at 0, looks to +z. A long smock with a hood was the dress of miners.
static void build_mesh(void) {
    static const pipe_point_t body[] = {
        { { 0, 0.42f, 0.00f }, 0.235f, 0x808080 }, { { 0, 0.70f, 0.00f }, 0.205f, 0x808080 },
        { { 0, 0.98f, 0.00f }, 0.160f, 0x808080 }, { { 0, 1.22f, 0.01f }, 0.190f, 0x808080 },
        { { 0, 1.38f, 0.00f }, 0.165f, 0x808080 }, { { 0, 1.47f, 0.00f }, 0.085f, 0x808080 },
    };
    // its point hangs down at the back
    static const pipe_point_t hood[] = {
        { { 0, 1.40f, 0.01f }, 0.170f, 0x808080 }, { { 0, 1.49f, 0.01f }, 0.105f, 0x808080 },
        { { 0, 1.62f, 0.02f }, 0.125f, 0x808080 }, { { 0, 1.74f, 0.00f }, 0.115f, 0x808080 },
        { { 0, 1.82f, -0.05f }, 0.070f, 0x808080 }, { { 0, 1.80f, -0.15f }, 0.040f, 0x808080 },
        { { 0, 1.66f, -0.21f }, 0.012f, 0x808080 },
    };
    static const pipe_point_t arms[2][4] = {
        {
            { { -0.21f, 1.36f, 0.00f }, 0.075f, 0x808080 }, { { -0.30f, 1.12f, -0.01f }, 0.065f, 0x808080 },
            { { -0.31f, 0.90f, 0.06f }, 0.055f, 0x808080 }, { { -0.30f, 0.80f, 0.09f }, 0.035f, 0x808080 },
        },
        // holds the pick
        {
            { { 0.21f, 1.36f, 0.00f }, 0.075f, 0x808080 }, { { 0.32f, 1.13f, 0.02f }, 0.065f, 0x808080 },
            { { 0.27f, 1.12f, 0.24f }, 0.055f, 0x808080 }, { { 0.24f, 1.17f, 0.30f }, 0.040f, 0x808080 },
        },
    };
    // across, so that it's visible from the front
    static const pipe_point_t pick[] = {
        { { -0.08f, 1.70f, -0.34f }, 0.010f, 0x808080 }, { { 0.10f, 1.84f, -0.35f }, 0.030f, 0x808080 },
        { { 0.24f, 1.87f, -0.35f }, 0.036f, 0x808080 }, { { 0.39f, 1.83f, -0.35f }, 0.030f, 0x808080 },
        { { 0.56f, 1.68f, -0.34f }, 0.010f, 0x808080 },
    };
    mesh_t m;
    mesh_init(&m);
    m.transform = frame44(vec3(1.25f, 0, 0), vec3(0, 1, 0), vec3(0, 0, 1), vec3(0, 0, 0));
    mesh_pipe(&m, body, COUNTOF(body), 16);
    m.transform = frame44(vec3(1, 0, 0), vec3(0, 1, 0), vec3(0, 0, 1), vec3(0, 0, 0));
    mesh_pipe(&m, hood, COUNTOF(hood), 14);
    for (int i = 0; i < 2; i++) {
        const float x = i == 0 ? -0.10f : 0.10f;
        mesh_pipe(&m, arms[i], COUNTOF(arms[i]), 10);
        mesh_tube(&m, vec3(x, 0.0f, 0.02f), vec3(x, 0.55f, 0.0f), 0.055f, 0.085f, 8, false);
        // the eyes are brighter than anything else
        m.tint = 0xFFFFFF;
        mesh_tube(&m, vec3(0.4f * x, 1.655f, 0.125f), vec3(0.4f * x, 1.655f, 0.15f), 0.017f, 0.004f, 6, true);
        m.tint = 0x808080;
    }
    mesh_tube(&m, vec3(0.24f, 1.02f, 0.46f), vec3(0.24f, 1.82f, -0.33f), 0.018f, 0.018f, 6, true);
    mesh_pipe(&m, pick, COUNTOF(pick), 8);
    // a small bowl with fat and a wick
    mesh_tube(&m, vec3(0, 1.80f, 0.05f), vec3(0, 1.87f, 0.05f), 0.035f, 0.06f, 8, true);
    state.mesh = gfx_mesh_create(&(gfx_mesh_desc_t){
        .verts = m.verts,
        .verts_size = (size_t)m.num_verts * sizeof(vertex_t),
        .indices = m.indices,
        .num_indices = m.num_indices,
        .label = "figure",
    });
    mesh_free(&m);
}

void night_init(void) {
    state.rng = rng_init(162);
    for (int i = 0; i < settlement_num_landmarks(); i++) {
        const landmark_t* l = settlement_landmark(i);
        if (strcmp(l->name, LEGEND) == 0) {
            state.place = l->pos;
            state.has_place = true;
        }
    }
    build_mesh();
    const sg_blend_state blend = {
        .enabled = true, .src_factor_rgb = SG_BLENDFACTOR_SRC_ALPHA,
        .dst_factor_rgb = SG_BLENDFACTOR_ONE_MINUS_SRC_ALPHA,
    };
    sg_pipeline_desc body = {
        .shader = sg_make_shader(figure_shader_desc(sg_query_backend())),
        .index_type = SG_INDEXTYPE_UINT32,
        .cull_mode = SG_CULLMODE_BACK,
        .colors[0].blend = blend,
        .label = "figure-pipeline",
    };
    render_init_mesh_layout(&body.layout, ATTR_figure_pos, ATTR_figure_normal, RENDER_NO_ATTR, ATTR_figure_color0);
    state.body = render_make_pipeline(RENDER_SCENE, &body);
    state.light = render_make_pipeline(RENDER_SCENE, &(sg_pipeline_desc){
        .shader = sg_make_shader(lamp_shader_desc(sg_query_backend())),
        .colors[0].blend = {
            .enabled = true, .src_factor_rgb = SG_BLENDFACTOR_ONE, .dst_factor_rgb = SG_BLENDFACTOR_ONE,
        },
        .label = "lamp-pipeline",
    });
}

static bool is_free(vec2_t p) {
    const vec3_t pos = vec3(p.x, ground_height(p.x, p.y) + 0.9f, p.y);
    return ground_info(p.x, p.y).stream > 0.3f && collision_distance(pos) > 0.6f;
}

// In front of the player, somewhere between the trees.
static bool appear(const night_input_t* in) {
    for (int i = 0; i < 40; i++) {
        const float a = in->yaw + rnd(-0.45f, 0.45f), dist = rnd(9.0f, 15.0f);
        const vec2_t p = vec2(in->eye.x + dist * sinf(a), in->eye.z - dist * cosf(a));
        bool is_visible = is_free(p);
        for (int k = 2; k < 8 && is_visible; k++) {
            const float t = (float)k / 8.0f;
            const vec3_t q = vm_lerp(in->eye, vec3(p.x, ground_height(p.x, p.y) + 1.5f, p.y), t);
            is_visible = q.y > ground_height(q.x, q.z) + 0.3f && collision_distance(q) > 0.25f;
        }
        if (is_visible) {
            state.pos = vec3(p.x, ground_height(p.x, p.y), p.y);
            return true;
        }
    }
    return false;
}

void night_update(const night_input_t* in, float dt) {
    const vec2_t eye = vec2(in->eye.x, in->eye.z);
    const bool is_time = in->hour > 24.0f - HOURS || in->hour < HOURS;
    const bool allowed = state.has_place && is_time && in->is_walking && vm_distance(eye, state.place) < AREA;
    if (!state.is_here && state.fade == 0.0f) {
        // a moment for the player to look around
        state.wait = allowed ? state.wait - dt : fmaxf(state.wait, 2.0f);
        if (allowed && state.wait <= 0.0f) {
            state.is_here = appear(in);
            state.stay = rnd(25.0f, 40.0f);
            state.wait = 0.5f;
        }
    }
    const vec2_t to = vec2(eye.x - state.pos.x, eye.y - state.pos.z);
    const float dist = fmaxf(vm_length(to), 0.01f);
    if (state.is_here) {
        state.yaw = atan2f(to.x, to.y);
        state.stay -= dt;
        const bool is_seen = -(to.x * sinf(in->yaw) - to.y * cosf(in->yaw)) > 0.5f * dist;
        if (!is_seen && dist > SNEAK_DIST) {
            const vec2_t p = vec2(state.pos.x + to.x * 1.4f * dt / dist, state.pos.z + to.y * 1.4f * dt / dist);
            state.pos = vec3(p.x, ground_height(p.x, p.y), p.y);
        }
        if (!allowed || dist < VANISH_DIST || state.stay < 0.0f) {
            state.is_here = false;
            state.wait = rnd(5.0f, 12.0f);
        }
    }
    // it leaves faster than it comes
    state.fade = vm_clamp(state.fade + (state.is_here ? 0.45f : -1.6f) * dt, 0.0f, 1.0f);
}

void night_draw(float time) {
    const vec3_t center = vec3(state.pos.x, state.pos.y + 1.0f, state.pos.z);
    if (state.fade == 0.0f || !render_is_visible(center, 2.5f)) {
        return;
    }
    const float c = cosf(state.yaw), s = sinf(state.yaw), fade = smooth(0.0f, 1.0f, state.fade);
    // the feet don't touch the ground
    const float y = state.pos.y + 0.10f + 0.05f * sinf(1.1f * time);
    sg_bindings bind = { .vertex_buffers[0] = state.mesh.vbuf, .index_buffer = state.mesh.ibuf };
    render_bind(&bind);
    sg_apply_pipeline(state.body);
    sg_apply_bindings(&bind);
    render_apply_uniforms(RENDER_SCENE);
    sg_apply_uniforms(UB_vs_figure, &SG_RANGE(((vs_figure_t){
        .origin = vec4(state.pos.x, y, state.pos.z, fade), .turn = vec4(c, s, 0.0f, 0.0f),
    })));
    sg_draw(0, state.mesh.num_indices, 1);
    const view_t* view = render_view();
    const float lamp = 0.05f, flicker = 0.88f + 0.08f * sinf(17.0f * time) + 0.06f * sinf(7.3f * time);
    sg_bindings none = { 0 };
    render_bind(&none);
    sg_apply_pipeline(state.light);
    sg_apply_bindings(&none);
    render_apply_uniforms(RENDER_SCENE);
    sg_apply_uniforms(UB_vs_lamp, &SG_RANGE(((vs_lamp_t){
        .center = vec4(state.pos.x + lamp * s, y + LAMP_HEIGHT, state.pos.z + lamp * c, fade * flicker),
        .cam_right = vec4(view->right.x, view->right.y, view->right.z, 0.0f),
        .cam_up = vec4(view->up.x, view->up.y, view->up.z, 0.0f),
    })));
    sg_draw(0, 6, 1);
}
