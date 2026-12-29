// LLM maintained
#include "sokol_app.h"
#include "sokol_gfx.h"
#include "sokol_glue.h"
#include "render/impl/air.h"
#include "render/impl/atmosphere.h"
#include "render/impl/clouds.h"
#include "render/impl/ephemeris.h"
#include "render/impl/post.h"
#include "render/render.h"
#include "render/gfx_texture.h"
#include "render/impl/stars.h"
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
#define MOON_ELEVATION (-5.0f)      // of the sun, when the light of the moon starts
#define MOON_RADIUS (0.0125f)       // radians, nearly like the sun in fs_sky. The real size is only a few pixels
#define CLOUD_SCALE (0.0006f)       // see common.glsl
#define SCENE_FORMAT (SG_PIXELFORMAT_RGB10A2)     // see hdr_encode() in common.glsl

// for slow and fast devices
typedef struct {
    float max_pixels;               // the scene is drawn with a lower resolution on large displays
    int cloud_size, cloud_steps;    // see clouds.h
    int air_width, air_height, air_slices;
} quality_t;

static const quality_t qualities[] = {
    { 1.0e6f, 512, 80, 64, 36, 16 },
    { 1.5e6f, 1024, 128, 96, 54, 24 },
    { 1.9e6f, 1536, 160, 128, 72, 32 },
};

static struct {
    view_t view;
    vec3_t sun_dir;
    float eye_ground;               // height of the terrain below the eye
    float fade;
    float cloud_way;                // how far the clouds have moved, in meters
    const quality_t* quality;
    render_params_t params;
    vs_frame_t vs;
    fs_frame_t fs;
    sky_params_t sky_params;
    stars_t stars;
    struct {
        bool valid;
        float elevation, weather, moon;
        sg_image img;
        sg_view tex;
        // the colors of the light, without the factors from the params
        vec3_t sun, ambient[4], air;
        float mist;
    } light;
    struct {
        sg_pass pass, wide_pass;
        sg_view tex, wide_tex;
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
        sg_view tex;
        mat44_t view_proj;
    } ground;
    struct {
        sg_pass pass;
        sg_view color, depth;
        sg_sampler smp;
        mat44_t view_proj;
        vec3_t center;
        bool valid;
    } soil;
    struct {
        int width, height;
        sg_image color, resolve, depth;
        sg_view color_att, resolve_att, depth_att, tex;
    } scene;
    int current_shadow;             // -1 in the scene pass
    bool in_ground_pass, in_soil_pass;
    sg_view sun_map;
    gfx_texture_t material_color, material_normal;
    sg_sampler clamp_smp, repeat_smp, cloud_smp;
    sg_pipeline sky, mesh, mesh_shadow;
    sg_bindings mesh_bind;
} state = {
    .quality = &qualities[COUNTOF(qualities) - 1],
    .params = {
        .scale = 1.0f,
        .shadow_radius = { 26.0f, 150.0f, 1000.0f },
        .sun = 1.0f, .moon = 1.0f, .stars = 1.0f, .milky_way = 1.0f, .ambient = 1.45f,
        .fog = 1.0f, .mist = 1.0f, .wind = 1.0f, .cloud_speed = 30.0f,
        .exposure = 0.60f,
        .white = 1.05f, .contrast = 0.42f, .saturation = 1.22f, .tint = 1.0f,
        .sharpen = 0.35f, .vignette = 0.30f, .bloom = 0.10f,
    },
};

static vec4_t v4(vec3_t v, float w) {
    return (vec4_t){ v.x, v.y, v.z, w };
}

//=== setup ====================================================================
void render_set_quality(int quality) {
    state.quality = &qualities[clampi(quality, 0, COUNTOF(qualities) - 1)];
}

render_params_t* render_params(void) {
    return &state.params;
}

