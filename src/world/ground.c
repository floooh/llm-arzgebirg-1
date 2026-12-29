// LLM maintained
#include <assert.h>
#include "world/ground.h"
#include "world/internal/ground_internal.h"
#include "world/world.h"
#include "world/heightmap.h"
#include "base/noise.h"

#define GRID_SIZE (512)
#define GRID_CELL (WORLD_SIZE / GRID_SIZE)
#define MAX_FEATURES (80 * 1024)
#define MAX_LINKS (640 * 1024)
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

typedef struct {
    float dist, height;
    float side;         // distance to the center line, negative on the left side
} hit_t;

// distance to the edge, and the height at the closest point of the center line
static hit_t hit_feature(const ground_feature_t* f, float x, float z) {
    const float dx = f->b.x - f->a.x, dz = f->b.y - f->a.y;
    const float px = x - f->a.x, pz = z - f->a.y;
    const float len2 = dx * dx + dz * dz;
    const float u = len2 > 0.0f ? (px * dx + pz * dz) / len2 : 0.0f;
    const float t = sat(u);
    const float height = mix(f->ha, f->hb, t);
    if (f->type == GROUND_PAD || f->type == GROUND_DAM) {
        const float len = sqrtf(len2);
        const float along = (fabsf(u - 0.5f) - 0.5f) * len;
        const float across = fabsf(px * dz - pz * dx) / fmaxf(len, 1e-3f) - f->radius;
        const float ox = fmaxf(along, 0.0f), oz = fmaxf(across, 0.0f);
        return (hit_t){ .dist = sqrtf(ox * ox + oz * oz) + fminf(fmaxf(along, across), 0.0f), .height = height };
    }
    const float ex = px - t * dx, ez = pz - t * dz;
    const float dist = sqrtf(ex * ex + ez * ez);
    return (hit_t){ dist - f->radius, height, px * dz - pz * dx < 0.0f ? -dist : dist };
}

static float bumps(float large, float medium, float small) {
    return 0.55f * large + 0.22f * medium + 0.07f * small;
}

// Heaps are steep and rough, with a sharp edge at the foot where the stones stopped to roll.
static float spoil_shape(const ground_feature_t* f, float dist, float x, float z) {
    const float size = fminf(0.16f * f->falloff, 1.4f);
    const float d = dist + size * (noise2(x * 0.19f, z * 0.19f, 13) + 0.45f * noise2(x * 0.55f, z * 0.55f, 14));
    const float t = sat(1.0f - d / f->falloff);
    // nothing outside of the area where the feature is in the grid
    return mix(t, smooth(0.0f, 1.0f, t), 0.45f) * smooth(f->falloff, 0.9f * f->falloff, dist);
}

// Carts always use the same ruts, and the rain washes the loose earth away. So a road is lower than the ground beside
// it, most of all on slopes.
static float road_profile(const ground_feature_t* f, const hit_t* hit, float x, float z, float* worn) {
    const float r = f->radius, slope = fminf(fabsf(f->hb - f->ha) / fmaxf(vm_distance(f->a, f->b), 1.0f), 0.15f);
    const float d = hit->dist + 0.32f * noise2(x * 0.45f, z * 0.45f, 5) + 0.12f * noise2(x * 1.7f, z * 1.7f, 6);
    const float bed = smooth(0.35f, -0.40f, d);
    const float age = 1.0f + 0.5f * noise2(x * 0.04f, z * 0.04f, 7);
    float h = -f->wear * age * (0.10f + 1.7f * slope) * bed;
    // earth which was pushed aside
    h += 0.07f * f->wear * smooth(0.45f, 0.0f, fabsf(d - 0.55f));
    float rut = 0.0f, between = 0.0f;
    const int num = r > 1.6f ? 2 : 1;
    for (int i = 0; i < num; i++) {
        const float bend = noise2(x * 0.05f, z * 0.05f, 8 + i);
        const float middle = i == 0 ? 0.35f * bend : vm_clamp(2.2f * bend, -1.0f, 1.0f) * (r - 0.9f);
        const float a = fabsf(hit->side - middle);
        const float deep = (i == 0 ? 1.0f : 0.6f) * (0.7f + 0.6f * noise2(x * 0.17f, z * 0.17f, 10 + i));
        rut = fmaxf(rut, deep * smooth(0.27f, 0.06f, fabsf(a - 0.62f)));
        between = fmaxf(between, i == 0 ? smooth(0.42f, 0.22f, a) : 0.0f);
    }
    h -= f->wear * (0.10f + 0.5f * slope) * rut * bed;
    // holes
    h -= 0.07f * f->wear * smooth(0.45f, 0.75f, noise2(x * 0.55f, z * 0.55f, 12)) * bed;
    *worn = bed * vm_clamp(0.60f + 0.4f * rut - 0.35f * between, 0.0f, 1.0f);
    return h;
}

