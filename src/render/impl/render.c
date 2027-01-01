// LLM maintained
#include <assert.h>
#include <stddef.h>
#include "sokol_app.h"
#include "sokol_gfx.h"
#include "sokol_glue.h"
#include "render/impl/air.h"
#include "render/impl/post.h"
#include "render/impl/render_internal.h"
#include "render/render.h"
#include "gfx/gfx_target.h"
#include "gfx/gfx_texture.h"
#include "procgen/mesh.h"
#include "render.glsl.h"

#define GROUND_SIZE (1024)
#define SOIL_SIZE (256)             // these two are also in common.glsl
#define SOIL_RANGE (120.0f)         // the ground isn't higher or lower than this around the camera
#define SOIL_MOVE (8.0f)            // drawn again when the camera has moved this far
#define SHADOW_ATLAS (2)            // number of shadow maps in the first texture, the wide one has its own
#define SHADOW_MARGIN (1.5f)        // how far beside a visible point the shaders look up the shadow, in meters
#define WIDE_MOVE (60.0f)           // the wide shadow map is drawn again when the camera has moved this far
#define WIDE_ANGLE (0.99998f)       // cosine, the same for the sun
#define MIN_NEAR_PLANE (0.18f)      // next to a wall
#define MAX_NEAR_PLANE (5.0f)       // from the air
#define FAR_PLANE (36000.0f)        // the surroundings end 20 km behind the border
#define SCENE_FORMAT (SG_PIXELFORMAT_RGB10A2)     // see hdr_encode() in common.glsl

typedef struct {
    float max_pixels;               // the scene is drawn with a lower resolution on large displays
    int air_width, air_height, air_slices;
    int anisotropy;                 // of the materials
    int skip_mips;                  // materials with fewer pixels, only when the program starts
    int shadow_size;                // pixels in both directions of each of the three shadow maps
    bool soft_shadows;              // 9 samples of the shadow map for each pixel, not 4
} quality_t;

static const quality_t qualities[RENDER_NUM_QUALITIES] = {
    [RENDER_QUALITY_LOW] = { 0.7e6f, 64, 36, 16, 2, 1, 1024, false },
    [RENDER_QUALITY_MEDIUM] = { 1.2e6f, 128, 72, 24, 8, 0, 1024, true },
    [RENDER_QUALITY_HIGH] = { 1.9e6f, 192, 108, 32, 8, 0, 2048, true },
};

typedef struct { sg_pipeline normal, debug; } debug_pipeline_t;

static struct {
    uint32_t frame;
    view_t view;
    render_light_t light;
    float eye_ground;               // height of the terrain below the eye
    float fade;
    const quality_t* quality;
    render_params_t params;
    vs_frame_t vs;
    fs_frame_t fs;
    struct {
        int size;
        sg_pass pass, wide_pass;
        gfx_target_t map, wide_map;
        sg_sampler smp;
        mat44_t view_proj[SHADOW_NUM];
        vec3_t center[SHADOW_NUM];
        // of the wide shadow map: for which light it was drawn, and if it has to be drawn in this frame
        vec3_t wide_sun;
        float wide_radius;
        bool wide_update, wide_valid;
    } shadow;
    struct {
        sg_pass pass;
        gfx_target_t map;
        mat44_t view_proj;
    } ground;
    struct {
        sg_pass pass;
        gfx_target_t color, depth;
        sg_sampler smp;
        vec3_t center;
        mat44_t view_proj;
        bool valid;
    } soil;
    struct {
        gfx_target_t color, resolve, depth;
    } scene;
    debug_pipeline_t debug_pips[16];
    int num_debug_pips;
    int current_shadow;             // -1 in the scene pass
    bool in_ground_pass, in_soil_pass;
    sg_view sun_map;
    gfx_texture_t material_color, material_normal;
    sg_sampler clamp_smp, cloud_smp;
    sg_sampler repeat_smp[RENDER_NUM_QUALITIES];
} state = {
    .params = {
        .shadow_radius = { 26.0f, 150.0f, 1000.0f },
        .ambient = 0.85f, .haze = 1.0f, .mist = 1.0f, .rays = 1.0f, .wind = 1.0f,
        .exposure = 0.60f,
        .white = 1.05f, .contrast = 0.50f, .saturation = 1.08f, .tint = 1.0f,
    },
};

