// LLM maintained
// Shadows of the mountains and forests, for everything which is too far away for the shadow map.
#include <stdlib.h>
#include "terrain/terrain.h"
#include "world/landcover.h"

#define N (1024)
#define CELL (WORLD_SIZE / N)
#define SCALE (LANDMAP_SIZE / N)

static struct {
    sg_image img;
    sg_view view;
    float* ground;
    float* canopy;
    uint8_t* pixels;
} state;

static void init(void) {
    const landmaps_t* maps = landcover_maps();
    state.ground = malloc(N * N * sizeof(float));
    state.canopy = malloc(N * N * sizeof(float));
    state.pixels = malloc(N * N * 2);
    for (int z = 0; z < N; z++) {
        for (int x = 0; x < N; x++) {
            float h = 0.0f, c = 0.0f;
            for (int i = 0; i < SCALE * SCALE; i++) {
                const int k = (z * SCALE + i / SCALE) * LANDMAP_SIZE + x * SCALE + i % SCALE;
                h += maps->height[k];
                c += (float)maps->albedo[k * 4 + 3] / 255.0f * CANOPY_MAX;
            }
            state.ground[z * N + x] = h / (SCALE * SCALE);
            state.canopy[z * N + x] = c / (SCALE * SCALE);
        }
    }
}

// Goes over the map in the direction of the light, and keeps track of how high the shadow is.
static void sweep(vec3_t dir, int channel) {
    static float rows[2][N];
    const bool swap = fabsf(dir.x) > fabsf(dir.z);
    const float major = swap ? dir.x : dir.z, minor = swap ? dir.z : dir.x;
    const float shift = minor / fabsf(major);
    const float len = CELL * sqrtf(1.0f + shift * shift);
    const float drop = len * dir.y / sqrtf(dir.x * dir.x + dir.z * dir.z);
    const bool trees = channel == 1;
    float* prev = rows[0];
    float* cur = rows[1];
    for (int i = 0; i < N; i++) {
        prev[i] = -1e6f;
    }
    for (int j = 0; j < N; j++) {
        const int row = major > 0.0f ? N - 1 - j : j;
        for (int i = 0; i < N; i++) {
            const int k = swap ? i * N + row : row * N + i;
            const float fx = (float)i + shift;
            const int ix = (int)floorf(fx);
            const float t = fx - (float)ix;
            const float a = prev[clampi(ix, 0, N - 1)], b = prev[clampi(ix + 1, 0, N - 1)];
            const float shadow = mix(a, b, t) - drop;
            const float h = state.ground[k] + (trees ? 0.8f * state.canopy[k] : 0.0f);
            cur[i] = fmaxf(h, shadow);
            state.pixels[k * 2 + channel] = to_u8(1.0f - smooth(-0.5f, trees ? 7.0f : 5.0f, shadow - h));
        }
        float* tmp = prev;
        prev = cur;
        cur = tmp;
    }
}

void sunmap_update(vec3_t sun_dir) {
    if (!state.ground) {
        init();
    }
    sweep(sun_dir, 0);
    sweep(sun_dir, 1);
    if (state.img.id != SG_INVALID_ID) {
        sg_destroy_view(state.view);
        sg_destroy_image(state.img);
    }
    state.img = sg_make_image(&(sg_image_desc){
        .width = N,
        .height = N,
        .pixel_format = SG_PIXELFORMAT_RG8,
        .data = { state.pixels, N * N * 2 },
        .label = "sun-map",
    });
    state.view = sg_make_view(&(sg_view_desc){ .texture.image = state.img, .label = "sun-map" });
    render_set_sun_map(state.view);
}
