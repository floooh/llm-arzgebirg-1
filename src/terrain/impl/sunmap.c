// LLM maintained
// Shadows of the mountains and forests, for everything which is too far away for the shadow map.
#include "terrain/terrain.h"
#include "gfx/gfx_target.h"
#include "gfx/gfx_texture.h"
#include "world/world.h"
#include "world/landcover.h"
#include "sunmap.glsl.h"

// The texture has two maps, see mountain_shadow() in common.glsl: the one of the world is at the top, the one of the
// surroundings is below and has half the size.
// R: shadow of the mountains, G: with trees, B: height of the shadow with trees.
#define WIDTH (1024)
#define OUTER_WIDTH (WIDTH / 2)
#define HEIGHT (WIDTH + OUTER_WIDTH)
#define MIN_TURN (0.0005f)  // the map is made again when the light has turned this much, in radians
#define MAX_TURN (0.02f)    // in one frame, then the new map is visible at once
// A new map takes many frames: first the last one is copied to the GPU, then it's blended with the visible one, and at
// the same time the next one is calculated.
#define UPLOAD_STEPS (48)
#define WORK_STEPS (288)
#define STEPS (UPLOAD_STEPS + WORK_STEPS)
#define STRIPS (24)         // only a part of the visible map changes in each frame
#define GRID_FLOATS (4)     // for each point: ground, canopy and two shadows

typedef struct {
    int n;                  // size of the map
    float half;             // from the center to the border in meters
    float* ground;
    float* canopy;
    float* shadow[2];       // height of the shadow, without and with trees
    uint8_t* pixels;        // in the texture
} grid_t;

static struct {
    bool valid;
    vec3_t light;           // in the last frame
    vec3_t sun_dir;         // of the last map which was calculated
    int step;
    bool calculate, blend;  // what is done in these steps
    bool finished;          // the pixels must be copied
    gfx_target_t visible;
    gfx_texture_t next;
    sg_buffer staging;
    sg_pipeline pip;
    sg_sampler smp;
    grid_t inner, outer;    // point to the data and the pixels
    float inner_data[GRID_FLOATS * WIDTH * WIDTH];
    float outer_data[GRID_FLOATS * OUTER_WIDTH * OUTER_WIDTH];
    uint8_t pixels[WIDTH * HEIGHT * 4];
} state;

static void init_grid(
    grid_t* g, const landmaps_t* maps, int map_size, int n, float half, float* data, uint8_t* pixels
) {
    const int scale = map_size / n;
    const int size = n * n;
    *g = (grid_t){
        .n = n,
        .half = half,
        .ground = data,
        .canopy = &data[size],
        .shadow = { &data[2 * size], &data[3 * size] },
        .pixels = pixels,
    };
    for (int z = 0; z < n; z++) {
        for (int x = 0; x < n; x++) {
            float h = 0.0f, c = 0.0f;
            for (int i = 0; i < scale * scale; i++) {
                const int k = (z * scale + i / scale) * map_size + x * scale + i % scale;
                h += maps->height[k];
                c += (float)maps->albedo[k * 4 + 3] / 255.0f * CANOPY_MAX;
            }
            g->ground[z * n + x] = h / (float)(scale * scale);
            g->canopy[z * n + x] = c / (float)(scale * scale);
        }
    }
}

static void init_textures(void) {
    state.visible = gfx_target_create(&(gfx_target_desc_t){
        .width = WIDTH,
        .height = HEIGHT,
        .format = SG_PIXELFORMAT_RGBA8,
        .label = "sun-map",
    });
    state.next = gfx_texture_create(&(gfx_texture_desc_t){
        .width = WIDTH,
        .height = HEIGHT,
        .copy_dst = true,
        .label = "sun-map-next",
    });
    state.staging = sg_make_buffer(&(sg_buffer_desc){
        .usage = { .staging_buffer = true, .write_transient = true, .copy_src = true },
        .size = sizeof(state.pixels) / UPLOAD_STEPS,
        .label = "sun-map-staging",
    });
    state.pip = sg_make_pipeline(&(sg_pipeline_desc){
        .shader = sg_make_shader(sunmap_shader_desc(sg_query_backend())),
        .colors[0] = {
            .pixel_format = SG_PIXELFORMAT_RGBA8,
            .blend = {
                .enabled = true,
                .src_factor_rgb = SG_BLENDFACTOR_SRC_ALPHA,
                .dst_factor_rgb = SG_BLENDFACTOR_ONE_MINUS_SRC_ALPHA,
            },
        },
        .depth.pixel_format = SG_PIXELFORMAT_NONE,
        .sample_count = 1,
        .label = "sun-map-pipeline",
    });
    state.smp = sg_make_sampler(&(sg_sampler_desc){ .label = "sun-map-sampler" });
}

