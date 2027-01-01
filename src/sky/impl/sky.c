// LLM maintained
#include <assert.h>
#include "sky/sky.h"
#include "sky/impl/atmosphere.h"
#include "sky/impl/clouds.h"
#include "sky/impl/ephemeris.h"
#include "sky/impl/stars.h"
#include "gfx/gfx_texture.h"
#include "background.glsl.h"

#define MOON_ELEVATION (-5.0f)      // of the sun, when the light of the moon starts
#define MOON_RADIUS (0.0125f)       // radians, nearly like the sun in the shader. The real size is only a few pixels
#define SUNSHINE (1.45f)            // more than in the model, otherwise the light and dark sides look the same
#define CLOUD_SCALE (0.0006f)       // see common.glsl
#define LIGHT_STEPS (192)           // frames until the light has changed
#define BLEND_STEPS (3)             // the colors only change in every third frame
static_assert(ATMOSPHERE_STEPS < LIGHT_STEPS, "one part per frame, then the rest");

// see clouds.h
typedef struct { int size, steps; } quality_t;

static const quality_t qualities[RENDER_NUM_QUALITIES] = {
    [RENDER_QUALITY_LOW] = { 512, 80 },
    [RENDER_QUALITY_MEDIUM] = { 1024, 128 },
    [RENDER_QUALITY_HIGH] = { 1536, 160 },
};

// The light for one position of the sun, without the factors from the params
typedef struct {
    float elevation, weather, moon;
    vec3_t sun, ambient[4], air;
    float mist;
    vec3_t pixels[ATMOSPHERE_WIDTH * ATMOSPHERE_HEIGHT];
} light_t;

static struct {
    const quality_t* quality;
    sky_params_t params;
    float time;
    float cloud_way;                // how far the clouds have moved, in meters
    // The visible light changes slowly from the first to the second one, while the third one is calculated
    struct {
        light_t lights[3];
        int first;                  // the others are the next ones
        int step;
        bool valid, calculate;
        int blended;                // the step of the visible colors
        float elevation, weather, moon; // in the last frame
        light_t now;
        uint16_t pixels[ATMOSPHERE_WIDTH * ATMOSPHERE_HEIGHT][4];
        gfx_texture_t sky;
    } light;
    background_params_t background;
    stars_t stars;
    sg_pipeline pip;
} state = {
    .params = { .sun = 1.0f, .moon = 1.0f, .stars = 1.0f, .milky_way = 1.0f, .cloud_speed = 30.0f },
};

void sky_set_quality(render_quality_t quality) {
    state.quality = &qualities[quality];
}

sky_params_t* sky_params(void) {
    return &state.params;
}

