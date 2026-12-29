// LLM maintained
#include "base/rng.h"
#include "render/render.h"
#include "sky/impl/stars.h"
#include "stars.glsl.h"
#include "stars_data.h"             // from data/stars.bin, see tools/sky.py

#define STAR_BYTES (8)
#define STAR_LIGHT (16.0f)          // with magnitude 0
#define METEOR_MIN_PAUSE (3.0f)     // seconds between two meteors. Each night view of the attract mode has at least one
#define METEOR_MAX_PAUSE (13.0f)
#define METEOR_WIDTH (0.0016f)      // radians, only the core is bright

static struct {
    sg_pipeline star, meteor;
    sg_buffer buf;
    rng_t rng;
    // the path is an arc from 'start' in the direction 'along'
    struct { bool visible; float begin, duration, length, tail, light; vec3_t start, along; } next;
} state = {
    // the second meteor is a large one, and comes before the first night view of the attract mode ends
    .rng = { .state = 30121 },
    .next.begin = -1.0f,
};

static sg_pipeline make_pipeline(const sg_shader_desc* shader, const char* label) {
    sg_pipeline_desc desc = {
        .shader = sg_make_shader(shader),
        .primitive_type = SG_PRIMITIVETYPE_TRIANGLE_STRIP,
        // light in front of the sky
        .colors[0].blend = {
            .enabled = true,
            .src_factor_rgb = SG_BLENDFACTOR_ONE,
            .dst_factor_rgb = SG_BLENDFACTOR_ONE,
        },
        .label = label,
    };
    if (shader->attrs[ATTR_star_star].base_type != SG_SHADERATTRBASETYPE_UNDEFINED) {
        desc.layout.buffers[0].step_func = SG_VERTEXSTEP_PER_INSTANCE;
        desc.layout.attrs[ATTR_star_star].format = SG_VERTEXFORMAT_USHORT4N;
    }
    return render_make_pipeline(RENDER_SCENE, &desc);
}

void stars_init(void) {
    state.star = make_pipeline(star_shader_desc(sg_query_backend()), "star-pipeline");
    state.meteor = make_pipeline(meteor_shader_desc(sg_query_backend()), "meteor-pipeline");
    state.buf = sg_make_buffer(&(sg_buffer_desc){ .data = SG_RANGE(embed_stars_bin), .label = "stars" });
}

static float rnd(float lo, float hi) {
    return rng_range(&state.rng, lo, hi);
}

// Most of the sky is behind the camera or above the picture, nobody would see a meteor there. So both ends are in the
// picture, and not close to the horizon.
static void start_meteor(float time) {
    const view_t* v = render_view();
    const float yaw = atan2f(v->right.z, v->right.x), wide = 0.8f * atanf(v->tan_x);
    const float pitch = asinf(vm_clamp(v->fwd.y, -1.0f, 1.0f)), high = atanf(v->tan_y);
    const float low = vm_clamp(pitch - 0.5f * high, 0.15f, 1.0f), top = fmaxf(pitch + 0.9f * high, low + 0.05f);
    // from the side and from above
    const float x0 = rnd(-wide, wide), x1 = rnd(-wide, wide), y0 = fminf(rnd(low, top), 1.4f), y1 = rnd(low, y0);
    // most of them are faint
    const float bright = powf(rnd(0.0f, 1.0f), 1.5f);
    state.next.visible = true;
    state.next.begin = time;
    state.next.duration = mix(0.35f, 0.9f, bright) * rnd(0.8f, 1.2f);
    state.next.length = mix(0.12f, 0.45f, bright) * rnd(0.8f, 1.2f);
    state.next.tail = 0.55f * state.next.length;
    state.next.light = mix(0.25f, 2.5f, bright);
    const float a = yaw + x0, down = fminf((y0 - y1) / state.next.length, 0.9f);
    const vec3_t start = vec3(sinf(a) * cosf(y0), sinf(y0), -cosf(a) * cosf(y0));
    const vec3_t side = vec3(cosf(a), 0.0f, sinf(a)), up = vm_cross(side, start);
    const float across = (x1 > x0 ? 1.0f : -1.0f) * sqrtf(1.0f - down * down);
    state.next.start = start;
    state.next.along = vm_sub(vm_mul(side, across), vm_mul(up, down));
}

static vec3_t meteor_pos(float way) {
    return vm_add(vm_mul(state.next.start, cosf(way)), vm_mul(state.next.along, sinf(way)));
}

static void draw_meteor(const stars_t* stars, const sg_bindings* bind) {
    const float late = stars->time - state.next.begin;
    // when it's late, there were no stars for a while
    if (state.next.begin < 0.0f || late > (state.next.visible ? 1.4f * state.next.duration : 1.0f)) {
        state.next.visible = false;
        state.next.begin = stars->time + rnd(METEOR_MIN_PAUSE, METEOR_MAX_PAUSE);
        return;
    }
    if (late < 0.0f) {
        return;
    }
    if (!state.next.visible) {
        start_meteor(stars->time);
    }
    const float t = (stars->time - state.next.begin) / state.next.duration;
    // the tail still glows for a moment
    const float head = fminf(t, 1.0f) * state.next.length;
    const float tail = fmaxf(fminf(t, 1.0f) * state.next.length - state.next.tail, 0.0f);
    const float light = state.next.light * smooth(0.0f, 0.25f, t) * smooth(1.4f, 0.85f, t);
    const float seen = smooth(STARS_NONE, STARS_ALL, stars->limit) * stars->brightness;
    const vs_meteor_params_t params = {
        .tail = v4(meteor_pos(tail), METEOR_WIDTH),
        .head = v4(meteor_pos(head + 0.002f), light * seen),
    };
    sg_apply_pipeline(state.meteor);
    sg_apply_bindings(bind);
    render_apply_uniforms(RENDER_SCENE);
    sg_apply_uniforms(UB_vs_meteor_params, &SG_RANGE(params));
    sg_draw(0, 4, 1);
}

void stars_draw(const stars_t* stars, const sg_bindings* bind) {
    if (stars->limit < STARS_NONE) {
        return;
    }
    const view_t* view = render_view();
    const float w = (float)view->width, h = (float)view->height;
    const vec3_t* e = stars->sky.equator;
    const vs_star_params_t params = {
        .equator = { v4(e[0], 0.0f), v4(e[1], 0.0f), v4(e[2], 0.0f) },
        .moon = v4(stars->sky.moon, cosf(stars->moon_radius)),
        .pixel = { 2.0f / w, 2.0f / h, 0.72f * fmaxf(h / 1080.0f, 1.0f), STAR_LIGHT * stars->brightness },
        .limits = { stars->limit, 0.0f, 0.0f, 0.0f },
    };
    sg_bindings star_bind = *bind;
    star_bind.vertex_buffers[0] = state.buf;
    sg_apply_pipeline(state.star);
    sg_apply_bindings(&star_bind);
    render_apply_uniforms(RENDER_SCENE);
    sg_apply_uniforms(UB_vs_star_params, &SG_RANGE(params));
    sg_draw(0, 4, (int)sizeof(embed_stars_bin) / STAR_BYTES);
    draw_meteor(stars, bind);
}
