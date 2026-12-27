// LLM maintained
#include "sokol_app.h"
#include "sokol_gfx.h"
#include "sokol_glue.h"
#include "render/render.h"
#include "render.glsl.h"

#define SHADOW_SIZE (2048)
#define SHADOW_DEPTH (260.0f)       // in the direction of the light, from the center to both sides
#define CLOUD_SIZE (512)
#define MIN_NEAR_PLANE (0.18f)      // next to a wall
#define MAX_NEAR_PLANE (5.0f)       // from the air
#define FAR_PLANE (36000.0f)        // the surroundings end 20 km behind the border
#define MAX_PIXELS (1.9e6f)         // the scene is drawn with a lower resolution on large displays

static struct {
    view_t view;
    vec3_t sun_dir;
    float fade;
    render_params_t params;
    vs_frame_t vs;
    fs_frame_t fs;
    sky_params_t sky_params;
    struct {
        sg_pass pass;
        sg_view tex;
        sg_sampler smp;
        mat44_t view_proj[SHADOW_NUM];
        vec3_t center[SHADOW_NUM];
    } shadow;
    struct {
        int width, height;
        sg_image color, resolve, depth;
        sg_view color_att, resolve_att, depth_att, tex;
    } scene;
    int current_shadow;             // -1 in the scene pass
    sg_view sun_map, cloud_map, material_color, material_normal;
    sg_sampler clamp_smp, repeat_smp, cloud_smp;
    sg_pipeline sky, post, mesh, mesh_shadow;
    sg_bindings mesh_bind;
} state = {
    .params = {
        .scale = 1.0f,
        .shadow_radius = { 26.0f, 150.0f },
        .sun = 1.0f, .ambient = 1.0f, .fog = 1.0f, .mist = 1.0f, .wind = 1.0f,
        .exposure = 0.60f,
        .white = 1.12f, .contrast = 0.55f, .saturation = 1.0f,
        .sharpen = 0.35f, .vignette = 0.32f,
    },
};

static vec4_t v4(vec3_t v, float w) {
    return (vec4_t){ v.x, v.y, v.z, w };
}

//=== setup ====================================================================
render_params_t* render_params(void) {
    return &state.params;
}

// The shadows of the clouds need the noise for each pixel, a texture is faster. The sky uses the function itself.
static void init_clouds(void) {
    const sg_image img = sg_make_image(&(sg_image_desc){
        .usage.color_attachment = true,
        .width = CLOUD_SIZE,
        .height = CLOUD_SIZE,
        .pixel_format = SG_PIXELFORMAT_R8,
        .sample_count = 1,
        .label = "cloud-map",
    });
    const sg_view att = sg_make_view(&(sg_view_desc){
        .color_attachment.image = img,
        .label = "cloud-attachment",
    });
    const sg_shader shd = sg_make_shader(clouds_shader_desc(sg_query_backend()));
    const sg_pipeline pip = sg_make_pipeline(&(sg_pipeline_desc){
        .shader = shd,
        .colors[0].pixel_format = SG_PIXELFORMAT_R8,
        .depth.pixel_format = SG_PIXELFORMAT_NONE,
        .sample_count = 1,
        .label = "cloud-pipeline",
    });
    sg_begin_pass(&(sg_pass){
        .action.colors[0].load_action = SG_LOADACTION_DONTCARE,
        .attachments.colors[0] = att,
        .label = "cloud-pass",
    });
    sg_apply_pipeline(pip);
    sg_draw(0, 3, 1);
    sg_end_pass();
    sg_destroy_pipeline(pip);
    sg_destroy_shader(shd);
    sg_destroy_view(att);
    state.cloud_map = sg_make_view(&(sg_view_desc){ .texture.image = img, .label = "cloud-map" });
    state.cloud_smp = sg_make_sampler(&(sg_sampler_desc){
        .min_filter = SG_FILTER_LINEAR,
        .mag_filter = SG_FILTER_LINEAR,
        .label = "cloud-sampler",
    });
}