static sg_pass make_shadow_pass(int width, sg_view* tex) {
    const sg_image img = sg_make_image(&(sg_image_desc){
        .usage.depth_stencil_attachment = true,
        .width = width,
        .height = SHADOW_SIZE,
        .pixel_format = SG_PIXELFORMAT_DEPTH,
        .sample_count = 1,
        .label = "shadow-map",
    });
    *tex = sg_make_view(&(sg_view_desc){ .texture.image = img, .label = "shadow-texture" });
    return (sg_pass){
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
}

void render_init(void) {
    state.current_shadow = -1;
    state.shadow.pass = make_shadow_pass(SHADOW_ATLAS * SHADOW_SIZE, &state.shadow.tex);
    state.shadow.wide_pass = make_shadow_pass(SHADOW_SIZE, &state.shadow.wide_tex);
    const sg_image ground = sg_make_image(&(sg_image_desc){
        .usage.color_attachment = true,
        .width = GROUND_SIZE,
        .height = GROUND_SIZE,
        .pixel_format = SG_PIXELFORMAT_R8,
        .sample_count = 1,
        .label = "ground-map",
    });
    state.ground.tex = sg_make_view(&(sg_view_desc){ .texture.image = ground, .label = "ground-texture" });
    state.ground.pass = (sg_pass){
        .action.colors[0] = { .load_action = SG_LOADACTION_CLEAR, .clear_value = { 1.0f, 1.0f, 1.0f, 1.0f } },
        .attachments.colors[0] = sg_make_view(&(sg_view_desc){
            .color_attachment.image = ground,
            .label = "ground-attachment",
        }),
        .label = "ground-pass",
    };
    const sg_image soil = sg_make_image(&(sg_image_desc){
        .usage.color_attachment = true,
        .width = SOIL_SIZE,
        .height = SOIL_SIZE,
        .pixel_format = SG_PIXELFORMAT_RGBA8,
        .sample_count = 1,
        .label = "soil-color",
    });
    const sg_image soil_depth = sg_make_image(&(sg_image_desc){
        .usage.depth_stencil_attachment = true,
        .width = SOIL_SIZE,
        .height = SOIL_SIZE,
        .pixel_format = SG_PIXELFORMAT_DEPTH,
        .sample_count = 1,
        .label = "soil-depth",
    });
    state.soil.color = sg_make_view(&(sg_view_desc){ .texture.image = soil, .label = "soil-color-texture" });
    state.soil.depth = sg_make_view(&(sg_view_desc){ .texture.image = soil_depth, .label = "soil-depth-texture" });
    state.soil.smp = sg_make_sampler(&(sg_sampler_desc){ .label = "soil-sampler" });
    state.soil.pass = (sg_pass){
        .action = {
            .colors[0].load_action = SG_LOADACTION_CLEAR,
            .depth = {
                .load_action = SG_LOADACTION_CLEAR, .store_action = SG_STOREACTION_STORE, .clear_value = 1.0f,
            },
        },
        .attachments = {
            .colors[0] = sg_make_view(&(sg_view_desc){
                .color_attachment.image = soil, .label = "soil-color-attachment",
            }),
            .depth_stencil = sg_make_view(&(sg_view_desc){
                .depth_stencil_attachment.image = soil_depth, .label = "soil-depth-attachment",
            }),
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
    state.sky = render_make_pipeline(RENDER_SCENE, &(sg_pipeline_desc){
        .shader = sg_make_shader(sky_shader_desc(sg_query_backend())),
        .label = "sky-pipeline",
    });
    sg_pipeline_desc mesh = {
        .shader = sg_make_shader(mesh_shader_desc(sg_query_backend())),
        .index_type = SG_INDEXTYPE_UINT32,
        .cull_mode = SG_CULLMODE_BACK,
        .label = "mesh-pipeline",
    };
    gfx_mesh_init_layout(&mesh.layout, ATTR_mesh_pos, ATTR_mesh_normal, ATTR_mesh_texcoord, ATTR_mesh_color0);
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
    clouds_init();
    post_init();
    air_init();
    stars_init();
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
    const float scale = state.params.scale * fminf(1.0f, sqrtf(state.quality->max_pixels / (w * h)));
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
        .pixel_format = SCENE_FORMAT,
        .sample_count = SCENE_SAMPLES,
        .label = "scene-color",
    });
    state.scene.resolve = sg_make_image(&(sg_image_desc){
        .usage.resolve_attachment = true,
        .width = width,
        .height = height,
        .pixel_format = SCENE_FORMAT,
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
    post_resize(width, height);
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

//=== light ====================================================================
static float luminance(vec3_t c) {
    return vm_dot(c, vec3(0.25f, 0.65f, 0.10f));
}

// Under heavy clouds, the light has less color.
static vec3_t weather_color(vec3_t c, float grey, float bright) {
    const vec3_t cloudy = vm_mul(vec3(0.96f, 1.01f, 1.08f), luminance(c) * bright);
    return vm_lerp(c, cloudy, grey);
}

// Colors of a sunset: there's always some dust in the air, which makes the light redder. But close to the horizon, only
// deep red would be left.
static vec3_t sunset_color(vec3_t c, float elevation) {
    if (c.x <= c.y) {
        return c;
    }
    const float k = 1.0f + 0.65f * smooth(16.0f, 7.0f, elevation) * smooth(0.0f, 3.0f, elevation);
    const float low = smooth(6.0f, 2.0f, elevation);
    const float g = fmaxf(powf(c.y / c.x, k), 0.30f * low);
    // not less blue, this would be yellow
    const float b = fmaxf(c.z / c.x, 0.48f * g * smooth(16.0f, 7.0f, elevation));
    return vec3(c.x, c.x * g, c.x * b);
}

static uint16_t to_half(float f) {
    union { float f; uint32_t u; } v = { vm_clamp(f, 0.0f, 60000.0f) };
    const int e = (int)(v.u >> 23) - 112;
    return e <= 0 ? 0 : (uint16_t)((e << 10) | ((v.u >> 13) & 0x3FF));
}

// In a clear night there's a bit of blue light everywhere.
static vec3_t night_sky(float up) {
    return vm_lerp(vec3(0.030f, 0.042f, 0.080f), vec3(0.012f, 0.019f, 0.048f), 1.0f - expf(-4.2f * up));
}

static void make_sky_map(const vec3_t* pixels) {
    static uint16_t half[ATMOSPHERE_WIDTH * ATMOSPHERE_HEIGHT][4];
    for (int i = 0; i < ATMOSPHERE_WIDTH * ATMOSPHERE_HEIGHT; i++) {
        half[i][0] = to_half(pixels[i].x);
        half[i][1] = to_half(pixels[i].y);
        half[i][2] = to_half(pixels[i].z);
    }
    if (state.light.img.id != SG_INVALID_ID) {
        sg_destroy_view(state.light.tex);
        sg_destroy_image(state.light.img);
    }
    state.light.img = sg_make_image(&(sg_image_desc){
        .width = ATMOSPHERE_WIDTH,
        .height = ATMOSPHERE_HEIGHT,
        .pixel_format = SG_PIXELFORMAT_RGBA16F,
        .data = SG_RANGE(half),
        .label = "sky-map",
    });
    state.light.tex = sg_make_view(&(sg_view_desc){ .texture.image = state.light.img, .label = "sky-map" });
}

// All colors come from the model of the atmosphere, 'sun' is the real direction, also at night.
// 'moon' is the strength of its light.
static void update_light(vec3_t sun, float weather, float moon) {
    const float elevation = vm_degrees(asinf(sun.y));
    if (state.light.valid && fabsf(state.light.elevation - elevation) < 0.05f
        && fabsf(state.light.weather - weather) < 0.004f && fabsf(state.light.moon - moon) < 0.004f) {
        return;
    }
    state.light.valid = true;
    state.light.elevation = elevation;
    state.light.weather = weather;
    state.light.moon = moon;
    const atmosphere_t atm = atmosphere_update(sun, 1.0f + weather);
    // The eye adapts to the brightness, but not completely: the evening is still darker than the day.
    const float total = luminance(atm.sky) + luminance(atm.sun) * (0.12f + 0.25f * fmaxf(sun.y, 0.0f));
    const float gain = powf(1.9f / fmaxf(total, 1e-5f), 0.55f);
    const float night = smooth(-3.0f, -9.0f, elevation), grey = 0.9f * smooth(0.3f, 1.0f, weather);
    static vec3_t pixels[ATMOSPHERE_WIDTH * ATMOSPHERE_HEIGHT];
    for (int y = 0; y < ATMOSPHERE_HEIGHT; y++) {
        const float v = ((float)y + 0.5f) / ATMOSPHERE_HEIGHT;
        const vec3_t dark = vm_mul(night_sky(v * v), night * mix(0.45f, 1.0f, moon));
        for (int x = 0; x < ATMOSPHERE_WIDTH; x++) {
            const int i = y * ATMOSPHERE_WIDTH + x;
            const vec3_t sky = vm_mul(sunset_color(atmosphere_pixels()[i], elevation), 0.8f * gain);
            const vec3_t c = weather_color(sky, grey, mix(0.8f, 1.6f, v));
            pixels[i] = vm_add(c, dark);
        }
    }
    make_sky_map(pixels);
    for (int i = 0; i < 4; i++) {
        state.light.ambient[i] = weather_color(vm_mul(atm.ambient[i], gain), grey, 1.35f);
    }
    // the eye gets used to the night, but without the moon there are only dark shapes
    const float dim = night * mix(0.62f, 1.0f, moon);
    state.light.ambient[0] = vm_add(state.light.ambient[0], vm_mul(night_sky(0.3f), 1.7f * dim));
    state.light.ambient[2] = vm_add(state.light.ambient[2], vm_mul(night_sky(0.3f), 1.1f * dim));
    const vec3_t air = weather_color(vm_mul(atm.sky, gain), grey, 1.2f);
    state.light.air = vm_add(vm_mul(air, 0.8f), vm_mul(night_sky(0.1f), night * mix(0.45f, 1.0f, moon)));
    // the moon, it's dark when the sun and the moon are exchanged
    const float rise = smooth(MOON_ELEVATION, MOON_ELEVATION - 4.0f, elevation);
    const vec3_t moonlight = vm_mul(vec3(0.46f, 0.58f, 0.88f), rise * moon);
    state.light.sun = vm_add(vm_mul(sunset_color(atm.sun, elevation), gain * (1.0f - 0.42f * weather)), moonlight);
    // mist in the valleys in the morning and in the evening
    const float low = smooth(26.0f, 4.0f, elevation) * mix(1.0f, 0.65f, smooth(-4.0f, -12.0f, elevation));
    state.light.mist = fmaxf(0.78f * low, 0.42f * weather);
}

// in the direction of the light, from the center to both sides
static float shadow_depth(int i) {
    return i == SHADOW_WIDE ? 1.5f * state.params.shadow_radius[i] : 260.0f;
}

static void set_shadow(int i, vec3_t center, float height) {
    const float r = state.params.shadow_radius[i], depth = shadow_depth(i);
    // a fixed distance from the origin, otherwise the shadows would move with the camera
    const mat44_t look = mat44_look_at_rh(vec3(0, 0, 0), vm_mul(state.sun_dir, -1.0f), vec3(0, 1, 0));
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

static bool origin_bottom_left(void) {
    const sg_backend backend = sg_query_backend();
    return backend == SG_BACKEND_GLCORE || backend == SG_BACKEND_GLES3;
}

// from above, x and z are the texture coordinates
static mat44_t ground_matrix(vec3_t center, float r) {
    const float flip = origin_bottom_left() ? 1.0f : -1.0f;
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
    const vec3_t eye = state.view.eye, center = state.shadow.center[SHADOW_WIDE], sun = state.sun_dir;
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
    const float flip = origin_bottom_left() ? 0.5f : -0.5f;
    const mat44_t bias = {
        .x = { 0.5f, 0.0f, 0.0f, 0.0f },
        .y = { 0.0f, flip, 0.0f, 0.0f },
        .z = { 0.0f, 0.0f, 1.0f, 0.0f },
        .w = { 0.5f, 0.5f, 0.0f, 1.0f },
    };
    return vm_mul(state.shadow.view_proj[i], bias);
}

// The light of the moon, 1: full moon, high in the sky. Half of the moon is much less than half of the light, but the
// eye doesn't see such a large difference.
static float moon_strength(const ephemeris_t* sky) {
    const float up = vm_degrees(asinf(sky->moon.y));
    return powf(sky->moon_lit, 0.8f) * smooth(-1.0f, 14.0f, up) * state.params.moon;
}

// how much of the stars and the Milky Way is visible
static void set_night(const render_frame_t* frame, const ephemeris_t* sky, float elevation, float moon) {
    // from the equator of 1450 to galactic coordinates, see tools/sky.py
    static const vec3_t galaxy[3] = {
        { -0.1869554f, -0.8585885f, -0.4773610f },
        { 0.4751077f, -0.5043441f, 0.7210477f },
        { -0.8598374f, -0.0919941f, 0.5022118f },
    };
    const mat33_t to_world = { .x = sky->equator[0], .y = sky->equator[1], .z = sky->equator[2] };
    for (int i = 0; i < COUNTOF(galaxy); i++) {
        state.sky_params.galaxy[i] = v4(vm_mul(galaxy[i], to_world), 0.0f);
    }
    // the Milky Way only appears when it's really dark
    const float dark = smooth(-10.0f, -17.0f, elevation) * (1.0f - 0.9f * sqrtf(sat(moon)));
    state.sky_params.galaxy[0].w = 0.12f * dark * state.params.milky_way;
    // In the evening, the planets and the brightest stars come first, and one hour later there are thousands.
    const float dusk = sat((-1.5f - elevation) / 14.5f);
    state.stars = (stars_t){
        .sky = *sky,
        .brightness = state.params.stars,
        .limit = elevation > -1.5f ? STARS_NONE - 1.0f : mix(STARS_NONE, STARS_ALL, powf(dusk, 0.6f)) - 1.6f * moon,
        .moon_radius = MOON_RADIUS,
        .width = state.scene.width,
        .height = state.scene.height,
        .yaw = frame->yaw,
        .time = frame->time,
    };
}

void render_begin_frame(const render_frame_t* frame) {
    update_scene_target();
    update_view(frame);
    state.fade = frame->fade;
    state.eye_ground = frame->ground;
    const ephemeris_t sky = ephemeris_get(frame->day, frame->hour);
    const vec3_t sun = sky.sun;
    const float elevation = vm_degrees(asinf(sun.y));
    const float weather = frame->weather;
    const render_params_t* p = &state.params;
    const float moon = moon_strength(&sky);
    update_light(sun, weather, moon);
    // at night, the same light comes from the moon
    const bool is_day = elevation > MOON_ELEVATION;
    const vec3_t from = is_day ? sun : sky.moon;
    const vec3_t light = vm_normalize(vec3(from.x, fmaxf(from.y, 0.06f), from.z));
    state.sun_dir = light;
    for (int i = 0; i < SHADOW_ATLAS; i++) {
        update_shadow(i);
    }
    update_wide_shadow();
    const view_t* v = &state.view;
    const quality_t* q = state.quality;
    const float t = frame->time;
    state.cloud_way += (t - state.vs.vs_eye.w) * p->cloud_speed;
    const float way = state.cloud_way * CLOUD_SCALE;
    const vec2_t wind = vec2(0.83f, 0.55f);
    state.vs = (vs_frame_t){
        .view_proj = v->view_proj,
        .vs_eye = v4(v->eye, t),
        .wind = { wind.x, wind.y, (0.8f + 1.1f * weather) * p->wind, 0.0f },
    };
    const vec2_t axis = vm_normalize(vec2(sun.x, sun.z));
    const vec3_t* ambient = state.light.ambient;
    state.fs = (fs_frame_t){
        .shadow_near = shadow_matrix(0),
        .shadow_far = shadow_matrix(1),
        .shadow_wide = shadow_matrix(SHADOW_WIDE),
        .wide_center = v4(state.shadow.center[SHADOW_WIDE], state.shadow.wide_radius),
        .eye = v4(v->eye, t),
        .sun_dir = v4(light, 1.1f / SHADOW_SIZE),
        .sun_color = v4(vm_mul(state.light.sun, p->sun), p->exposure * frame->adaptation),
        .ambient = v4(ambient[0], smooth(8.0f, -2.0f, elevation)),
        .ambient_x = v4(ambient[1], 0.9f / SHADOW_SIZE),
        .ambient_y = v4(ambient[2], p->ambient),
        .ambient_z = v4(ambient[3], 0.0f),
        .sky_axis = { axis.x, axis.y, 0.0f, 0.0f },
        .air = v4(state.light.air, 0.0f),
        .air_grid = { (float)q->air_width, (float)q->air_height, (float)q->air_slices, (float)q->air_slices / 8.0f },
        .screen = { 1.0f / (float)state.scene.width, 1.0f / (float)state.scene.height, 0.0f, 0.0f },
        .fog = {
            0.000105f * (1.0f + 1.1f * weather) * p->fog, 1.0f / 420.0f, sat(state.light.mist * p->mist), 190.0f,
        },
        // the clouds start at a position where the sun shines on the start of the player
        .shadow_range = {
            1.1f * p->shadow_radius[1], 0.18f + 0.82f * weather, 8.0f - wind.x * way, 5.0f - wind.y * way,
        },
    };
    state.fs.soil_area = v4(state.soil.center, SOIL_RADIUS);
    state.fs.soil_area.y += SOIL_RANGE;
    state.sky_params = (sky_params_t){
        .cam_right = v4(vm_mul(v->right, v->tan_x), 0),
        .cam_up = v4(vm_mul(v->up, v->tan_y), 0),
        .cam_fwd = v4(v->fwd, 0),
        .sun = v4(sun, is_day ? 1.0f : 0.0f),
        .moon = v4(sky.moon, sinf(MOON_RADIUS)),
        // in daylight, it's a pale spot in front of a bright sky
        .moon_north = v4(sky.moon_north, mix(0.55f, 0.95f, smooth(2.0f, -8.0f, elevation)) * p->moon),
    };
    set_night(frame, &sky, elevation, moon);
}

const view_t* render_view(void) {
    return &state.view;
}

vec3_t render_sun_dir(void) {
    return state.sun_dir;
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
        const float along = vm_dot(d, state.sun_dir);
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

// How far the eye has moved relative to the clouds, since the picture was made.
static vec3_t cloud_offset(const clouds_t* c) {
    const vec4_t now = state.fs.shadow_range;
    const vec3_t d = vm_sub(state.view.eye, c->eye);
    return vec3(d.x + (now.z - c->movement.x) / CLOUD_SCALE, d.y, d.z + (now.w - c->movement.y) / CLOUD_SCALE);
}

void render_begin_scene_pass(void) {
    const quality_t* q = state.quality;
    const vec4_t range = state.fs.shadow_range;
    const clouds_state_t c = clouds_draw(&(clouds_t){
        .eye = state.view.eye, .sun = state.sun_dir, .cover = range.y, .movement = vec2(range.z, range.w),
        .change = 0.12f * state.cloud_way,
    }, q->cloud_size, q->cloud_steps, state.fade > 0.9f);
    state.fs.cloud_a = v4(cloud_offset(&c.a), c.mix);
    state.fs.cloud_b = v4(cloud_offset(&c.b), 0.0f);
    air_draw(q->air_width, q->air_height, q->air_slices);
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

void render_bind_clouds(sg_bindings* bind) {
    bind->views[VIEW_cloud_dome_a] = clouds_picture(0);
    bind->views[VIEW_cloud_dome_b] = clouds_picture(1);
}

void render_sky(void) {
    sg_bindings bind = { 0 };
    render_bind(&bind);
    render_bind_clouds(&bind);
    sg_apply_pipeline(state.sky);
    sg_apply_bindings(&bind);
    sg_apply_uniforms(UB_fs_frame, &SG_RANGE(state.fs));
    sg_apply_uniforms(UB_sky_params, &SG_RANGE(state.sky_params));
    sg_draw(0, 3, 1);
    stars_draw(&state.stars, &bind);
}

void render_begin_display_pass(const sg_pass* offscreen) {
    sg_end_pass();
    post_draw_bloom(state.scene.tex);
    if (offscreen) {
        sg_begin_pass(offscreen);
    } else {
        sg_begin_pass(&(sg_pass){
            .action.colors[0].load_action = SG_LOADACTION_DONTCARE,
            .swapchain = sglue_swapchain(),
            .label = "display-pass",
        });
    }
    post_draw(state.scene.tex, state.fade);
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
    state.material_color = gfx_texture_create(color, "material-colors");
    state.material_normal = gfx_texture_create(normal, "material-normals");
}

void render_bind_materials(sg_bindings* bind) {
    bind->views[VIEW_material_color] = state.material_color.view;
    bind->views[VIEW_material_normal] = state.material_normal.view;
    bind->samplers[SMP_repeat_smp] = state.repeat_smp;
}

void render_bind(sg_bindings* bind) {
    // in the shadow pass, the shadow map can't be a texture at the same time
    if (state.current_shadow < 0) {
        bind->views[VIEW_shadow_map] = state.shadow.tex;
        bind->views[VIEW_shadow_wide_map] = state.shadow.wide_tex;
        bind->samplers[SMP_shadow_smp] = state.shadow.smp;
        bind->views[VIEW_sun_map] = state.sun_map;
        bind->samplers[SMP_clamp_smp] = state.clamp_smp;
        bind->views[VIEW_cloud_map] = clouds_map();
        bind->samplers[SMP_cloud_smp] = state.cloud_smp;
        bind->views[VIEW_sky_map] = state.light.tex;
        bind->views[VIEW_air_map] = air_texture();
        if (!state.in_soil_pass) {
            bind->views[VIEW_soil_color] = state.soil.color;
            bind->views[VIEW_soil_depth] = state.soil.depth;
            bind->samplers[SMP_soil_smp] = state.soil.smp;
        }
    }
    render_bind_materials(bind);
}

sg_view render_ground_map(void) {
    return state.ground.tex;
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

void render_mesh(const gfx_mesh_t* mesh) {
    state.mesh_bind.vertex_buffers[0] = mesh->vbuf;
    state.mesh_bind.index_buffer = mesh->ibuf;
    sg_apply_bindings(&state.mesh_bind);
    sg_draw(0, mesh->num_indices, 1);
}