//=== setup ====================================================================
static sg_pass make_shadow_pass(int width, int height, gfx_target_t* map, const char* label) {
    *map = gfx_target_create(&(gfx_target_desc_t){
        .width = width,
        .height = height,
        .format = SG_PIXELFORMAT_DEPTH,
        .label = "shadow-map",
    });
    return (sg_pass){
        .action.depth = {
            .load_action = SG_LOADACTION_CLEAR,
            .store_action = SG_STOREACTION_STORE,
            .clear_value = 1.0f,
        },
        .attachments.depth_stencil = map->att,
        .label = label,
    };
}

void render_set_quality(render_quality_t quality) {
    state.quality = &qualities[quality];
}

render_params_t* render_params(void) {
    return &state.params;
}

void render_init(const render_init_t* desc) {
    render_set_quality(desc->quality);
    state.params.scale = desc->scale;
    state.current_shadow = -1;
    state.ground.map = gfx_target_create(&(gfx_target_desc_t){
        .width = GROUND_SIZE,
        .height = GROUND_SIZE,
        .format = SG_PIXELFORMAT_R8,
        .label = "ground-map",
    });
    state.ground.pass = (sg_pass){
        .action.colors[0] = { .load_action = SG_LOADACTION_CLEAR, .clear_value = { 1.0f, 1.0f, 1.0f, 1.0f } },
        .attachments.colors[0] = state.ground.map.att,
        .label = "ground-pass",
    };
    state.soil.color = gfx_target_create(&(gfx_target_desc_t){
        .width = SOIL_SIZE,
        .height = SOIL_SIZE,
        .format = SG_PIXELFORMAT_RGBA8,
        .label = "soil-color",
    });
    state.soil.depth = gfx_target_create(&(gfx_target_desc_t){
        .width = SOIL_SIZE,
        .height = SOIL_SIZE,
        .format = SG_PIXELFORMAT_DEPTH,
        .label = "soil-depth",
    });
    state.soil.pass = (sg_pass){
        .action = {
            .colors[0].load_action = SG_LOADACTION_CLEAR,
            .depth = {
                .load_action = SG_LOADACTION_CLEAR,
                .store_action = SG_STOREACTION_STORE,
                .clear_value = 1.0f,
            },
        },
        .attachments = { .colors[0] = state.soil.color.att, .depth_stencil = state.soil.depth.att },
        .label = "soil-pass",
    };
    state.soil.smp = sg_make_sampler(&(sg_sampler_desc){ .label = "soil-sampler" });
    state.shadow.smp = sg_make_sampler(&(sg_sampler_desc){
        .min_filter = SG_FILTER_LINEAR,
        .mag_filter = SG_FILTER_LINEAR,
        .wrap_u = SG_WRAP_CLAMP_TO_EDGE,
        .wrap_v = SG_WRAP_CLAMP_TO_EDGE,
        .compare = SG_COMPAREFUNC_LESS,
        .label = "shadow-sampler",
    });
    state.clamp_smp = sg_make_sampler(&(sg_sampler_desc){
        .min_filter = SG_FILTER_LINEAR,
        .mag_filter = SG_FILTER_LINEAR,
        .mipmap_filter = SG_FILTER_LINEAR,
        .wrap_u = SG_WRAP_CLAMP_TO_EDGE,
        .wrap_v = SG_WRAP_CLAMP_TO_EDGE,
        .label = "clamp-sampler",
    });
    state.cloud_smp = sg_make_sampler(&(sg_sampler_desc){
        .min_filter = SG_FILTER_LINEAR,
        .mag_filter = SG_FILTER_LINEAR,
        .label = "cloud-map-sampler",
    });
    for (render_quality_t i = 0; i < RENDER_NUM_QUALITIES; i++) {
        state.repeat_smp[i] = sg_make_sampler(&(sg_sampler_desc){
            .min_filter = SG_FILTER_LINEAR,
            .mag_filter = SG_FILTER_LINEAR,
            .mipmap_filter = SG_FILTER_LINEAR,
            .max_anisotropy = (uint32_t)qualities[i].anisotropy,
            .label = "repeat-sampler",
        });
    }
    post_init();
    air_init();
}