static void init(void) {
    init_grid(&state.inner, landcover_maps(), LANDMAP_SIZE, WIDTH, WORLD_HALF, state.inner_data, state.pixels);
    init_grid(&state.outer, landcover_outer_maps(), OUTERMAP_SIZE, OUTER_WIDTH, OUTER_HALF, state.outer_data,
              &state.pixels[WIDTH * WIDTH * 4]);
    state.valid = true;
}

// height of the shadow which comes from outside of the grid
static float outside_shadow(const grid_t* outer, float x, float z, int channel) {
    if (!outer) {
        return -1e6f;
    }
    const float scale = (float)outer->n / (2.0f * outer->half);
    const float fx = (x + outer->half) * scale - 0.5f, fz = (z + outer->half) * scale - 0.5f;
    const int ix = (int)fx, iz = (int)fz;
    const float* s = &outer->shadow[channel][iz * outer->n + ix];
    const float tx = fx - (float)ix, tz = fz - (float)iz;
    return mix(mix(s[0], s[1], tx), mix(s[outer->n], s[outer->n + 1], tx), tz);
}

// Goes over the map in the direction of the light, and keeps track of how high the shadow is. 'outer' is optional,
// 'start' and 'end' are the rows.
static void sweep(const grid_t* g, const grid_t* outer, vec3_t dir, int channel, int start, int end) {
    const int n = g->n;
    const float cell = 2.0f * g->half / (float)n;
    const bool swap = fabsf(dir.x) > fabsf(dir.z);
    const float major = swap ? dir.x : dir.z, minor = swap ? dir.z : dir.x;
    const float shift = minor / fabsf(major);
    const float drop = cell * sqrtf(1.0f + shift * shift) * dir.y / sqrtf(dir.x * dir.x + dir.z * dir.z);
    const bool trees = channel == 1;
    for (int j = start; j < end; j++) {
        const int row = major > 0.0f ? n - 1 - j : j, prev = major > 0.0f ? row + 1 : row - 1;
        for (int i = 0; i < n; i++) {
            const int k = swap ? i * n + row : row * n + i;
            const float fx = (float)i + shift;
            const int ix = (int)floorf(fx);
            float shadow;
            if (j > 0 && ix >= 0 && ix < n - 1) {
                const int a = swap ? ix * n + prev : prev * n + ix, b = a + (swap ? n : 1);
                shadow = mix(g->shadow[channel][a], g->shadow[channel][b], fx - (float)ix) - drop;
            } else {
                const float u = (fx + 0.5f) * cell - g->half, v = ((float)prev + 0.5f) * cell - g->half;
                shadow = outside_shadow(outer, swap ? v : u, swap ? u : v, channel) - drop;
            }
            const float h = g->ground[k] + (trees ? 0.8f * g->canopy[k] : 0.0f);
            g->shadow[channel][k] = fmaxf(h, shadow);
            uint8_t* pixel = &g->pixels[(k / n * WIDTH + k % n) * 4];
            pixel[channel] = to_u8(1.0f - smooth(-0.5f, trees ? 7.0f : 5.0f, shadow - h));
            if (trees) {
                pixel[2] = to_u8(g->shadow[channel][k] / 1020.0f);
            }
        }
    }
}