typedef struct { float shore, height; } bank_t;

static float bank_height(float r) {
    return 0.14f + 0.12f * fminf(r, 4.0f);
}

// A stream has steep banks where it cuts into the ground, and flat ones with gravel. Deep and shallow places alternate.
// 'h' is the height of the ground without the stream.
static bank_t stream_profile(float h, float level, float d, float r, float x, float z) {
    const float bend = fminf(1.2f, 0.20f + 0.13f * r);
    const float shore = d + bend * noise2(x * 0.33f, z * 0.33f, 20) + 0.11f * noise2(x * 1.3f, z * 1.3f, 21);
    const float steep = smooth(-0.30f, 0.20f, noise2(x * 0.055f, z * 0.055f, 22));
    if (shore < 0.0f) {
        const float t = fmaxf(1.0f + shore / r, 0.0f);     // 0: center, 1: edge
        const float pool = vm_clamp(0.95f + 0.8f * noise2(x * 0.08f, z * 0.08f, 23), 0.45f, 1.6f);
        const float edge = mix(t * t, t * t * t * t, steep);
        const float bar = smooth(0.10f, 0.50f, noise2(x * 0.10f, z * 0.10f, 24)) * smooth(0.25f, 0.85f, t) *
                          smooth(0.0f, -0.5f, shore) * smooth(0.9f, 1.8f, r);
        // the player walks on the ground, and the eyes have to stay above the water
        const float depth = fminf((0.08f + 0.14f * fminf(r, 7.0f)) * pool, 1.1f) * (1.0f - edge);
        const float stones = 0.06f * noise2(x * 1.9f, z * 1.9f, 25) * smooth(0.0f, -0.3f, shore);
        return (bank_t){ shore, level + mix(-depth, 0.07f, bar) + stones };
    }
    const float width = mix(1.4f, 0.32f, steep);
    const float bank = mix(0.10f, bank_height(r), steep) + 0.05f * noise2(x * 0.8f, z * 0.8f, 26);
    const float lo = level + bank * smooth(0.0f, width, shore);
    const float hi = lo + 0.05f + VALLEY_SLOPE * fmaxf(shore - 0.5f * width, 0.0f);
    const float fade = smooth(GROUND_FAR, 0.6f * GROUND_FAR, d);
    return (bank_t){ shore, mix(h, vm_clamp(h, lo, hi), fade) };
}