void render_init_mesh_layout(sg_vertex_layout_state* layout, int attr_pos, int attr_normal, int attr_uv,
                             int attr_color) {
    layout->buffers[0].stride = sizeof(vertex_t);
    layout->attrs[attr_pos] =
        (sg_vertex_attr_state){ .offset = offsetof(vertex_t, pos), .format = SG_VERTEXFORMAT_FLOAT3 };
    if (attr_normal != RENDER_NO_ATTR) {
        layout->attrs[attr_normal] =
            (sg_vertex_attr_state){ .offset = offsetof(vertex_t, normal), .format = SG_VERTEXFORMAT_BYTE4N };
    }
    if (attr_uv != RENDER_NO_ATTR) {
        layout->attrs[attr_uv] =
            (sg_vertex_attr_state){ .offset = offsetof(vertex_t, uv), .format = SG_VERTEXFORMAT_FLOAT2 };
    }
    layout->attrs[attr_color] =
        (sg_vertex_attr_state){ .offset = offsetof(vertex_t, color), .format = SG_VERTEXFORMAT_UBYTE4N };
}

sg_pipeline render_make_pipeline(render_stage_t stage, const sg_pipeline_desc* desc) {
    sg_pipeline_desc res = *desc;
    res.depth.write_enabled = desc->colors[0].blend.enabled ? false : true;
    res.depth.compare = SG_COMPAREFUNC_LESS_EQUAL;
    res.depth.pixel_format = SG_PIXELFORMAT_DEPTH;
    res.face_winding = SG_FACEWINDING_CCW;
    switch (stage) {
        case RENDER_SHADOW:
            res.sample_count = 1;
            res.colors[0].pixel_format = SG_PIXELFORMAT_NONE;
            res.alpha_to_coverage_enabled = false;
            res.depth.bias = 1.0f;
            res.depth.bias_slope_scale = 2.0f;
            break;
        case RENDER_SCENE:
            res.sample_count = SCENE_SAMPLES;
            res.colors[0].pixel_format = SCENE_FORMAT;
            break;
        case RENDER_BAKE:
            res.sample_count = 1;
            res.color_count = 2;
            res.colors[0].pixel_format = SG_PIXELFORMAT_RGBA8;
            res.colors[1].pixel_format = SG_PIXELFORMAT_RGBA8;
            res.alpha_to_coverage_enabled = false;
            break;
        case RENDER_GROUND:
            res.sample_count = 1;
            res.colors[0].pixel_format = SG_PIXELFORMAT_R8;
            res.colors[0].blend = (sg_blend_state){
                .enabled = true,
                .src_factor_rgb = SG_BLENDFACTOR_ZERO,
                .dst_factor_rgb = SG_BLENDFACTOR_SRC_COLOR,
            };
            res.depth = (sg_depth_state){ .pixel_format = SG_PIXELFORMAT_NONE };
            res.alpha_to_coverage_enabled = false;
            break;
        case RENDER_SOIL:
            res.sample_count = 1;
            res.colors[0].pixel_format = SG_PIXELFORMAT_RGBA8;
            res.alpha_to_coverage_enabled = false;
            break;
    }
    return sg_make_pipeline(&res);
}

sg_pipeline render_scene_pipeline(sg_pipeline pip, const sg_shader_desc* debug) {
    if (!state.params.debug_view) {
        return pip;
    }
    for (int i = 0; i < state.num_debug_pips; i++) {
        if (state.debug_pips[i].normal.id == pip.id) {
            return state.debug_pips[i].debug;
        }
    }
    sg_pipeline_desc desc = sg_query_pipeline_desc(pip);
    desc.shader = sg_make_shader(debug);
    desc.colors[0].blend = (sg_blend_state){ 0 };
    desc.depth.write_enabled = true;
    desc.alpha_to_coverage_enabled = false;
    desc.label = "debug-pipeline";
    assert(state.num_debug_pips < COUNTOF(state.debug_pips));
    state.debug_pips[state.num_debug_pips++] = (debug_pipeline_t){ pip, sg_make_pipeline(&desc) };
    return state.debug_pips[state.num_debug_pips - 1].debug;
}

static void update_shadow_targets(void) {
    const int size = state.quality->shadow_size;
    if (state.shadow.size == size) {
        return;
    }
    if (state.shadow.size > 0) {
        gfx_target_destroy(&state.shadow.map);
        gfx_target_destroy(&state.shadow.wide_map);
    }
    state.shadow.size = size;
    state.shadow.wide_valid = false;
    state.shadow.pass = make_shadow_pass(SHADOW_ATLAS * size, size, &state.shadow.map, "shadow-pass");
    state.shadow.wide_pass = make_shadow_pass(size, size, &state.shadow.wide_map, "shadow-wide-pass");
}

