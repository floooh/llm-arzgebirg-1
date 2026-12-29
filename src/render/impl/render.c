// LLM maintained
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

#define SHADOW_SIZE (2048)
#define GROUND_SIZE (1024)
#define SOIL_SIZE (1024)            // these two are also in common.glsl
#define SOIL_RANGE (120.0f)         // the ground isn't higher or lower than this around the camera
#define SOIL_RADIUS (64.0f)
#define SOIL_MOVE (8.0f)            // drawn again when the camera has moved this far
#define SHADOW_ATLAS (2)            // number of shadow maps in the first texture, the wide one has its own
#define WIDE_MOVE (60.0f)           // the wide shadow map is drawn again when the camera has moved this far
#define WIDE_ANGLE (0.99998f)       // cosine, the same for the sun
#define MIN_NEAR_PLANE (0.18f)      // next to a wall
#define MAX_NEAR_PLANE (5.0f)       // from the air
#define FAR_PLANE (36000.0f)        // the surroundings end 20 km behind the border
#define SCENE_FORMAT (SG_PIXELFORMAT_RGB10A2)     // see hdr_encode() in common.glsl

typedef struct {
    float max_pixels;               // the scene is drawn with a lower resolution on large displays
    int air_width, air_height, air_slices;
} quality_t;

static const quality_t qualities[RENDER_NUM_QUALITIES] = {
    [RENDER_QUALITY_LOW] = { 1.0e6f, 64, 36, 16 },
    [RENDER_QUALITY_MEDIUM] = { 1.5e6f, 96, 54, 24 },
    [RENDER_QUALITY_HIGH] = { 1.9e6f, 128, 72, 32 },
};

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
        sg_pass pass, wide_pass;
        gfx_target_t map, wide_map;
        sg_sampler smp;
        mat44_t view_proj[SHADOW_NUM];
        vec3_t center[SHADOW_NUM];
        // of the wide shadow map: for which light it was drawn, and if it has to be drawn in this frame
        vec3_t wide_sun;
        float wide_radius;
        bool wide_update;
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
        mat44_t view_proj;
        vec3_t center;
        bool valid;
    } soil;
    struct {
        gfx_target_t color, resolve, depth;
    } scene;
    int current_shadow;             // -1 in the scene pass
    bool in_ground_pass, in_soil_pass;
    sg_view sun_map;
    gfx_texture_t material_color, material_normal;
    sg_sampler clamp_smp, repeat_smp, cloud_smp;
    sg_pipeline mesh, mesh_shadow, instance, instance_shadow;
    sg_bindings mesh_bind;
} state = {
    .params = {
        .shadow_radius = { 26.0f, 150.0f, 1000.0f },
        .ambient = 1.45f, .fog = 1.0f, .mist = 1.0f, .wind = 1.0f,
        .exposure = 0.60f,
        .white = 1.05f, .contrast = 0.42f, .saturation = 1.22f, .tint = 1.0f,
    },
};

//=== setup ====================================================================
void render_set_quality(render_quality_t quality) {
    state.quality = &qualities[quality];
}

render_params_t* render_params(void) {
    return &state.params;
}