// one of WORK_STEPS parts
static void calculate(int step) {
    // the outer map is needed for the inner one, and has a quarter of its size
    enum { OUTER_STEPS = 30, INNER_STEPS = WORK_STEPS / 2 - OUTER_STEPS };
    const int channel = step / (WORK_STEPS / 2), part = step % (WORK_STEPS / 2);
    if (part < OUTER_STEPS) {
        const int n = OUTER_WIDTH;
        sweep(&state.outer, 0, state.sun_dir, channel, part * n / OUTER_STEPS, (part + 1) * n / OUTER_STEPS);
    } else {
        const int n = WIDTH, k = part - OUTER_STEPS;
        sweep(&state.inner, &state.outer, state.sun_dir, channel, k * n / INNER_STEPS, (k + 1) * n / INNER_STEPS);
    }
}

// from the pixels to the next map
static void copy(sg_buffer staging, int first_row, int num_rows) {
    const size_t pitch = WIDTH * 4;
    sg_write_buffer_transient(&(sg_write_buffer_desc){
        .src.data = { &state.pixels[(size_t)first_row * pitch], (size_t)num_rows * pitch },
        .dst.buffer = staging,
    });
    sg_copy_buffer_to_image(&(sg_copy_buffer_to_image_desc){
        .src = { .buffer = staging, .bytes_per_row = (int)pitch },
        .dst = { .image = state.next.img, .y = first_row },
        .size = { .width = WIDTH, .height = num_rows },
    });
}

// 'amount': how much of the next map gets visible
static void blend(int first_row, int num_rows, float amount) {
    sg_begin_pass(&(sg_pass){
        .action.colors[0].load_action = num_rows == HEIGHT ? SG_LOADACTION_CLEAR : SG_LOADACTION_LOAD,
        .attachments.colors[0] = state.visible.att,
        .label = "sun-map-pass",
    });
    sg_apply_pipeline(state.pip);
    sg_apply_bindings(&(sg_bindings){
        .views[VIEW_new_map] = state.next.view,
        .samplers[SMP_new_smp] = state.smp,
    });
    sg_apply_uniforms(UB_sunmap_params, &SG_RANGE(((sunmap_params_t){ .amount = { amount, 0.0f, 0.0f, 0.0f } })));
    sg_apply_scissor_rect(0, first_row, WIDTH, num_rows, true);
    sg_draw(0, 3, 1);
    sg_end_pass();
}

static void update_at_once(void) {
    state.sun_dir = state.light;
    for (int i = 0; i < WORK_STEPS; i++) {
        calculate(i);
    }
    const sg_buffer staging = sg_make_buffer(&(sg_buffer_desc){
        .usage = { .staging_buffer = true, .write_transient = true, .copy_src = true },
        .size = sizeof(state.pixels),
        .label = "sun-map-staging-all",
    });
    copy(staging, 0, HEIGHT);
    sg_destroy_buffer(staging);
    blend(0, HEIGHT, 1.0f);
    state.step = 0;
    state.finished = false;
}

static void update_slowly(void) {
    if (state.step == 0) {
        state.blend = state.finished;
        state.finished = false;
        // nothing to copy
        state.step = state.blend ? 0 : UPLOAD_STEPS;
    }
    if (state.step < UPLOAD_STEPS) {
        const int rows = HEIGHT / UPLOAD_STEPS;
        copy(state.staging, state.step * rows, rows);
        state.step++;
        return;
    }
    const int k = state.step - UPLOAD_STEPS;
    if (k == 0) {
        state.calculate = vm_distance(state.light, state.sun_dir) > MIN_TURN;
        if (state.calculate) {
            state.sun_dir = state.light;
        } else if (!state.blend) {
            state.step = 0;
            return;
        }
    }
    if (state.calculate) {
        calculate(k);
    }
    if (state.blend) {
        const int rows = HEIGHT / STRIPS;
        blend(k % STRIPS * rows, rows, 1.0f / (float)(WORK_STEPS / STRIPS - k / STRIPS));
    }
    state.step++;
    if (state.step == STEPS) {
        state.step = 0;
        state.finished = state.calculate;
    }
}

void terrain_update_sun(vec3_t sun_dir) {
    const bool jump = !state.valid || vm_distance(sun_dir, state.light) > MAX_TURN;
    if (!state.valid) {
        init_textures();
        init();
        render_set_sun_map(state.visible.tex);
    }
    state.light = sun_dir;
    if (jump) {
        update_at_once();
    } else {
        update_slowly();
    }
}