static ground_info_t info_with_bumps(float x, float z, float bump) {
    const float base = heightmap_sample(x, z);
    ground_info_t res = { .road = GROUND_FAR, .stream = GROUND_FAR, .shore = GROUND_FAR, .pad = GROUND_FAR };
    int link = is_outside(x, z) ? 0 : state.cells[cell_index(z) * GRID_SIZE + cell_index(x)];
    // weighted average of everything which is close enough, so that there are no steps between them
    float road_sum = 0.0f, road_weight = 0.0f, road_max = 0.0f;
    float pad_sum = 0.0f, pad_weight = 0.0f, pad_max = 0.0f;
    const ground_feature_t* road = 0;
    hit_t road_hit = { 0 };
    float dig = 0.0f, ridge = 0.0f;
    float dam = 0.0f, dam_height = 0.0f;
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
            // 0 where the feature isn't in the grid anymore, otherwise there would be steps between the cells
            const float w4 = w * w * w * w * smooth(GROUND_FAR, 0.0f, hit.dist);
            level_sum += w4 * hit.height;
            level_weight += w4;
            continue;
        }
        const float w = smooth(f->falloff, 0.0f, hit.dist);
        if (f->type == GROUND_RIDGE) {
            ridge = fmaxf(ridge, w * hit.height);
            continue;
        }
        if (f->type == GROUND_DAM) {
            if (w > dam) {
                dam = w;
                dam_height = hit.height;
            }
            continue;
        }
        if (f->type == GROUND_DIG) {
            dig += w * hit.height;
            continue;
        }
        if (f->type == GROUND_SPOIL) {
            const float s = spoil_shape(f, hit.dist, x, z);
            dig += s * hit.height;
            if (s > res.spoil && f->spoil != SPOIL_OLD) {
                res.spoil = s;
                res.spoil_type = f->spoil;
            }
            continue;
        }
        const float w3 = w * w * w;
        if (f->type == GROUND_ROAD) {
            if (hit.dist < res.road) {
                res.road = hit.dist;
                road = f;
                road_hit = hit;
            }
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
    h += (dig + ridge) * (1.0f - fmaxf(road_max, pad_max));
    // the water is at the same height as the ground without the bumps, a small creek would be in a deep trench
    const float flat = 0.75f * smooth(10.0f, 1.0f, res.stream);
    h += bump * (1.0f - fmaxf(0.92f * fmaxf(road_max, pad_max), flat));
    if (road && road->wear > 0.0f && res.road < GROUND_FINE_ROAD) {
        // not on building sites and bridges
        const float fade = smooth(0.0f, 1.5f, res.pad) * smooth(1.0f, 4.0f, res.stream);
        res.fine = fade * road_profile(road, &road_hit, x, z, &res.worn);
    }
    if (level_weight > 0.0f && res.stream < GROUND_FAR) {
        const float level = level_sum / level_weight, d = res.stream;
        const float r = stream_radius;
        const bank_t bank = stream_profile(h + res.fine, level, d, r, x, z);
        if (d < 0.0f) {
            const float t = 1.0f + d / r;       // 0: center, 1: edge
            const float depth = (0.18f + 0.12f * fminf(r, 7.0f)) * (1.0f - t * t);
            h = level - depth + 0.08f * noise2(x * 0.9f, z * 0.9f, 4) * t;
        } else {
            const float fade = smooth(GROUND_FAR, 0.6f * GROUND_FAR, d);
            const float bank_top = bank_height(r) * smooth(0.0f, 1.0f, d);
            const float hi = level + 0.10f + VALLEY_SLOPE * d + bank_top, lo = level + bank_top;
            h = mix(h, fmaxf(fminf(h, hi), lo), fade);
        }
        // The valley beside the bank is wide enough for large triangles. Only the bank itself is fine.
        const float near = smooth(GROUND_FINE_SHORE, 0.4f * GROUND_FINE_SHORE, bank.shore);
        h += (bank.height - h - res.fine) * (1.0f - near);
        res.shore = bank.shore;
        res.fine = bank.height - h;
    }
    if (dam > 0.0f) {
        // not in the water
        dam *= smooth(0.3f, 1.1f, res.stream);
        h = mix(h, dam_height, dam);
        res.fine *= 1.0f - dam;
    }
    res.height = h + res.fine;
    return res;
}

ground_info_t ground_info(float x, float z) {
    const float bump = bumps(
        noise2(x * 0.045f, z * 0.045f, 1), noise2(x * 0.16f, z * 0.16f, 2), noise2(x * 0.6f, z * 0.6f, 3)
    );
    return info_with_bumps(x, z, bump);
}

void ground_row(const float* x, float z, int num, ground_info_t* out) {
    static float large[GROUND_MAX_ROW], medium[GROUND_MAX_ROW], small[GROUND_MAX_ROW];
    assert(num <= GROUND_MAX_ROW);
    noise2_row(x, 0.045f, z * 0.045f, num, 1, large);
    noise2_row(x, 0.16f, z * 0.16f, num, 2, medium);
    noise2_row(x, 0.6f, z * 0.6f, num, 3, small);
    for (int i = 0; i < num; i++) {
        out[i] = info_with_bumps(x[i], z, bumps(large[i], medium[i], small[i]));
    }
}

float ground_height(float x, float z) {
    return ground_info(x, z).height;
}

vec3_t ground_normal(float x, float z, float step) {
    const float hx = ground_height(x - step, z) - ground_height(x + step, z);
    const float hz = ground_height(x, z - step) - ground_height(x, z + step);
    return vm_normalize(vec3(hx, 2.0f * step, hz));
}