void render_init(void) {
    state.current_shadow = -1;
    const sg_image img = sg_make_image(&(sg_image_desc){
        .usage.depth_stencil_attachment = true,
        .width = SHADOW_NUM * SHADOW_SIZE,
        .height = SHADOW_SIZE,
        .pixel_format = SG_PIXELFORMAT_DEPTH,
        .sample_count = 1,
        .label = "shadow-map",
    });
    state.shadow.pass = (sg_pass){
        .action.depth = {
            .load_action = SG_LOADACTION_CLEAR,
            .store_action = SG_STOREACTION_STORE,
            .clear_value = 1.0f,
        },
        .attachments.depth_stencil = sg_make_view(&(sg_view_desc){
            .depth_stencil_attachment.image = img,
            .label = "shadow-attachment",
        }),
        .label = "shadow-pass",
    };
    state.shadow.tex = sg_make_view(&(sg_view_desc){ .texture.image = img, .label = "shadow-texture" });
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
    state.repeat_smp = sg_make_sampler(&(sg_sampler_desc){
        .min_filter = SG_FILTER_LINEAR,
        .mag_filter = SG_FILTER_LINEAR,
        .mipmap_filter = SG_FILTER_LINEAR,
        .max_anisotropy = 8,
        .label = "repeat-sampler",
    });
    state.sky = render_make_pipeline(RENDER_SCENE, &(sg_pipeline_desc){
        .shader = sg_make_shader(sky_shader_desc(sg_query_backend())),
        .label = "sky-pipeline",
    });
    state.post = sg_make_pipeline(&(sg_pipeline_desc){
        .shader = sg_make_shader(post_shader_desc(sg_query_backend())),
        .label = "post-pipeline",
    });
    sg_pipeline_desc mesh = {
        .shader = sg_make_shader(mesh_shader_desc(sg_query_backend())),
        .index_type = SG_INDEXTYPE_UINT32,
        .cull_mode = SG_CULLMODE_BACK,
        .label = "mesh-pipeline",
    };
    mesh_init_layout(&mesh.layout, ATTR_mesh_pos, ATTR_mesh_normal, ATTR_mesh_texcoord, ATTR_mesh_color0);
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
    init_clouds();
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
            res.colors[0].pixel_format = SG_PIXELFORMAT_RGBA8;
            break;
        case RENDER_BAKE:
            res.sample_count = 1;
            res.color_count = 2;
            res.colors[0].pixel_format = SG_PIXELFORMAT_RGBA8;
            res.colors[1].pixel_format = SG_PIXELFORMAT_RGBA8;
            res.alpha_to_coverage_enabled = false;
            break;
    }
    return sg_make_pipeline(&res);
}

static void destroy_scene_target(void) {
    sg_destroy_view(state.scene.color_att);
    sg_destroy_view(state.scene.resolve_att);
    sg_destroy_view(state.scene.depth_att);
    sg_destroy_view(state.scene.tex);
    sg_destroy_image(state.scene.color);
    sg_destroy_image(state.scene.resolve);
    sg_destroy_image(state.scene.depth);
}

static void update_scene_target(void) {
    const float w = sapp_widthf(), h = sapp_heightf();
    const float scale = state.params.scale * fminf(1.0f, sqrtf(MAX_PIXELS / (w * h)));
    const int width = (int)fmaxf(w * scale, 16.0f), height = (int)fmaxf(h * scale, 16.0f);
    if (width == state.scene.width && height == state.scene.height) {
        return;
    }
    if (state.scene.width > 0) {
        destroy_scene_target();
    }
    state.scene.width = width;
    state.scene.height = height;
    state.scene.color = sg_make_image(&(sg_image_desc){
        .usage.color_attachment = true,
        .width = width,
        .height = height,
        .pixel_format = SG_PIXELFORMAT_RGBA8,
        .sample_count = SCENE_SAMPLES,
        .label = "scene-color",
    });
    state.scene.resolve = sg_make_image(&(sg_image_desc){
        .usage.resolve_attachment = true,
        .width = width,
        .height = height,
        .pixel_format = SG_PIXELFORMAT_RGBA8,
        .sample_count = 1,
        .label = "scene-resolve",
    });
    state.scene.depth = sg_make_image(&(sg_image_desc){
        .usage.depth_stencil_attachment = true,
        .width = width,
        .height = height,
        .pixel_format = SG_PIXELFORMAT_DEPTH,
        .sample_count = SCENE_SAMPLES,
        .label = "scene-depth",
    });
    state.scene.color_att = sg_make_view(&(sg_view_desc){
        .color_attachment.image = state.scene.color,
        .label = "scene-color-attachment",
    });
    state.scene.resolve_att = sg_make_view(&(sg_view_desc){
        .resolve_attachment.image = state.scene.resolve,
        .label = "scene-resolve-attachment",
    });
    state.scene.depth_att = sg_make_view(&(sg_view_desc){
        .depth_stencil_attachment.image = state.scene.depth,
        .label = "scene-depth-attachment",
    });
    state.scene.tex = sg_make_view(&(sg_view_desc){
        .texture.image = state.scene.resolve,
        .label = "scene-texture",
    });
}