static void update_scene_target(void) {
    const float w = sapp_widthf(), h = sapp_heightf();
    const float scale = state.params.scale * fminf(1.0f, sqrtf(state.quality->max_pixels / (w * h)));
    const int width = (int)fmaxf(w * scale, 16.0f), height = (int)fmaxf(h * scale, 16.0f);
    if (width == state.scene.color.width && height == state.scene.color.height) {
        return;
    }
    gfx_target_destroy(&state.scene.color);
    gfx_target_destroy(&state.scene.resolve);
    gfx_target_destroy(&state.scene.depth);
    state.scene.color = gfx_target_create(&(gfx_target_desc_t){
        .width = width,
        .height = height,
        .format = SCENE_FORMAT,
        .sample_count = SCENE_SAMPLES,
        .label = "scene-color",
    });
    state.scene.resolve = gfx_target_create(&(gfx_target_desc_t){
        .width = width,
        .height = height,
        .format = SCENE_FORMAT,
        .resolve = true,
        .label = "scene-resolve",
    });
    state.scene.depth = gfx_target_create(&(gfx_target_desc_t){
        .width = width,
        .height = height,
        .format = SG_PIXELFORMAT_DEPTH,
        .sample_count = SCENE_SAMPLES,
        .label = "scene-depth",
    });
}

//=== frame ====================================================================
static void update_view(const render_frame_t* frame) {
    const float cp = cosf(frame->pitch), sp = sinf(frame->pitch), cy = cosf(frame->yaw), sy = sinf(frame->yaw);
    view_t* v = &state.view;
    v->eye = frame->eye;
    v->width = state.scene.color.width;
    v->height = state.scene.color.height;
    v->fwd = vec3(sy * cp, sp, -cy * cp);
    v->right = vec3(cy, 0.0f, sy);
    v->up = vm_cross(v->right, v->fwd);
    const float aspect = sapp_widthf() / sapp_heightf();
    v->tan_y = tanf(0.5f * frame->fov);
    v->tan_x = v->tan_y * aspect;
    // As far away as possible, the precision of the depth buffer depends on it. The corners of the near plane are
    // further away from the eye than its center.
    const float corner = sqrtf(1.0f + v->tan_x * v->tan_x + v->tan_y * v->tan_y);
    const float near_plane = vm_clamp(0.95f * frame->clearance / corner, MIN_NEAR_PLANE, MAX_NEAR_PLANE);
    const mat44_t look = mat44_look_at_rh(vec3(0, 0, 0), v->fwd, vec3(0, 1, 0));
    v->view_proj = vm_mul(look, mat44_perspective_fov_rh(frame->fov, aspect, near_plane, FAR_PLANE));
}

// the wide shadow map is used behind this distance from the camera
static float shadow_range(void) {
    return 1.1f * state.params.shadow_radius[SHADOW_WIDE - 1];
}

// in the direction of the light, from the center to both sides
static float shadow_depth(int i) {
    return i == SHADOW_WIDE ? 1.5f * state.params.shadow_radius[i] : 260.0f;
}

static void set_shadow(int i, vec3_t center, float height) {
    const float r = state.params.shadow_radius[i], depth = shadow_depth(i);
    const mat44_t look = mat44_look_at_rh(vec3(0, 0, 0), vm_mul(state.light.dir, -1.0f), vec3(0, 1, 0));
    const vec3_t lc = vec3_transform_coord(center, look);
    const float tx = 2.0f * r / (float)state.shadow.size, ty = 2.0f * height / (float)state.shadow.size;
    // The pixels must keep their place on the ground, otherwise the edges of the shadows flicker when the camera moves.
    // The point where the grid of pixels starts is nearby, because it turns around this point when the sun moves.
    const float cell = 32.0f;
    const vec3_t e = vm_mul(state.view.eye, 1.0f / cell);
    const vec3_t start = vm_mul(vec3(roundf(e.x), roundf(e.y), roundf(e.z)), cell);
    const vec3_t ls = vec3_transform_coord(start, look);
    const float cx = ls.x + floorf((lc.x - ls.x) / tx) * tx, cy = ls.y + floorf((lc.y - ls.y) / ty) * ty;
    const mat44_t proj =
        mat44_ortho_off_center_rh(cx - r, cx + r, cy - height, cy + height, -lc.z - depth, -lc.z + depth);
    state.shadow.view_proj[i] = vm_mul(look, proj);
    state.shadow.center[i] = center;
}

