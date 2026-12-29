// LLM maintained
#include <stdlib.h>
#include "render/internal/clouds.h"
#include "clouds.glsl.h"

#define MAP_SIZE (512)
#define SHAPE_SIZE (64)
#define TILES (8)                   // each picture is made in TILES * TILES frames
#define PICTURES (3)                // two are visible, and one is in progress

typedef struct {
    sg_image img;
    sg_view att, tex;
    clouds_t clouds;
} picture_t;

static struct {
    sg_view map, shape;
    sg_sampler smp;
    sg_pipeline pip;
    int size, tile;
    bool valid;
    // the pictures 0 and 1 are visible, 2 is in progress
    picture_t pictures[PICTURES];
} state;

//=== noise ====================================================================
static uint32_t hash3(int x, int y, int z, uint32_t seed) {
    uint32_t h = (uint32_t)x * 0x8DA6B343u ^ (uint32_t)y * 0xD8163841u ^ (uint32_t)z * 0xCB1AB31Fu ^ seed * 0x9E3779B9u;
    h ^= h >> 15;
    h *= 0x2C1B3C6Du;
    h ^= h >> 12;
    h *= 0x297A2D39u;
    return h ^ (h >> 15);
}

static float unit(uint32_t h) {
    return (float)(h & 0xFFFF) / 65535.0f;
}

// 1 in the middle of round cells, 0 between them. It repeats after 'period' cells.
static float cells(vec3_t p, int period, uint32_t seed) {
    const int ix = (int)p.x, iy = (int)p.y, iz = (int)p.z;
    float best = 1.0f;
    for (int i = 0; i < 27; i++) {
        const int x = ix + i % 3 - 1, y = iy + i / 3 % 3 - 1, z = iz + i / 9 - 1;
        const uint32_t h = hash3((x + period) % period, (y + period) % period, (z + period) % period, seed);
        const vec3_t q = vec3((float)x + unit(h), (float)y + unit(h >> 8), (float)z + unit(h >> 16));
        best = fminf(best, vm_lengthsq(vm_sub(q, p)));
    }
    return 1.0f - sqrtf(best);
}

static float soft_noise(vec3_t p, int period, uint32_t seed) {
    const int ix = (int)p.x, iy = (int)p.y, iz = (int)p.z;
    const float fx = smooth(0.0f, 1.0f, p.x - (float)ix), fy = smooth(0.0f, 1.0f, p.y - (float)iy);
    const float fz = smooth(0.0f, 1.0f, p.z - (float)iz);
    float v[8];
    for (int i = 0; i < 8; i++) {
        v[i] = unit(hash3((ix + (i & 1)) % period, (iy + (i >> 1 & 1)) % period, (iz + (i >> 2)) % period, seed));
    }
    const float a = mix(mix(v[0], v[1], fx), mix(v[2], v[3], fx), fy);
    const float b = mix(mix(v[4], v[5], fx), mix(v[6], v[7], fx), fy);
    return mix(a, b, fz);
}

static void init_shape(void) {
    enum { SIZE = SHAPE_SIZE * SHAPE_SIZE * SHAPE_SIZE * 2 };
    uint8_t* pixels = malloc(SIZE);
    for (int i = 0; i < SIZE / 2; i++) {
        const vec3_t p = vm_mul(
            vec3((float)(i % SHAPE_SIZE), (float)(i / SHAPE_SIZE % SHAPE_SIZE), (float)(i / (SHAPE_SIZE * SHAPE_SIZE))),
            1.0f / SHAPE_SIZE
        );
        const float round = 0.62f * cells(vm_mul(p, 4.0f), 4, 1) + 0.26f * cells(vm_mul(p, 9.0f), 9, 2)
            + 0.12f * cells(vm_mul(p, 18.0f), 18, 3);
        const float soft = 0.6f * soft_noise(vm_mul(p, 5.0f), 5, 4) + 0.4f * soft_noise(vm_mul(p, 11.0f), 11, 5);
        const float fine = 0.60f * cells(vm_mul(p, 5.0f), 5, 6) + 0.28f * cells(vm_mul(p, 11.0f), 11, 7)
            + 0.12f * cells(vm_mul(p, 22.0f), 22, 8);
        pixels[i * 2] = to_u8(smooth(0.20f, 0.72f, 0.70f * round + 0.30f * soft));
        pixels[i * 2 + 1] = to_u8(smooth(0.15f, 0.75f, fine));
    }
    const sg_image img = sg_make_image(&(sg_image_desc){
        .type = SG_IMAGETYPE_3D,
        .width = SHAPE_SIZE,
        .height = SHAPE_SIZE,
        .num_slices = SHAPE_SIZE,
        .pixel_format = SG_PIXELFORMAT_RG8,
        .data = { pixels, SIZE },
        .label = "cloud-shape",
    });
    state.shape = sg_make_view(&(sg_view_desc){ .texture.image = img, .label = "cloud-shape" });
    free(pixels);
}

//=== textures =================================================================
static sg_pipeline make_pipeline(const sg_shader_desc* shader, sg_pixel_format format, const char* label) {
    return sg_make_pipeline(&(sg_pipeline_desc){
        .shader = sg_make_shader(shader),
        .colors[0].pixel_format = format,
        .depth.pixel_format = SG_PIXELFORMAT_NONE,
        .sample_count = 1,
        .label = label,
    });
}

static sg_image make_target(int size, sg_pixel_format format, const char* label) {
    return sg_make_image(&(sg_image_desc){
        .usage.color_attachment = true,
        .width = size,
        .height = size,
        .pixel_format = format,
        .sample_count = 1,
        .label = label,
    });
}