static sg_pass make_shadow_pass(int width, gfx_target_t* map, const char* label) {
    *map = gfx_target_create(&(gfx_target_desc_t){
        .width = width,
        .height = SHADOW_SIZE,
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

static sg_vertex_attr_state instance_attr(size_t offset, sg_vertex_format format) {
    return (sg_vertex_attr_state){ .buffer_index = 1, .offset = (int)offset, .format = format };
}

void render_init(const render_init_t* desc) {
    render_set_quality(desc->quality);
    state.params.scale = desc->scale;
    state.current_shadow = -1;
    state.shadow.pass = make_shadow_pass(SHADOW_ATLAS * SHADOW_SIZE, &state.shadow.map, "shadow-pass");
    state.shadow.wide_pass = make_shadow_pass(SHADOW_SIZE, &state.shadow.wide_map, "shadow-wide-pass");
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
    state.soil.smp = sg_make_sampler(&(sg_sampler_desc){ .label = "soil-sampler" });
    state.soil.pass = (sg_pass){
        .action = {
            .colors[0].load_action = SG_LOADACTION_CLEAR,
            .depth = {
                .load_action = SG_LOADACTION_CLEAR, .store_action = SG_STOREACTION_STORE, .clear_value = 1.0f,
            },
        },
        .attachments = {
            .colors[0] = state.soil.color.att,
            .depth_stencil = state.soil.depth.att,
        },
        .label = "soil-pass",
    };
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
    state.repeat_smp = sg_make_sampler(&(sg_sampler_desc){
        .min_filter = SG_FILTER_LINEAR,
        .mag_filter = SG_FILTER_LINEAR,
        .mipmap_filter = SG_FILTER_LINEAR,
        .max_anisotropy = 8,
        .label = "repeat-sampler",
    });
    sg_pipeline_desc mesh = {
        .shader = sg_make_shader(mesh_shader_desc(sg_query_backend())),
        .index_type = SG_INDEXTYPE_UINT32,
        .cull_mode = SG_CULLMODE_BACK,
        .label = "mesh-pipeline",
    };
    render_init_mesh_layout(&mesh.layout, ATTR_mesh_pos, ATTR_mesh_normal, ATTR_mesh_texcoord, ATTR_mesh_color0);
    state.mesh = render_make_pipeline(RENDER_SCENE, &mesh);
    state.mesh_shadow = render_make_pipeline(RENDER_SHADOW, &(sg_pipeline_desc){
        .shader = sg_make_shader(mesh_shadow_shader_desc(sg_query_backend())),
        .layout = {
            .buffers[0].stride = sizeof(vertex_t),
            .attrs[ATTR_mesh_shadow_pos].format = SG_VERTEXFORMAT_FLOAT3,
        },
        .index_type = SG_INDEXTYPE_UINT32,
        .label = "mesh-shadow-pipeline",
    });
    sg_pipeline_desc instance = {
        .shader = sg_make_shader(instance_shader_desc(sg_query_backend())),
        .layout = {
            .buffers[1] = { .stride = sizeof(render_instance_t), .step_func = SG_VERTEXSTEP_PER_INSTANCE },
            .attrs = {
                [ATTR_instance_inst_pos] = instance_attr(offsetof(render_instance_t, pos), SG_VERTEXFORMAT_FLOAT3),
                [ATTR_instance_inst_rot] = instance_attr(offsetof(render_instance_t, rot), SG_VERTEXFORMAT_SHORT4N),
                [ATTR_instance_inst_scale] =
                    instance_attr(offsetof(render_instance_t, scale), SG_VERTEXFORMAT_USHORT4N),
                [ATTR_instance_inst_tint] = instance_attr(offsetof(render_instance_t, tint), SG_VERTEXFORMAT_UBYTE4N),
            },
        },
        .index_type = SG_INDEXTYPE_UINT32,
        .cull_mode = SG_CULLMODE_BACK,
        .label = "instance-pipeline",
    };
    render_init_mesh_layout(&instance.layout, ATTR_instance_pos, ATTR_instance_normal, ATTR_instance_texcoord,
        ATTR_instance_color0);
    state.instance = render_make_pipeline(RENDER_SCENE, &instance);
    state.instance_shadow = render_make_pipeline(RENDER_SHADOW, &(sg_pipeline_desc){
        .shader = sg_make_shader(instance_shadow_shader_desc(sg_query_backend())),
        .layout = {
            .buffers = {
                [0].stride = sizeof(vertex_t),
                [1] = { .stride = sizeof(render_instance_t), .step_func = SG_VERTEXSTEP_PER_INSTANCE },
            },
            .attrs = {
                [ATTR_instance_shadow_pos].format = SG_VERTEXFORMAT_FLOAT3,
                [ATTR_instance_shadow_inst_pos] =
                    instance_attr(offsetof(render_instance_t, pos), SG_VERTEXFORMAT_FLOAT3),
                [ATTR_instance_shadow_inst_rot] =
                    instance_attr(offsetof(render_instance_t, rot), SG_VERTEXFORMAT_SHORT4N),
                [ATTR_instance_shadow_inst_scale] =
                    instance_attr(offsetof(render_instance_t, scale), SG_VERTEXFORMAT_USHORT4N),
            },
        },
        .index_type = SG_INDEXTYPE_UINT32,
        .label = "instance-shadow-pipeline",
    });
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

// in the direction of the light, from the center to both sides
static float shadow_depth(int i) {
    return i == SHADOW_WIDE ? 1.5f * state.params.shadow_radius[i] : 260.0f;
}

static void set_shadow(int i, vec3_t center, float height) {
    const float r = state.params.shadow_radius[i], depth = shadow_depth(i);
    // a fixed distance from the origin, otherwise the shadows would move with the camera
    const mat44_t look = mat44_look_at_rh(vec3(0, 0, 0), vm_mul(state.light.dir, -1.0f), vec3(0, 1, 0));
    const vec3_t lc = vec3_transform_coord(center, look);
    const float tx = 2.0f * r / SHADOW_SIZE, ty = 2.0f * height / SHADOW_SIZE;
    const float cx = floorf(lc.x / tx) * tx, cy = floorf(lc.y / ty) * ty;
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
    mat44_t m = ground_matrix(center, SOIL_RADIUS);
    m.y.z = -0.5f / SOIL_RANGE;
    m.w.z = 0.5f + 0.5f * center.y / SOIL_RANGE;
    return m;
}

// Around the camera in all directions, so that it stays valid when the camera turns.
static void update_wide_shadow(void) {
    const vec3_t eye = state.view.eye, center = state.shadow.center[SHADOW_WIDE], sun = state.light.dir;
    const float r = state.params.shadow_radius[SHADOW_WIDE];
    const float moved = vm_length(vec2(eye.x - center.x, eye.z - center.z));
    // when the screen is black, trees and houses may have been created
    state.shadow.wide_update = state.fade > 0.9f || moved > WIDE_MOVE || r != state.shadow.wide_radius
        || vm_dot(sun, state.shadow.wide_sun) < WIDE_ANGLE;
    if (state.shadow.wide_update) {
        state.shadow.wide_sun = sun;
        state.shadow.wide_radius = r;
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
        .sun_dir = v4(l->dir, 1.1f / SHADOW_SIZE),
        .sun_color = v4(l->color, p->exposure * frame->adaptation),
        .ambient = v4(l->ambient[0], l->dusk),
        .ambient_x = v4(l->ambient[1], 0.9f / SHADOW_SIZE),
        .ambient_y = v4(l->ambient[2], p->ambient),
        .ambient_z = v4(l->ambient[3], 0.0f),
        .sky_axis = { l->sky_axis.x, l->sky_axis.y, 0.0f, 0.0f },
        .air = v4(l->air, 0.0f),
        .air_grid = { (float)q->air_width, (float)q->air_height, (float)q->air_slices, (float)q->air_slices / 8.0f },
        .screen = { 1.0f / (float)v->width, 1.0f / (float)v->height, 0.0f, 0.0f },
        .fog = {
            0.000105f * (1.0f + 1.1f * weather) * p->fog, 1.0f / 420.0f, sat(l->mist * p->mist), 190.0f,
        },
        .cloud_a = l->cloud_a,
        .cloud_b = l->cloud_b,
        .shadow_range = {
            1.1f * p->shadow_radius[1], l->cloud_cover, l->cloud_movement.x, l->cloud_movement.y,
        },
    };
    state.fs.soil_area = v4(state.soil.center, SOIL_RADIUS);
    state.fs.soil_area.y += SOIL_RANGE;
}

const view_t* render_view(void) {
    return &state.view;
}

vec3_t render_sun_dir(void) {
    return state.light.dir;
}

bool render_is_in_shadow_map(int cascade, vec3_t center, float radius) {
    const float limit = 1.0f + radius / state.params.shadow_radius[cascade];
    const vec4_t p = vm_mul(vec4(center.x, center.y, center.z, 1.0f), state.shadow.view_proj[cascade]);
    return fabsf(p.x) < limit && fabsf(p.y) < limit;
}

bool render_is_visible(vec3_t center, float radius) {
    if (state.in_ground_pass) {
        const vec3_t d = vm_sub(center, state.shadow.center[SHADOW_WIDE]);
        return fmaxf(fabsf(d.x), fabsf(d.z)) < state.shadow.wide_radius + radius;
    }
    if (state.in_soil_pass) {
        const vec3_t d = vm_sub(center, state.soil.center);
        return fmaxf(fabsf(d.x), fabsf(d.z)) < SOIL_RADIUS + radius;
    }
    if (state.current_shadow >= 0) {
        const vec3_t d = vm_sub(center, state.shadow.center[state.current_shadow]);
        const float along = vm_dot(d, state.light.dir);
        const float r = 1.42f * state.params.shadow_radius[state.current_shadow] + radius;
        return fabsf(along) < shadow_depth(state.current_shadow) + radius && vm_lengthsq(d) - along * along < r * r;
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
        sg_apply_viewport(cascade * SHADOW_SIZE, 0, SHADOW_SIZE, SHADOW_SIZE, true);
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
    const vec3_t eye = state.view.eye;
    const vec2_t d = vec2(eye.x - state.soil.center.x, eye.z - state.soil.center.z);
    if (state.soil.valid && !changed && vm_length(d) < SOIL_MOVE) {
        return false;
    }
    state.soil.valid = true;
    state.soil.center = vec3(eye.x, state.eye_ground, eye.z);
    state.soil.view_proj = soil_matrix(state.soil.center);
    state.fs.soil_area = v4(state.soil.center, SOIL_RADIUS);
    state.fs.soil_area.y += SOIL_RANGE;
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
    air_draw(q->air_width, q->air_height, q->air_slices);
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
        .data = color->data,
        .size = color->size,
        .label = "material-colors",
    });
    state.material_normal = gfx_texture_create(&(gfx_texture_desc_t){
        .width = normal->width,
        .height = normal->height,
        .num_layers = normal->num_layers,
        .num_mips = normal->num_mips,
        .data = normal->data,
        .size = normal->size,
        .label = "material-normals",
    });
}

void render_bind_materials(sg_bindings* bind) {
    bind->views[VIEW_material_color] = state.material_color.view;
    bind->views[VIEW_material_normal] = state.material_normal.view;
    bind->samplers[SMP_repeat_smp] = state.repeat_smp;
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

void render_begin_meshes(render_stage_t stage) {
    state.mesh_bind = (sg_bindings){ 0 };
    if (stage == RENDER_SHADOW) {
        sg_apply_pipeline(state.mesh_shadow);
    } else {
        render_bind(&state.mesh_bind);
        sg_apply_pipeline(state.mesh);
    }
    render_apply_uniforms(stage);
}

void render_bind_mesh(const gfx_mesh_t* mesh) {
    state.mesh_bind.vertex_buffers[0] = mesh->vbuf;
    state.mesh_bind.index_buffer = mesh->ibuf;
    sg_apply_bindings(&state.mesh_bind);
}

void render_mesh_part(int first, int num) {
    sg_draw(first, num, 1);
}

void render_mesh(const gfx_mesh_t* mesh) {
    // everything in it can be instances, for instance the props in a square of the map
    if (mesh->num_indices > 0) {
        render_bind_mesh(mesh);
        render_mesh_part(0, mesh->num_indices);
    }
}

void render_begin_instances(render_stage_t stage, sg_buffer instances) {
    state.mesh_bind = (sg_bindings){ .vertex_buffers[1] = instances };
    if (stage == RENDER_SHADOW) {
        sg_apply_pipeline(state.instance_shadow);
    } else {
        render_bind(&state.mesh_bind);
        sg_apply_pipeline(state.instance);
    }
    render_apply_uniforms(stage);
}

void render_instances(const gfx_mesh_t* mesh, int first, int num) {
    if (mesh->num_indices == 0) {
        return;
    }
    state.mesh_bind.vertex_buffers[0] = mesh->vbuf;
    state.mesh_bind.vertex_buffer_offsets[1] = first * (int)sizeof(render_instance_t);
    state.mesh_bind.index_buffer = mesh->ibuf;
    sg_apply_bindings(&state.mesh_bind);
    sg_draw(0, mesh->num_indices, num);
}