static void update_shadow(int i) {
    const float r = state.params.shadow_radius[i];
    const view_t* v = &state.view;
    const vec3_t flat = vm_normalize(vec3(v->fwd.x, 0.0f, v->fwd.z));
    vec3_t center = mad3(v->eye, flat, 0.72f * r);
    center.y += v->fwd.y * 0.5f * r;
    set_shadow(i, center, r);
}

// from above, x and z are the texture coordinates
static mat44_t ground_matrix(vec3_t center, float r) {
    const float flip = sg_query_features().origin_top_left ? -1.0f : 1.0f;
    return (mat44_t){
        .x = { 1.0f / r, 0.0f, 0.0f, 0.0f },
        .z = { 0.0f, flip / r, 0.0f, 0.0f },
        .w = { -center.x / r, -flip * center.z / r, 0.5f, 1.0f },
    };
}

// the same with the height as depth
static mat44_t soil_matrix(vec3_t center) {
    mat44_t m = ground_matrix(center, RENDER_SOIL_RADIUS);
    m.y.z = -0.5f / SOIL_RANGE;
    m.w.z = 0.5f + 0.5f * center.y / SOIL_RANGE;
    return m;
}

static void update_soil_area(void) {
    state.fs.soil_area = v4(state.soil.center, RENDER_SOIL_RADIUS);
    state.fs.soil_area.y += SOIL_RANGE;
    state.vs.vs_soil_area = state.fs.soil_area;
}

// Around the camera in all directions, so that it stays valid when the camera turns.
static void update_wide_shadow(void) {
    const vec3_t eye = state.view.eye, center = state.shadow.center[SHADOW_WIDE], sun = state.light.dir;
    const float r = state.params.shadow_radius[SHADOW_WIDE];
    const float moved = vm_length(vec2(eye.x - center.x, eye.z - center.z));
    // when the screen is black, trees and houses may have been created
    state.shadow.wide_update = !state.shadow.wide_valid || state.fade > 0.9f || moved > WIDE_MOVE
        || r != state.shadow.wide_radius || vm_dot(sun, state.shadow.wide_sun) < WIDE_ANGLE;
    if (state.shadow.wide_update) {
        state.shadow.wide_sun = sun;
        state.shadow.wide_radius = r;
        state.shadow.wide_valid = true;
        // Seen from the sun, the ground isn't as high as it's wide. The rest is for hills and valleys.
        const float height = fminf(r * sun.y + 260.0f * sqrtf(1.0f - sun.y * sun.y), r);
        set_shadow(SHADOW_WIDE, vec3(eye.x, state.eye_ground, eye.z), height);
        state.ground.view_proj = ground_matrix(state.shadow.center[SHADOW_WIDE], r);
    }
}

// from clip space to texture coordinates
static mat44_t shadow_matrix(int i) {
    const float flip = sg_query_features().origin_top_left ? -0.5f : 0.5f;
    const mat44_t bias = {
        .x = { 0.5f, 0.0f, 0.0f, 0.0f },
        .y = { 0.0f, flip, 0.0f, 0.0f },
        .z = { 0.0f, 0.0f, 1.0f, 0.0f },
        .w = { 0.5f, 0.5f, 0.0f, 1.0f },
    };
    return vm_mul(state.shadow.view_proj[i], bias);
}

uint32_t render_frame_index(void) {
    return state.frame;
}