static void init_map(void) {
    const sg_image img = make_target(MAP_SIZE, SG_PIXELFORMAT_R8, "cloud-map");
    const sg_view att = sg_make_view(&(sg_view_desc){
        .color_attachment.image = img,
        .label = "cloud-map-attachment",
    });
    sg_begin_pass(&(sg_pass){
        .action.colors[0].load_action = SG_LOADACTION_DONTCARE,
        .attachments.colors[0] = att,
        .label = "cloud-map-pass",
    });
    sg_apply_pipeline(
        make_pipeline(cloud_map_shader_desc(sg_query_backend()), SG_PIXELFORMAT_R8, "cloud-map-pipeline")
    );
    sg_apply_uniforms(UB_cloud_map_params, &SG_RANGE(((cloud_map_params_t){ .size = { MAP_SIZE, 0, 0, 0 } })));
    sg_draw(0, 3, 1);
    sg_end_pass();
    sg_destroy_view(att);
    state.map = sg_make_view(&(sg_view_desc){ .texture.image = img, .label = "cloud-map" });
}

void clouds_init(void) {
    state.smp = sg_make_sampler(&(sg_sampler_desc){
        .min_filter = SG_FILTER_LINEAR,
        .mag_filter = SG_FILTER_LINEAR,
        .label = "cloud-sampler",
    });
    init_shape();
    init_map();
    state.pip =
        make_pipeline(cloud_dome_shader_desc(sg_query_backend()), SG_PIXELFORMAT_RGB10A2, "cloud-dome-pipeline");
}

static void init_pictures(int size) {
    for (int i = 0; i < PICTURES; i++) {
        picture_t* p = &state.pictures[i];
        if (state.size > 0) {
            sg_destroy_view(p->att);
            sg_destroy_view(p->tex);
            sg_destroy_image(p->img);
        }
        p->img = make_target(size, SG_PIXELFORMAT_RGB10A2, "cloud-dome");
        p->att = sg_make_view(&(sg_view_desc){ .color_attachment.image = p->img, .label = "cloud-dome-attachment" });
        p->tex = sg_make_view(&(sg_view_desc){ .texture.image = p->img, .label = "cloud-dome-texture" });
    }
    state.size = size;
    state.valid = false;
}

//=== frame ====================================================================
// 'num' parts of the picture in progress
static void draw_tiles(int steps, int num) {
    const picture_t* p = &state.pictures[PICTURES - 1];
    const clouds_t* c = &p->clouds;
    sg_begin_pass(&(sg_pass){
        .action.colors[0].load_action = num == TILES * TILES ? SG_LOADACTION_DONTCARE : SG_LOADACTION_LOAD,
        .attachments.colors[0] = p->att,
        .label = "cloud-dome-pass",
    });
    sg_apply_pipeline(state.pip);
    sg_apply_bindings(&(sg_bindings){
        .views = { [VIEW_cover_map] = state.map, [VIEW_shape_map] = state.shape },
        .samplers[SMP_shape_smp] = state.smp,
    });
    sg_apply_uniforms(UB_cloud_dome_params, &SG_RANGE(((cloud_dome_params_t){
        .dome_eye = { c->eye.x, c->eye.y, c->eye.z, (float)state.size },
        .dome_sun = { c->sun.x, c->sun.y, c->sun.z, (float)steps },
        .dome_clouds = { c->cover, c->movement.x, c->movement.y, c->change },
    })));
    const int size = state.size / TILES;
    for (int i = state.tile; i < state.tile + num; i++) {
        sg_apply_scissor_rect(i % TILES * size, i / TILES * size, size, size, true);
        sg_draw(0, 3, 1);
    }
    sg_end_pass();
    state.tile += num;
}

// the finished picture becomes visible
static void next_picture(void) {
    const picture_t first = state.pictures[0];
    for (int i = 0; i < PICTURES - 1; i++) {
        state.pictures[i] = state.pictures[i + 1];
    }
    state.pictures[PICTURES - 1] = first;
    state.tile = 0;
}

// The visible clouds are so different that a slow change would be wrong
static bool has_changed(const clouds_t* a, const clouds_t* b, bool all) {
    const float limit = all ? 0.9999f : 0.98f;
    return vm_dot(a->sun, b->sun) < limit || fabsf(a->cover - b->cover) > (all ? 0.01f : 0.2f)
        || vm_length(vm_sub(a->eye, b->eye)) > (all ? 100.0f : 1500.0f);
}

clouds_state_t clouds_draw(const clouds_t* now, int size, int steps, bool all) {
    if (size != state.size) {
        init_pictures(size);
    }
    if (!state.valid || has_changed(now, &state.pictures[1].clouds, all)) {
        // both visible pictures are the same
        for (int i = 0; i < 2; i++) {
            state.tile = 0;
            state.pictures[PICTURES - 1].clouds = *now;
            draw_tiles(steps, TILES * TILES);
            next_picture();
        }
        state.valid = true;
    } else {
        if (state.tile == TILES * TILES) {
            next_picture();
        }
        if (state.tile == 0) {
            state.pictures[PICTURES - 1].clouds = *now;
        }
        draw_tiles(steps, 1);
    }
    return (clouds_state_t){
        .a = state.pictures[0].clouds,
        .b = state.pictures[1].clouds,
        .mix = (float)state.tile / (TILES * TILES),
    };
}

sg_view clouds_map(void) {
    return state.map;
}

sg_view clouds_picture(int i) {
    return state.pictures[i].tex;
}
