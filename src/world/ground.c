// LLM maintained
#include <assert.h>
#include "world/ground.h"
#include "world/heightmap.h"
#include "base/noise.h"

#define GRID_SIZE (256)
#define GRID_CELL (WORLD_SIZE / GRID_SIZE)
#define MAX_FEATURES (48 * 1024)
#define MAX_LINKS (256 * 1024)
#define VALLEY_SLOPE (0.6f)         // limits how steep the ground is next to a stream

static struct {
    ground_feature_t features[MAX_FEATURES];
    int num_features;
    int cells[GRID_SIZE * GRID_SIZE];                   // first link + 1
    struct { int feature, next; } links[MAX_LINKS];
    int num_links;
} state;

static int cell_index(float v) {
    return clampi((int)((v + WORLD_HALF) / GRID_CELL), 0, GRID_SIZE - 1);
}

static bool is_outside(float x, float z) {
    return fabsf(x) >= WORLD_HALF || fabsf(z) >= WORLD_HALF;
}

void ground_add(const ground_feature_t* feature) {
    assert(state.num_features < MAX_FEATURES);
    const int index = state.num_features++;
    state.features[index] = *feature;
    const float r = feature->radius + fmaxf(feature->falloff, GROUND_FAR);
    const vec2_t lo = vm_min(feature->a, feature->b), hi = vm_max(feature->a, feature->b);
    for (int z = cell_index(lo.y - r); z <= cell_index(hi.y + r); z++) {
        for (int x = cell_index(lo.x - r); x <= cell_index(hi.x + r); x++) {
            assert(state.num_links < MAX_LINKS);
            int* cell = &state.cells[z * GRID_SIZE + x];
            state.links[state.num_links].feature = index;
            state.links[state.num_links].next = *cell;
            *cell = ++state.num_links;
        }
    }
}

typedef struct { float dist, height; } hit_t;

// distance to the edge, and the height at the closest point of the center line
static hit_t hit_feature(const ground_feature_t* f, float x, float z) {
    const float dx = f->b.x - f->a.x, dz = f->b.y - f->a.y;
    const float px = x - f->a.x, pz = z - f->a.y;
    const float len2 = dx * dx + dz * dz;
    const float u = len2 > 0.0f ? (px * dx + pz * dz) / len2 : 0.0f;
    const float t = sat(u);
    const float height = mix(f->ha, f->hb, t);
    if (f->type == GROUND_PAD) {
        const float len = sqrtf(len2);
        const float along = (fabsf(u - 0.5f) - 0.5f) * len;
        const float across = fabsf(px * dz - pz * dx) / fmaxf(len, 1e-3f) - f->radius;
        const float ox = fmaxf(along, 0.0f), oz = fmaxf(across, 0.0f);
        return (hit_t){ sqrtf(ox * ox + oz * oz) + fminf(fmaxf(along, across), 0.0f), height };
    }
    const float ex = px - t * dx, ez = pz - t * dz;
    return (hit_t){ sqrtf(ex * ex + ez * ez) - f->radius, height };
}

static float bumps(float x, float z) {
    return 0.55f * noise2(x * 0.045f, z * 0.045f, 1) + 0.22f * noise2(x * 0.16f, z * 0.16f, 2) +
           0.07f * noise2(x * 0.6f, z * 0.6f, 3);
}

ground_info_t ground_info(float x, float z) {
    const float base = heightmap_sample(x, z);
    ground_info_t res = { .road = GROUND_FAR, .stream = GROUND_FAR, .pad = GROUND_FAR };
    int link = is_outside(x, z) ? 0 : state.cells[cell_index(z) * GRID_SIZE + cell_index(x)];
    // weighted average of everything which is close enough, so that there are no steps between them
    float road_sum = 0.0f, road_weight = 0.0f, road_max = 0.0f;
    float pad_sum = 0.0f, pad_weight = 0.0f, pad_max = 0.0f;
    float dig = 0.0f;
    float level_sum = 0.0f, level_weight = 0.0f, stream_radius = 0.0f;
    while (link != 0) {
        const ground_feature_t* f = &state.features[state.links[link - 1].feature];
        link = state.links[link - 1].next;
        const hit_t hit = hit_feature(f, x, z);
        if (f->type == GROUND_STREAM) {
            if (hit.dist < res.stream) {
                res.stream = hit.dist;
                stream_radius = f->radius;
            }
            const float w = 1.0f / (0.05f + fmaxf(hit.dist + f->radius, 0.0f));
            const float w4 = w * w * w * w;
            level_sum += w4 * hit.height;
            level_weight += w4;
            continue;
        }
        const float w = smooth(f->falloff, 0.0f, hit.dist);
        if (f->type == GROUND_DIG || f->type == GROUND_SPOIL) {
            dig += w * hit.height;
            res.spoil = f->type == GROUND_SPOIL ? fmaxf(res.spoil, w) : res.spoil;
            continue;
        }
        const float w3 = w * w * w;
        if (f->type == GROUND_ROAD) {
            res.road = fminf(res.road, hit.dist);
            road_sum += w3 * hit.height;
            road_weight += w3;
            road_max = fmaxf(road_max, w);
        } else {
            res.pad = fminf(res.pad, hit.dist);
            pad_sum += w3 * hit.height;
            pad_weight += w3;
            pad_max = fmaxf(pad_max, w);
        }
    }
    float h = base;
    if (road_weight > 0.0f) {
        h = mix(h, road_sum / road_weight, road_max);
    }
    if (pad_weight > 0.0f) {
        h = mix(h, pad_sum / pad_weight, pad_max);
    }
    // roads and buildings stay where they are, a road crosses a ditch on a dam
    h += dig * (1.0f - fmaxf(road_max, pad_max));
    h += bumps(x, z) * (1.0f - 0.92f * fmaxf(road_max, pad_max));
    if (level_weight > 0.0f && res.stream < GROUND_FAR) {
        const float level = level_sum / level_weight, d = res.stream;
        const float r = stream_radius;
        if (d < 0.0f) {
            const float t = 1.0f + d / r;       // 0: center, 1: edge
            const float depth = (0.28f + 0.09f * r) * (1.0f - t * t);
            h = level - depth + 0.08f * noise2(x * 0.9f, z * 0.9f, 4) * t;
        } else {
            const float fade = smooth(GROUND_FAR, 0.6f * GROUND_FAR, d);
            const float hi = level + 0.12f + VALLEY_SLOPE * d + 0.3f * smooth(0.0f, 0.8f, d);
            const float lo = level + 0.35f * smooth(0.0f, 1.2f, d);
            h = mix(h, fmaxf(fminf(h, hi), lo), fade);
        }
    }
    res.height = h;
    return res;
}

float ground_height(float x, float z) {
    return ground_info(x, z).height;
}

vec3_t ground_normal(float x, float z, float step) {
    const float hx = ground_height(x - step, z) - ground_height(x + step, z);
    const float hz = ground_height(x, z - step) - ground_height(x, z + step);
    return vm_normalize(vec3(hx, 2.0f * step, hz));
}