void render_begin_frame(const render_frame_t* frame) {
    state.frame++;
    update_scene_target();
    update_shadow_targets();
    update_view(frame);
    state.fade = frame->fade;
    state.eye_ground = frame->ground;
    state.light = frame->light;
    const render_light_t* l = &state.light;
    const float weather = frame->weather;
    const render_params_t* p = &state.params;
    for (int i = 0; i < SHADOW_ATLAS; i++) {
        update_shadow(i);
    }
    update_wide_shadow();
    const view_t* v = &state.view;
    const quality_t* q = state.quality;
    const float t = frame->time;
    // In a forest, the air is moist and the rays are in front of dark trees. The eye is adapted to the light there.
    // In open land they'd only be an even glow, so they need mist or fog.
    const float forest = sat((frame->adaptation - 1.0f) * 4.0f), mist = sat(l->mist * p->mist);
    const float dust = 0.002f + 0.034f * smooth(0.25f, 0.75f, mist) + 2.0f * l->fog.density;
    const float rays = p->rays * (dust * mix(1.0f, 2.0f, forest) + 0.03f * forest);
    state.vs = (vs_frame_t){
        .view_proj = v->view_proj,
        .vs_eye = v4(v->eye, t),
        .wind = { WIND_X, WIND_Y, (0.8f + 1.1f * weather) * p->wind, 0.0f },
    };
    state.fs = (fs_frame_t){
        .shadow_near = shadow_matrix(0),
        .shadow_far = shadow_matrix(1),
        .shadow_wide = shadow_matrix(SHADOW_WIDE),
        .wide_center = v4(state.shadow.center[SHADOW_WIDE], state.shadow.wide_radius),
        .eye = v4(v->eye, t),
        .sun_dir = v4(l->dir, 1.1f / (float)state.shadow.size),
        .sun_color = v4(l->color, p->exposure * frame->adaptation),
        .ambient = v4(l->ambient[0], l->dusk),
        .ambient_x = v4(l->ambient[1], 0.9f / (float)state.shadow.size),
        .ambient_y = v4(l->ambient[2], p->ambient),
        .ambient_z = v4(l->ambient[3], l->glow),
        .sky_axis = { l->sky_axis.x, l->sky_axis.y, 0.0f, 0.0f },
        .air = v4(l->air, 0.0f),
        .air_grid = { (float)q->air_width, (float)q->air_height, (float)q->air_slices, (float)q->air_slices / 8.0f },
        .screen = {
            1.0f / (float)v->width, 1.0f / (float)v->height, q->soft_shadows ? 1.0f : 0.0f,
            1.0f / (float)state.shadow.size,
        },
        .haze = {
            0.000085f * (1.0f + 1.1f * weather) * p->haze, 1.0f / 420.0f, mist, 190.0f,
        },
        .fog = { l->fog.density, l->fog.top, 1.0f / l->fog.soft, l->fog.above },
        .rays = { 1.0f / 150.0f, rays, 0.0f, 0.0f },
        .cloud_a = l->cloud_a,
        .cloud_b = l->cloud_b,
        .shadow_range = {
            shadow_range(), l->cloud_cover, l->cloud_movement.x, l->cloud_movement.y,
        },
    };
    update_soil_area();
}

const view_t* render_view(void) {
    return &state.view;
}

vec3_t render_sun_dir(void) {
    return state.light.dir;
}

// The shadow of a sphere moves away from the sun without an end. When the sphere is outside of the picture, and its
// shadow doesn't come closer to it, nobody can see this shadow.
static bool is_shadow_in_view(vec3_t center, float radius) {
    const view_t* v = &state.view;
    const vec3_t d = vm_sub(center, v->eye), sun = state.light.dir;
    const float r = radius + SHADOW_MARGIN;
    const float x = vm_dot(d, v->right), y = vm_dot(d, v->up), z = vm_dot(d, v->fwd);
    const float sun_x = vm_dot(sun, v->right), sun_y = vm_dot(sun, v->up), sun_z = vm_dot(sun, v->fwd);
    // for each side of the picture: how far inside is the sphere, and does its shadow move inside
    const float rx = r * sqrtf(1.0f + v->tan_x * v->tan_x), ry = r * sqrtf(1.0f + v->tan_y * v->tan_y);
    return (z > -r || sun_z < 0.0f)
        && (z * v->tan_x + x > -rx || sun_z * v->tan_x + sun_x < 0.0f)
        && (z * v->tan_x - x > -rx || sun_z * v->tan_x - sun_x < 0.0f)
        && (z * v->tan_y + y > -ry || sun_z * v->tan_y + sun_y < 0.0f)
        && (z * v->tan_y - y > -ry || sun_z * v->tan_y - sun_y < 0.0f);
}

// The second shadow map covers more than its range in the corners and straight ahead. A shadow which doesn't come
// closer isn't needed.
static bool is_shadow_in_range(vec3_t center, float radius) {
    const vec3_t d = vm_sub(center, state.view.eye), sun = state.light.dir;
    // the point of the shadow which is closest to the camera
    const vec3_t p = mad3(d, sun, -fmaxf(vm_dot(d, sun), 0.0f));
    return vm_length(p) < shadow_range() + radius + SHADOW_MARGIN;
}