void sky_init(const sky_init_t* desc) {
    sky_set_quality(desc->quality);
    state.pip = render_make_pipeline(RENDER_SCENE, &(sg_pipeline_desc){
        .shader = sg_make_shader(background_shader_desc(sg_query_backend())),
        .label = "sky-pipeline",
    });
    clouds_init();
    stars_init();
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

// Colors of a low sun. With the model alone, the evening is yellow and orange. In the mountains it's mostly calmer: the
// light is pink, and everything which is away from the sun has the grey blue of lead. 'lead': how much of it
static vec3_t twilight_color(vec3_t c, float elevation, float lead) {
    const float low = smooth(21.0f, 8.0f, elevation);
    if (c.x > c.y) {
        // close to the horizon, only deep red would be left
        const float g = fmaxf(powf(c.y / c.x, 1.0f + 0.3f * low), 0.50f * low);
        // pink has nearly as much blue as green
        const float b = fmaxf(c.z / c.x, 0.88f * g * low);
        c = vec3(c.x, c.x * g, c.x * b);
    }
    return vm_lerp(c, vm_mul(vec3(0.84f, 1.00f, 1.24f), luminance(c)), lead * low);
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

// All colors come from the model of the atmosphere
static void finish_light(light_t* l) {
    const float elevation = l->elevation, weather = l->weather, moon = l->moon;
    const atmosphere_t atm = atmosphere_result();
    // The eye adapts to the brightness, but not completely: the evening is still darker than the day.
    const float up = fmaxf(sinf(vm_radians(elevation)), 0.0f);
    const float total = luminance(atm.sky) + luminance(atm.sun) * (0.12f + 0.25f * up);
    const float eye = powf(1.9f / fmaxf(total, 1e-5f), 0.55f);
    // a calm evening, but the land in the shadow must stay visible
    const float shade = eye * mix(1.0f, 1.25f, smooth(12.0f, 0.0f, elevation));
    const float gain = eye * (1.0f - 0.45f * smooth(18.0f, 3.0f, elevation));
    const float night = smooth(-3.0f, -9.0f, elevation), grey = 0.9f * smooth(0.3f, 1.0f, weather);
    for (int y = 0; y < ATMOSPHERE_HEIGHT; y++) {
        const float v = ((float)y + 0.5f) / ATMOSPHERE_HEIGHT;
        const vec3_t dark = vm_mul(night_sky(v * v), night * mix(0.45f, 1.0f, moon));
        for (int x = 0; x < ATMOSPHERE_WIDTH; x++) {
            const int i = y * ATMOSPHERE_WIDTH + x;
            const float side = ((float)x + 0.5f) / ATMOSPHERE_WIDTH;    // 0: below and above the sun
            const float lead = 0.85f * smooth(0.08f, 0.50f, v + 0.30f * side);
            const vec3_t sky = vm_mul(twilight_color(atmosphere_pixels()[i], elevation, lead), 0.8f * gain);
            const vec3_t c = weather_color(sky, grey, mix(0.8f, 1.6f, v));
            l->pixels[i] = vm_add(c, dark);
        }
    }
    for (int i = 0; i < 4; i++) {
        const vec3_t ambient = twilight_color(atm.ambient[i], elevation, 0.8f);
        l->ambient[i] = weather_color(vm_mul(ambient, shade), grey, 1.35f);
    }
    // the eye gets used to the night, but without the moon there are only dark shapes
    const float dim = night * mix(0.62f, 1.0f, moon);
    l->ambient[0] = vm_add(l->ambient[0], vm_mul(night_sky(0.3f), 2.9f * dim));
    l->ambient[2] = vm_add(l->ambient[2], vm_mul(night_sky(0.3f), 1.9f * dim));
    const vec3_t air = weather_color(vm_mul(twilight_color(atm.sky, elevation, 0.8f), gain), grey, 1.2f);
    l->air = vm_add(vm_mul(air, 0.8f), vm_mul(night_sky(0.1f), night * mix(0.45f, 1.0f, moon)));
    // the moon, it's dark when the sun and the moon are exchanged
    const float rise = smooth(MOON_ELEVATION, MOON_ELEVATION - 4.0f, elevation);
    const vec3_t moonlight = vm_mul(vec3(0.32f, 0.40f, 0.61f), rise * moon);
    l->sun = vm_add(vm_mul(twilight_color(atm.sun, elevation, 0.0f), gain * (1.0f - 0.42f * weather)), moonlight);
    // mist in the valleys in the morning and in the evening
    const float cold = smooth(26.0f, 4.0f, elevation) * mix(1.0f, 0.65f, smooth(-4.0f, -12.0f, elevation));
    l->mist = fmaxf(0.78f * cold, 0.42f * weather);
}

static light_t* light_at(int i) {
    return &state.light.lights[(state.light.first + i) % 3];
}

static void begin_light(light_t* l, vec3_t sun, float elevation, float weather, float moon) {
    l->elevation = elevation;
    l->weather = weather;
    l->moon = moon;
    atmosphere_begin(sun, 1.0f + weather);
}

// 't': from the first to the second one
static void blend_light(float t) {
    const light_t *a = light_at(0), *b = light_at(1);
    light_t* now = &state.light.now;
    now->sun = vm_lerp(a->sun, b->sun, t);
    now->air = vm_lerp(a->air, b->air, t);
    now->mist = mix(a->mist, b->mist, t);
    for (int i = 0; i < 4; i++) {
        now->ambient[i] = vm_lerp(a->ambient[i], b->ambient[i], t);
    }
    for (int i = 0; i < ATMOSPHERE_WIDTH * ATMOSPHERE_HEIGHT; i++) {
        const vec3_t c = vm_lerp(a->pixels[i], b->pixels[i], t);
        state.light.pixels[i][0] = to_half(c.x);
        state.light.pixels[i][1] = to_half(c.y);
        state.light.pixels[i][2] = to_half(c.z);
    }
}

static void write_sky_map(void) {
    if (!state.light.sky.img.id) {
        state.light.sky = gfx_texture_create(&(gfx_texture_desc_t){
            .width = ATMOSPHERE_WIDTH,
            .height = ATMOSPHERE_HEIGHT,
            .format = GFX_FORMAT_RGBA16F,
            .write_transient = true,
            .label = "sky-map",
        });
    }
    // must be written in each frame
    sg_write_image_transient(&(sg_write_image_desc){
        .src.data = SG_RANGE(state.light.pixels),
        .dst.image = state.light.sky.img,
    });
}

// 'sun' is the real direction, also at night. 'moon' is the strength of its light.
static void update_light(vec3_t sun, float weather, float moon) {
    const float elevation = vm_degrees(asinf(sun.y));
    const bool jump = !state.light.valid || fabsf(state.light.elevation - elevation) > 1.0f
        || fabsf(state.light.weather - weather) > 0.05f || fabsf(state.light.moon - moon) > 0.05f;
    state.light.elevation = elevation;
    state.light.weather = weather;
    state.light.moon = moon;
    if (jump) {
        begin_light(light_at(1), sun, elevation, weather, moon);
        for (int i = 0; i < ATMOSPHERE_STEPS; i++) {
            atmosphere_step(i);
        }
        finish_light(light_at(1));
        state.light.valid = true;
        state.light.calculate = false;
        state.light.step = LIGHT_STEPS;
    }
    if (state.light.step == LIGHT_STEPS) {
        if (state.light.calculate) {
            state.light.first = (state.light.first + 1) % 3;
            state.light.step = 0;
        }
        const light_t* last = light_at(1);
        const bool changed = fabsf(last->elevation - elevation) > 0.01f || fabsf(last->weather - weather) > 0.002f
            || fabsf(last->moon - moon) > 0.002f;
        if (changed) {
            if (!state.light.calculate) {
                // the visible one stays until the new one is finished
                *light_at(0) = *last;
                state.light.step = 0;
            }
            begin_light(light_at(2), sun, elevation, weather, moon);
        }
        state.light.calculate = changed;
    }
    if (state.light.step < LIGHT_STEPS) {
        if (state.light.calculate && state.light.step < ATMOSPHERE_STEPS) {
            atmosphere_step(state.light.step);
        } else if (state.light.calculate && state.light.step == ATMOSPHERE_STEPS) {
            finish_light(light_at(2));
        }
        state.light.step++;
    }
    const int step = state.light.step;
    if (jump || (step % BLEND_STEPS == 0 && step != state.light.blended)) {
        blend_light((float)step / LIGHT_STEPS);
        state.light.blended = step;
    }
    write_sky_map();
}

//=== fog ======================================================================
static fog_t make_fog(float amount, float eye) {
    const float soft = 22.0f, top = 60.0f + 640.0f * amount * amount;
    return (fog_t){
        .density = 0.020f * powf(amount, 1.5f),
        .top = top,
        .soft = soft,
        .above = soft * log1pf(expf(fminf((top - eye) / soft, 60.0f))),
    };
}

// In the fog, light comes from all directions and has less color.
static void add_fog(render_light_t* light, const fog_t* fog) {
    light->fog = *fog;
    const float grey = 0.8f * (1.0f - expf(-0.6f * fog->density * fog->above));
    for (int i = 0; i < COUNTOF(light->ambient); i++) {
        light->ambient[i] = weather_color(light->ambient[i], grey, 1.5f);
    }
    light->air = weather_color(light->air, grey, 1.35f);
}

//=== night ====================================================================
// The light of the moon, 1: full moon, high in the sky. Half of the moon is much less than half of the light, but the
// eye doesn't see such a large difference.
static float moon_strength(const ephemeris_t* sky) {
    const float up = vm_degrees(asinf(sky->moon.y));
    return powf(sky->moon_lit, 0.8f) * smooth(-1.0f, 14.0f, up) * state.params.moon;
}

// how much of the stars and the Milky Way is visible
static void set_night(const ephemeris_t* sky, float elevation, float moon) {
    // from the equator of 1450 to galactic coordinates, see tools/sky.py
    static const vec3_t galaxy[3] = {
        { -0.1869554f, -0.8585885f, -0.4773610f },
        { 0.4751077f, -0.5043441f, 0.7210477f },
        { -0.8598374f, -0.0919941f, 0.5022118f },
    };
    const mat33_t to_world = { .x = sky->equator[0], .y = sky->equator[1], .z = sky->equator[2] };
    for (int i = 0; i < COUNTOF(galaxy); i++) {
        state.background.galaxy[i] = v4(vm_mul(galaxy[i], to_world), 0.0f);
    }
    // the Milky Way only appears when it's really dark
    const float dark = smooth(-10.0f, -17.0f, elevation) * (1.0f - 0.9f * sqrtf(sat(moon)));
    state.background.galaxy[0].w = 0.12f * dark * state.params.milky_way;
    // In the evening, the planets and the brightest stars come first, and one hour later there are thousands.
    const float dusk = sat((-1.5f - elevation) / 14.5f);
    state.stars = (stars_t){
        .sky = *sky,
        .brightness = state.params.stars,
        .limit = elevation > -1.5f ? STARS_NONE - 1.0f : mix(STARS_NONE, STARS_ALL, powf(dusk, 0.6f)) - 1.6f * moon,
        .moon_radius = MOON_RADIUS,
        .time = state.time,
    };
}

//=== clouds ===================================================================
// How far the eye has moved relative to the clouds, since the picture was made. 'now' are the clouds of this frame.
static vec4_t cloud_offset(const clouds_t* c, const clouds_t* now, float w) {
    const vec3_t d = vm_sub(now->eye, c->eye);
    const vec2_t moved = vm_mul(vm_sub(now->movement, c->movement), 1.0f / CLOUD_SCALE);
    return vec4(d.x + moved.x, d.y, d.z + moved.y, w);
}

static void update_clouds(const sky_frame_t* frame, render_light_t* light) {
    const float way = state.cloud_way * CLOUD_SCALE;
    const clouds_t now = {
        .eye = frame->eye,
        .sun = light->dir,
        .cover = 0.18f + 0.82f * frame->weather,
        // starts at a position where the sun shines on the start of the player
        .movement = vec2(8.0f - WIND_X * way, 5.0f - WIND_Y * way),
        .change = 0.12f * state.cloud_way,
    };
    const clouds_state_t c = clouds_draw(&now, state.quality->size, state.quality->steps, frame->all);
    light->cloud_cover = now.cover;
    light->cloud_movement = now.movement;
    light->cloud_map = clouds_map();
    light->cloud_a = cloud_offset(&c.a, &now, c.mix);
    light->cloud_b = cloud_offset(&c.b, &now, 0.0f);
}

//=== frame ====================================================================
render_light_t sky_update(const sky_frame_t* frame) {
    state.cloud_way += (frame->time - state.time) * state.params.cloud_speed;
    state.time = frame->time;
    const ephemeris_t sky = ephemeris_get(frame->day, frame->hour);
    const vec3_t sun = sky.sun;
    const float elevation = vm_degrees(asinf(sun.y));
    const float moon = moon_strength(&sky);
    update_light(sun, frame->weather, moon);
    set_night(&sky, elevation, moon);
    // at night, the same light comes from the moon
    const bool is_day = elevation > MOON_ELEVATION;
    const vec3_t from = is_day ? sun : sky.moon;
    state.background.sun = v4(sun, is_day ? 1.0f : 0.0f);
    state.background.moon = v4(sky.moon, sinf(MOON_RADIUS));
    // in daylight, it's a pale spot in front of a bright sky
    const float moon_light = mix(0.55f, 0.95f, smooth(2.0f, -8.0f, elevation)) * state.params.moon;
    state.background.moon_north = v4(sky.moon_north, moon_light);
    const light_t* now = &state.light.now;
    render_light_t light = {
        .dir = vm_normalize(vec3(from.x, fmaxf(from.y, 0.06f), from.z)),
        .color = vm_mul(now->sun, SUNSHINE * state.params.sun),
        .ambient = { now->ambient[0], now->ambient[1], now->ambient[2], now->ambient[3] },
        .air = now->air,
        .dusk = smooth(8.0f, -2.0f, elevation),
        .glow = 1.0f - 0.78f * smooth(16.0f, 4.0f, elevation) * smooth(-9.0f, -4.0f, elevation),
        .mist = now->mist,
        .sky_axis = vm_normalize(vec2(sun.x, sun.z)),
        .sky_map = state.light.sky.view,
    };
    const fog_t fog = make_fog(frame->fog, frame->eye.y);
    add_fog(&light, &fog);
    update_clouds(frame, &light);
    return light;
}

void sky_bind_clouds(sg_bindings* bind) {
    bind->views[VIEW_cloud_dome_a] = clouds_picture(0);
    bind->views[VIEW_cloud_dome_b] = clouds_picture(1);
}

void sky_draw(void) {
    const view_t* v = render_view();
    state.background.cam_right = v4(vm_mul(v->right, v->tan_x), 0.0f);
    state.background.cam_up = v4(vm_mul(v->up, v->tan_y), 0.0f);
    state.background.cam_fwd = v4(v->fwd, 0.0f);
    sg_bindings bind = { 0 };
    render_bind(&bind);
    sky_bind_clouds(&bind);
    sg_apply_pipeline(state.pip);
    sg_apply_bindings(&bind);
    render_apply_fs_uniforms();
    sg_apply_uniforms(UB_background_params, &SG_RANGE(state.background));
    sg_draw(0, 3, 1);
    stars_draw(&state.stars, &bind);
}