//=== frame ====================================================================
static void update_view(const render_frame_t* frame) {
    const float cp = cosf(frame->pitch), sp = sinf(frame->pitch), cy = cosf(frame->yaw), sy = sinf(frame->yaw);
    view_t* v = &state.view;
    v->eye = frame->eye;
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

typedef struct { float elevation; vec3_t sun, zenith, horizon; float glow, mist; } sky_key_t;

// the color of the light depends on the height of the sun
static sky_key_t sky_at(float elevation) {
    static const sky_key_t keys[] = {
        { -14.0f, { 0.11f, 0.15f, 0.26f }, { 0.012f, 0.019f, 0.048f }, { 0.030f, 0.042f, 0.080f }, 0.2f, 0.5f },
        { -5.0f, { 0.01f, 0.01f, 0.01f }, { 0.035f, 0.056f, 0.140f }, { 0.20f, 0.14f, 0.16f }, 1.0f, 0.70f },
        { -1.0f, { 0.55f, 0.24f, 0.12f }, { 0.060f, 0.095f, 0.220f }, { 0.46f, 0.28f, 0.22f }, 1.2f, 0.78f },
        { 3.0f, { 2.20f, 0.95f, 0.38f }, { 0.090f, 0.150f, 0.310f }, { 0.62f, 0.42f, 0.32f }, 1.3f, 0.80f },
        { 12.0f, { 4.00f, 2.60f, 1.45f }, { 0.100f, 0.210f, 0.470f }, { 0.58f, 0.60f, 0.62f }, 0.9f, 0.50f },
        { 30.0f, { 4.75f, 4.10f, 3.25f }, { 0.095f, 0.230f, 0.560f }, { 0.50f, 0.64f, 0.80f }, 0.5f, 0.12f },
        { 65.0f, { 5.10f, 4.65f, 3.95f }, { 0.085f, 0.220f, 0.580f }, { 0.48f, 0.66f, 0.88f }, 0.4f, 0.0f },
    };
    int i = 0;
    while (i < COUNTOF(keys) - 2 && elevation > keys[i + 1].elevation) {
        i++;
    }
    const sky_key_t *a = &keys[i], *b = &keys[i + 1];
    const float t = sat((elevation - a->elevation) / (b->elevation - a->elevation));
    return (sky_key_t){
        .sun = vm_lerp(a->sun, b->sun, t),
        .zenith = vm_lerp(a->zenith, b->zenith, t),
        .horizon = vm_lerp(a->horizon, b->horizon, t),
        .glow = mix(a->glow, b->glow, t),
        .mist = mix(a->mist, b->mist, t),
    };
}

// Clouds take the color out of the sky, but they are bright: the light comes from all sides. There's more haze.
static sky_key_t apply_weather(sky_key_t sky, float weather) {
    const vec3_t lum = vec3(0.3f, 0.6f, 0.1f);
    const vec3_t zenith = vm_mul(vec3(0.98f, 1.02f, 1.10f), 1.75f * vm_dot(sky.zenith, lum));
    const vec3_t horizon = vm_mul(vec3(0.96f, 1.01f, 1.08f), 1.06f * vm_dot(sky.horizon, lum));
    sky.zenith = vm_lerp(sky.zenith, zenith, 0.85f * weather);
    sky.horizon = vm_lerp(sky.horizon, horizon, 0.85f * weather);
    sky.sun = vm_mul(sky.sun, 1.0f - 0.42f * weather);
    sky.mist = fmaxf(sky.mist, 0.42f * weather);
    return sky;
}

// late summer at a latitude of 50.5 degrees
static vec3_t sun_direction(float hour) {
    const float lat = vm_radians(50.5f), decl = vm_radians(13.0f), a = (hour - 12.0f) * VECMATH_PI / 12.0f;
    const float east = -cosf(decl) * sinf(a);
    const float up = sinf(lat) * sinf(decl) + cosf(lat) * cosf(decl) * cosf(a);
    const float north = cosf(lat) * sinf(decl) - sinf(lat) * cosf(decl) * cosf(a);
    return vm_normalize(vec3(east, up, -north));
}

static void update_shadow(int i) {
    const float r = state.params.shadow_radius[i];
    const view_t* v = &state.view;
    const vec3_t flat = vm_normalize(vec3(v->fwd.x, 0.0f, v->fwd.z));
    vec3_t center = mad3(v->eye, flat, 0.72f * r);
    center.y += v->fwd.y * 0.5f * r;
    // a fixed distance from the origin, otherwise the shadows would move with the camera
    const mat44_t look = mat44_look_at_rh(vec3(0, 0, 0), vm_mul(state.sun_dir, -1.0f), vec3(0, 1, 0));
    const vec3_t lc = vec3_transform_coord(center, look);
    const float texel = 2.0f * r / SHADOW_SIZE;
    const float cx = floorf(lc.x / texel) * texel, cy = floorf(lc.y / texel) * texel;
    const mat44_t proj =
        mat44_ortho_off_center_rh(cx - r, cx + r, cy - r, cy + r, -lc.z - SHADOW_DEPTH, -lc.z + SHADOW_DEPTH);
    state.shadow.view_proj[i] = vm_mul(look, proj);
    state.shadow.center[i] = center;
}

// from clip space to texture coordinates
static mat44_t shadow_matrix(int i) {
    const sg_backend backend = sg_query_backend();
    const bool origin_bottom_left = backend == SG_BACKEND_GLCORE || backend == SG_BACKEND_GLES3;
    const float flip = origin_bottom_left ? 0.5f : -0.5f;
    const mat44_t bias = {
        .x = { 0.5f, 0.0f, 0.0f, 0.0f },
        .y = { 0.0f, flip, 0.0f, 0.0f },
        .z = { 0.0f, 0.0f, 1.0f, 0.0f },
        .w = { 0.5f, 0.5f, 0.0f, 1.0f },
    };
    return vm_mul(state.shadow.view_proj[i], bias);
}

void render_begin_frame(const render_frame_t* frame) {
    update_scene_target();
    update_view(frame);
    state.fade = frame->fade;
    const vec3_t sun = sun_direction(frame->hour);
    const float elevation = vm_degrees(asinf(sun.y));
    const float weather = frame->weather;
    const render_params_t* p = &state.params;
    sky_key_t sky = apply_weather(sky_at(elevation), weather);
    sky.sun = vm_mul(sky.sun, p->sun);
    // At night, the same light comes from the moon. It's dark when they are exchanged, see sky_at().
    const vec3_t light = elevation > -5.0f ? vm_normalize(vec3(sun.x, fmaxf(sun.y, 0.06f), sun.z))
                                           : vm_normalize(vec3(0.4f, 0.6f, 0.5f));
    state.sun_dir = light;
    for (int i = 0; i < SHADOW_NUM; i++) {
        update_shadow(i);
    }
    const view_t* v = &state.view;
    const float t = frame->time;
    state.vs = (vs_frame_t){
        .view_proj = v->view_proj,
        .vs_eye = v4(v->eye, t),
        .wind = { 0.83f, 0.55f, (0.8f + 1.1f * weather) * p->wind, 0.0f },
    };
    const vec3_t ground = vm_mul(sky.sun, 0.05f * fmaxf(light.y, 0.1f));
    state.fs = (fs_frame_t){
        .shadow_near = shadow_matrix(0),
        .shadow_far = shadow_matrix(1),
        .eye = v4(v->eye, t),
        .sun_dir = v4(light, 1.1f / SHADOW_SIZE),
        .sun_color = v4(sky.sun, p->exposure * frame->adaptation),
        .zenith = v4(sky.zenith, 0.9f / SHADOW_SIZE),
        .horizon = v4(sky.horizon, sky.glow),
        .bounce =
            v4(vm_add(vm_mul(sky.horizon, 0.16f), vm_mul(ground, vec3(1.0f, 0.95f, 0.7f))),
               smooth(8.0f, -2.0f, elevation)),
        .fog = { 0.000105f * (1.0f + 1.1f * weather) * p->fog, 1.0f / 420.0f, sat(sky.mist * p->mist), 190.0f },
        // the clouds start at a position where the sun shines on the start of the player
        .shadow_range = {
            1.1f * p->shadow_radius[1], 0.30f + 0.70f * weather, 11.5f + t * 0.0021f, 11.0f + t * 0.0013f,
        },
        .grade = { p->white, p->contrast, p->saturation, p->ambient },
    };
    state.sky_params = (sky_params_t){
        .cam_right = v4(vm_mul(v->right, v->tan_x), 0),
        .cam_up = v4(vm_mul(v->up, v->tan_y), 0),
        .cam_fwd = v4(v->fwd, 0),
    };
}

const view_t* render_view(void) {
    return &state.view;
}

vec3_t render_sun_dir(void) {
    return state.sun_dir;
}

bool render_is_visible(vec3_t center, float radius) {
    if (state.current_shadow >= 0) {
        const vec3_t d = vm_sub(center, state.shadow.center[state.current_shadow]);
        const float along = vm_dot(d, state.sun_dir);
        const float r = 1.42f * state.params.shadow_radius[state.current_shadow] + radius;
        return fabsf(along) < SHADOW_DEPTH + radius && vm_lengthsq(d) - along * along < r * r;
    }
    const view_t* v = &state.view;
    const vec3_t d = vm_sub(center, v->eye);
    const float z = vm_dot(d, v->fwd);
    return z > -radius
        && fabsf(vm_dot(d, v->right)) < z * v->tan_x + radius * sqrtf(1.0f + v->tan_x * v->tan_x)
        && fabsf(vm_dot(d, v->up)) < z * v->tan_y + radius * sqrtf(1.0f + v->tan_y * v->tan_y);
}

//=== passes ===================================================================
void render_begin_shadow_pass(int cascade) {
    if (cascade == 0) {
        sg_begin_pass(&state.shadow.pass);
    }
    sg_apply_viewport(cascade * SHADOW_SIZE, 0, SHADOW_SIZE, SHADOW_SIZE, true);
    state.current_shadow = cascade;
}

void render_end_shadow_pass(void) {
    if (state.current_shadow == SHADOW_NUM - 1) {
        sg_end_pass();
    }
    state.current_shadow = -1;
}

void render_begin_scene_pass(void) {
    sg_begin_pass(&(sg_pass){
        .action = {
            .colors[0] = { .load_action = SG_LOADACTION_CLEAR, .store_action = SG_STOREACTION_DONTCARE },
            .depth = { .load_action = SG_LOADACTION_CLEAR, .clear_value = 1.0f },
        },
        .attachments = {
            .colors[0] = state.scene.color_att,
            .resolves[0] = state.scene.resolve_att,
            .depth_stencil = state.scene.depth_att,
        },
        .label = "scene-pass",
    });
}

void render_sky(void) {
    sg_bindings bind = { 0 };
    render_bind(&bind);
    sg_apply_pipeline(state.sky);
    sg_apply_bindings(&bind);
    sg_apply_uniforms(UB_fs_frame, &SG_RANGE(state.fs));
    sg_apply_uniforms(UB_sky_params, &SG_RANGE(state.sky_params));
    sg_draw(0, 3, 1);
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
    sg_apply_pipeline(state.post);
    sg_apply_bindings(&(sg_bindings){
        .views[VIEW_scene] = state.scene.tex,
        .samplers[SMP_scene_smp] = state.clamp_smp,
    });
    sg_apply_uniforms(UB_post_params, &SG_RANGE(((post_params_t){
        .params = {
            1.0f / (float)state.scene.width, 1.0f / (float)state.scene.height, state.params.sharpen, state.fade,
        },
        .border = { state.params.vignette, 0.0f, 0.0f, 0.0f },
    })));
    sg_draw(0, 3, 1);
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

void render_set_materials(sg_view color, sg_view normal) {
    state.material_color = color;
    state.material_normal = normal;
}

void render_bind_materials(sg_bindings* bind) {
    bind->views[VIEW_material_color] = state.material_color;
    bind->views[VIEW_material_normal] = state.material_normal;
    bind->samplers[SMP_repeat_smp] = state.repeat_smp;
}

void render_bind(sg_bindings* bind) {
    // in the shadow pass, the shadow map can't be a texture at the same time
    if (state.current_shadow < 0) {
        bind->views[VIEW_shadow_map] = state.shadow.tex;
        bind->samplers[SMP_shadow_smp] = state.shadow.smp;
        bind->views[VIEW_sun_map] = state.sun_map;
        bind->samplers[SMP_clamp_smp] = state.clamp_smp;
        bind->views[VIEW_cloud_map] = state.cloud_map;
        bind->samplers[SMP_cloud_smp] = state.cloud_smp;
    }
    render_bind_materials(bind);
}

void render_apply_uniforms(render_stage_t stage) {
    if (stage == RENDER_SHADOW) {
        vs_frame_t vs = state.vs;
        // the shaders subtract the eye
        vs.view_proj = vm_mul(trans44(state.view.eye), state.shadow.view_proj[state.current_shadow]);
        sg_apply_uniforms(UB_vs_frame, &SG_RANGE(vs));
    } else {
        sg_apply_uniforms(UB_vs_frame, &SG_RANGE(state.vs));
        sg_apply_uniforms(UB_fs_frame, &SG_RANGE(state.fs));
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

void render_mesh(const gpu_mesh_t* mesh) {
    state.mesh_bind.vertex_buffers[0] = mesh->vbuf;
    state.mesh_bind.index_buffer = mesh->ibuf;
    sg_apply_bindings(&state.mesh_bind);
    sg_draw(0, mesh->num_indices, 1);
}