bool render_is_in_shadow_map(int cascade, vec3_t center, float radius) {
    assert(cascade < SHADOW_WIDE);
    const float limit = 1.0f + radius / state.params.shadow_radius[cascade];
    const vec4_t p = vm_mul(vec4(center.x, center.y, center.z, 1.0f), state.shadow.view_proj[cascade]);
    return fabsf(p.x) < limit && fabsf(p.y) < limit && is_shadow_in_view(center, radius)
        && is_shadow_in_range(center, radius);
}

float render_shadow_pixel(int cascade) {
    return 2.0f * state.params.shadow_radius[cascade] / (float)state.shadow.size;
}

bool render_is_visible(vec3_t center, float radius) {
    if (state.in_ground_pass) {
        const vec3_t d = vm_sub(center, state.shadow.center[SHADOW_WIDE]);
        return fmaxf(fabsf(d.x), fabsf(d.z)) < state.shadow.wide_radius + radius;
    }
    if (state.in_soil_pass) {
        const vec3_t d = vm_sub(center, state.soil.center);
        return fmaxf(fabsf(d.x), fabsf(d.z)) < RENDER_SOIL_RADIUS + radius;
    }
    if (state.current_shadow >= 0) {
        const vec3_t d = vm_sub(center, state.shadow.center[state.current_shadow]);
        const float along = vm_dot(d, state.light.dir);
        if (fabsf(along) > shadow_depth(state.current_shadow) + radius) {
            return false;
        }
        if (state.current_shadow < SHADOW_WIDE) {
            return render_is_in_shadow_map(state.current_shadow, center, radius);
        }
        // it's still used when the camera has turned around, so the view doesn't matter
        const float r = 1.42f * state.params.shadow_radius[SHADOW_WIDE] + radius;
        return vm_lengthsq(d) - along * along < r * r;
    }
    const view_t* v = &state.view;
    const vec3_t d = vm_sub(center, v->eye);
    const float z = vm_dot(d, v->fwd);
    return z > -radius
        && fabsf(vm_dot(d, v->right)) < z * v->tan_x + radius * sqrtf(1.0f + v->tan_x * v->tan_x)
        && fabsf(vm_dot(d, v->up)) < z * v->tan_y + radius * sqrtf(1.0f + v->tan_y * v->tan_y);
}

//=== passes ===================================================================
bool render_begin_shadow_pass(int cascade) {
    if (cascade == SHADOW_WIDE) {
        if (!state.shadow.wide_update) {
            return false;
        }
        sg_begin_pass(&state.shadow.wide_pass);
    } else {
        if (cascade == 0) {
            sg_begin_pass(&state.shadow.pass);
        }
        const int size = state.shadow.size;
        sg_apply_viewport(cascade * size, 0, size, size, true);
    }
    state.current_shadow = cascade;
    return true;
}

void render_end_shadow_pass(void) {
    if (state.current_shadow >= SHADOW_ATLAS - 1) {
        sg_end_pass();
    }
    state.current_shadow = -1;
}

bool render_begin_ground_pass(void) {
    if (!state.shadow.wide_update) {
        return false;
    }
    sg_begin_pass(&state.ground.pass);
    state.in_ground_pass = true;
    return true;
}

void render_end_ground_pass(void) {
    sg_end_pass();
    state.in_ground_pass = false;
}

bool render_begin_soil_pass(bool changed) {
    const vec3_t eye = state.view.eye, center = state.soil.center;
    const float moved = vm_length(vec2(eye.x - center.x, eye.z - center.z));
    if (state.soil.valid && !changed && moved < SOIL_MOVE) {
        return false;
    }
    // the pixels keep their place, otherwise the feet of plants flicker
    const float texel = 2.0f * RENDER_SOIL_RADIUS / SOIL_SIZE;
    state.soil.center = vec3(roundf(eye.x / texel) * texel, state.eye_ground, roundf(eye.z / texel) * texel);
    state.soil.view_proj = soil_matrix(state.soil.center);
    state.soil.valid = true;
    update_soil_area();
    sg_begin_pass(&state.soil.pass);
    state.in_soil_pass = true;
    return true;
}

void render_end_soil_pass(void) {
    sg_end_pass();
    state.in_soil_pass = false;
}

void render_begin_scene_pass(void) {
    const quality_t* q = state.quality;
    air_draw(q->air_width, q->air_height, q->air_slices, state.fade > 0.9f);
    sg_begin_pass(&(sg_pass){
        .action = {
            .colors[0] = { .load_action = SG_LOADACTION_CLEAR, .store_action = SG_STOREACTION_DONTCARE },
            .depth = { .load_action = SG_LOADACTION_CLEAR, .clear_value = 1.0f },
        },
        .attachments = {
            .colors[0] = state.scene.color.att,
            .resolves[0] = state.scene.resolve.att,
            .depth_stencil = state.scene.depth.att,
        },
        .label = "scene-pass",
    });
}

