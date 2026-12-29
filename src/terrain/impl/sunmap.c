// LLM maintained
// Shadows of the mountains and forests, for everything which is too far away for the shadow map.
#include "terrain/terrain.h"
#include "render/gfx_texture.h"
#include "world/world.h"
#include "world/landcover.h"

// The texture has two maps, see mountain_shadow() in common.glsl: the one of the world is at the top, the one of the
// surroundings is below and has half the size.
// R: shadow of the mountains, G: with trees, B: height of the shadow with trees.
#define WIDTH (1024)
#define OUTER_WIDTH (WIDTH / 2)
#define HEIGHT (WIDTH + OUTER_WIDTH)
#define MIN_TURN (0.0026f)  // the map is made again when the light has turned this much, in radians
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
    vec3_t sun_dir;         // of the current map
    gfx_texture_t tex;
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

// Goes over the map in the direction of the light, and keeps track of how high the shadow is. 'outer' is optional.
static void sweep(const grid_t* g, const grid_t* outer, vec3_t dir, int channel) {
    const int n = g->n;
    const float cell = 2.0f * g->half / (float)n;
    const bool swap = fabsf(dir.x) > fabsf(dir.z);
    const float major = swap ? dir.x : dir.z, minor = swap ? dir.z : dir.x;
    const float shift = minor / fabsf(major);
    const float drop = cell * sqrtf(1.0f + shift * shift) * dir.y / sqrtf(dir.x * dir.x + dir.z * dir.z);
    const bool trees = channel == 1;
    for (int j = 0; j < n; j++) {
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

void terrain_update_sun(vec3_t sun_dir) {
    if (!state.valid) {
        init();
    } else if (vm_distance(sun_dir, state.sun_dir) < MIN_TURN) {
        return;
    }
    state.sun_dir = sun_dir;
    for (int i = 0; i < 2; i++) {
        sweep(&state.outer, 0, sun_dir, i);
        sweep(&state.inner, &state.outer, sun_dir, i);
    }
    gfx_texture_destroy(&state.tex);
    state.tex = gfx_texture_create(&(gfx_texture_desc_t){
        .width = WIDTH,
        .height = HEIGHT,
        .data = state.pixels,
        .size = sizeof(state.pixels),
        .label = "sun-map",
    });
    render_set_sun_map(state.tex.view);
}