void render_begin_display_pass(const sg_pass* offscreen) {
    sg_end_pass();
    if (offscreen) {
        sg_begin_pass(offscreen);
    } else {
        sg_begin_pass(&(sg_pass){
            .action.colors[0].load_action = SG_LOADACTION_DONTCARE,
            .swapchain = sglue_swapchain(),
            .label = "display-pass",
        });
    }
    post_draw(state.scene.resolve.tex, state.fade);
}

void render_begin_loading_pass(void) {
    sg_begin_pass(&(sg_pass){
        .action.colors[0] = { .load_action = SG_LOADACTION_CLEAR, .clear_value = { 0.05f, 0.06f, 0.05f, 1.0f } },
        .swapchain = sglue_swapchain(),
        .label = "loading-pass",
    });
}

//=== shared resources =========================================================
void render_set_sun_map(sg_view view) {
    state.sun_map = view;
}

void render_set_materials(const pixels_t* color, const pixels_t* normal) {
    state.material_color = gfx_texture_create(&(gfx_texture_desc_t){
        .width = color->width,
        .height = color->height,
        .num_layers = color->num_layers,
        .num_mips = color->num_mips,
        .skip_mips = state.quality->skip_mips,
        .data = color->data,
        .size = color->size,
        .label = "material-colors",
    });
    state.material_normal = gfx_texture_create(&(gfx_texture_desc_t){
        .width = normal->width,
        .height = normal->height,
        .num_layers = normal->num_layers,
        .num_mips = normal->num_mips,
        .skip_mips = state.quality->skip_mips,
        .data = normal->data,
        .size = normal->size,
        .label = "material-normals",
    });
}

void render_bind_materials(sg_bindings* bind) {
    bind->views[VIEW_material_color] = state.material_color.view;
    bind->views[VIEW_material_normal] = state.material_normal.view;
    bind->samplers[SMP_repeat_smp] = state.repeat_smp[state.quality - qualities];
}

void render_bind(sg_bindings* bind) {
    // in the shadow pass, the shadow map can't be a texture at the same time
    if (state.current_shadow < 0) {
        bind->views[VIEW_shadow_map] = state.shadow.map.tex;
        bind->views[VIEW_shadow_wide_map] = state.shadow.wide_map.tex;
        bind->samplers[SMP_shadow_smp] = state.shadow.smp;
        bind->views[VIEW_sun_map] = state.sun_map;
        bind->samplers[SMP_clamp_smp] = state.clamp_smp;
        bind->views[VIEW_cloud_map] = state.light.cloud_map;
        bind->samplers[SMP_cloud_smp] = state.cloud_smp;
        bind->views[VIEW_sky_map] = state.light.sky_map;
        bind->views[VIEW_air_map] = air_texture();
        if (!state.in_soil_pass) {
            bind->views[VIEW_soil_color] = state.soil.color.tex;
            bind->views[VIEW_soil_depth] = state.soil.depth.tex;
            bind->samplers[SMP_soil_smp] = state.soil.smp;
        }
    }
    render_bind_materials(bind);
}

sg_view render_ground_map(void) {
    return state.ground.map.tex;
}

void render_apply_fs_uniforms(void) {
    sg_apply_uniforms(UB_fs_frame, &SG_RANGE(state.fs));
}

void render_apply_uniforms(render_stage_t stage) {
    if (stage == RENDER_SHADOW || stage == RENDER_GROUND || stage == RENDER_SOIL) {
        vs_frame_t vs = state.vs;
        const mat44_t view_proj = stage == RENDER_GROUND ? state.ground.view_proj
            : (stage == RENDER_SOIL ? state.soil.view_proj : state.shadow.view_proj[state.current_shadow]);
        // the shaders subtract the eye
        vs.view_proj = vm_mul(trans44(state.view.eye), view_proj);
        sg_apply_uniforms(UB_vs_frame, &SG_RANGE(vs));
        if (stage == RENDER_SOIL) {
            render_apply_fs_uniforms();
        }
    } else {
        sg_apply_uniforms(UB_vs_frame, &SG_RANGE(state.vs));
        render_apply_fs_uniforms();
    }
}
