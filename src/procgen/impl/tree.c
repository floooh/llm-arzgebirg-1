// LLM maintained
#include <assert.h>
#include <stdlib.h>
#include <string.h>
#include "procgen/tree.h"
#include "procgen/foliage.h"
#include "procgen/materials.h"
#include "base/noise.h"
#include "base/rng.h"

typedef struct {
    foliage_cell_t cell;
    float height;           // of the whole tree
    float crown_start;      // where the crown starts, relative to the height
    float radius;           // of the crown
    float trunk;            // radius at the ground
    material_t bark;
    int num;                // main branches
    // only for broadleaf trees
    float card;             // length of a twig with leaves
    float fork;             // where the trunk ends, relative to the height
    float widest;           // where the crown is wide, 0 is the bottom and 1 the top
    float hang;             // how much the twigs hang down
    float rise;             // angle of the lowest branches, they must grow into the crown and not along its lower side
    float flat;             // 1: the leaves of a twig are in a horizontal plane
    // only for conifers
    float nest;             // 1: wide and flat top of an old fir, like the nest of a stork
} species_t;

static const species_t* species(tree_variant_t variant) {
    static const species_t list[NUM_TREE_VARIANTS] = {
        [TREE_SPRUCE + 0] = { FOLIAGE_SPRUCE, 26.0f, 0.05f, 5.0f, 0.36f, MATERIAL_SPRUCE, 175 },
        [TREE_SPRUCE + 1] = { FOLIAGE_SPRUCE, 14.0f, 0.02f, 3.4f, 0.20f, MATERIAL_SPRUCE, 130 },
        [TREE_SPRUCE_FOREST + 0] = { FOLIAGE_SPRUCE, 28.0f, 0.50f, 4.6f, 0.28f, MATERIAL_SPRUCE, 100 },
        [TREE_SPRUCE_FOREST + 1] = { FOLIAGE_SPRUCE, 25.0f, 0.46f, 4.7f, 0.26f, MATERIAL_SPRUCE, 100 },
        [TREE_FIR] = { FOLIAGE_FIR, 20.0f, 0.05f, 4.6f, 0.32f, MATERIAL_FIR, 92 },
        [TREE_FIR_FOREST] = { FOLIAGE_FIR, 30.0f, 0.55f, 5.8f, 0.40f, MATERIAL_FIR, 64, .nest = 1.0f },
        [TREE_BEECH + 0] = { FOLIAGE_BEECH, 20.0f, 0.12f, 8.4f, 0.38f, MATERIAL_BEECH, 34,
            1.8f, 0.62f, 0.40f, 0.05f, 0.45f, 0.75f },
        [TREE_BEECH + 1] = { FOLIAGE_BEECH, 12.0f, 0.10f, 3.8f, 0.14f, MATERIAL_BEECH, 20,
            1.5f, 0.80f, 0.40f, 0.05f, 0.50f, 0.75f },
        [TREE_BEECH_FOREST + 0] = { FOLIAGE_BEECH, 29.0f, 0.52f, 8.8f, 0.34f, MATERIAL_BEECH, 28,
            1.9f, 0.84f, 0.55f, 0.05f, 0.80f, 0.75f },
        [TREE_BEECH_FOREST + 1] = { FOLIAGE_BEECH, 26.0f, 0.48f, 8.2f, 0.29f, MATERIAL_BEECH, 27,
            1.9f, 0.80f, 0.60f, 0.05f, 0.85f, 0.75f },
        [TREE_OAK] = { FOLIAGE_OAK, 18.0f, 0.17f, 8.8f, 0.55f, MATERIAL_OAK, 24, 1.9f, 0.42f, 0.44f, 0, 0.22f },
        [TREE_OAK_FOREST] = { FOLIAGE_OAK, 22.0f, 0.47f, 7.8f, 0.38f, MATERIAL_OAK, 21,
            1.9f, 0.68f, 0.52f, 0, 0.45f },
        [TREE_LINDEN] = { FOLIAGE_LINDEN, 20.0f, 0.13f, 7.0f, 0.50f, MATERIAL_OAK, 28,
            1.9f, 0.62f, 0.34f, 0.1f, 0.30f, 0.2f },
        [TREE_LINDEN_FOREST] = { FOLIAGE_LINDEN, 25.0f, 0.48f, 7.2f, 0.36f, MATERIAL_OAK, 25,
            1.9f, 0.80f, 0.45f, 0.1f, 0.55f, 0.2f },
        [TREE_ROWAN] = { FOLIAGE_ROWAN, 9.0f, 0.22f, 2.6f, 0.10f, MATERIAL_BEECH, 10, 1.4f, 0.55f, 0.55f },
        [TREE_APPLE] = { FOLIAGE_APPLE, 6.0f, 0.28f, 2.8f, 0.15f, MATERIAL_SPRUCE, 10, 1.3f, 0.40f, 0.50f },
        [TREE_THORN] = { FOLIAGE_THORN, 3.4f, 0.0f, 2.0f, 0.05f, MATERIAL_SPRUCE, 9, 1.0f, 0.05f, 0.45f },
        [TREE_HAZEL] = { FOLIAGE_HAZEL, 4.2f, 0.02f, 2.2f, 0.05f, MATERIAL_BEECH, 8, 1.3f, 0.06f, 0.60f },
        [TREE_DEAD] = { FOLIAGE_DEAD, 19.0f, 0.15f, 2.8f, 0.25f, MATERIAL_BEECH, 56 },
        [TREE_MAPLE] = { FOLIAGE_MAPLE, 19.0f, 0.17f, 7.4f, 0.40f, MATERIAL_MAPLE, 26,
            1.9f, 0.64f, 0.44f, 0, 0.50f, 0.3f },
        [TREE_MAPLE_FOREST] = { FOLIAGE_MAPLE, 26.0f, 0.50f, 7.6f, 0.33f, MATERIAL_MAPLE, 25,
            1.9f, 0.82f, 0.55f, 0, 0.75f, 0.3f },
        [TREE_BIRCH + 0] = { FOLIAGE_BIRCH, 18.0f, 0.19f, 4.2f, 0.16f, MATERIAL_BIRCH, 26,
            1.5f, 0.86f, 0.40f, 0.5f, 0.55f },
        [TREE_BIRCH + 1] = { FOLIAGE_BIRCH, 12.0f, 0.16f, 2.3f, 0.08f, MATERIAL_BIRCH, 18,
            1.2f, 0.90f, 0.38f, 0.3f, 0.60f },
        [TREE_BIRCH_FOREST] = { FOLIAGE_BIRCH, 21.0f, 0.48f, 4.8f, 0.13f, MATERIAL_BIRCH, 21,
            1.5f, 0.92f, 0.45f, 0.4f, 0.65f },
        [TREE_PINE] = { FOLIAGE_PINE, 21.0f, 0.56f, 4.6f, 0.27f, MATERIAL_PINE, 18,
            1.6f, 0.88f, 0.62f, 0, 0.30f, 0.6f },
        [TREE_ALDER] = { FOLIAGE_ALDER, 15.0f, 0.13f, 4.0f, 0.17f, MATERIAL_SPRUCE, 24,
            1.4f, 0.90f, 0.35f, 0, 0.25f, 0.4f },
        [TREE_WILLOW] = { FOLIAGE_WILLOW, 13.0f, 0.12f, 6.0f, 0.38f, MATERIAL_OAK, 18, 1.7f, 0.36f, 0.46f, 0.4f },
        [TREE_SALLOW] = { FOLIAGE_SALLOW, 5.5f, 0.02f, 2.7f, 0.07f, MATERIAL_ASPEN, 11, 1.3f, 0.07f, 0.44f },
        [TREE_ASPEN] = { FOLIAGE_ASPEN, 17.0f, 0.22f, 3.8f, 0.18f, MATERIAL_ASPEN, 22,
            1.5f, 0.85f, 0.48f, 0.1f, 0.45f },
        [TREE_ASPEN_FOREST] = { FOLIAGE_ASPEN, 22.0f, 0.50f, 4.3f, 0.17f, MATERIAL_ASPEN, 20,
            1.5f, 0.92f, 0.50f, 0.1f, 0.60f },
        [TREE_HOP] = { FOLIAGE_HOP, 6.0f, 0.05f, 0.5f, 0.036f, MATERIAL_SPRUCE, 74 },
    };
    return &list[variant];
}

float tree_extent(tree_variant_t variant) {
    const species_t* s = species(variant);
    return fmaxf(s->height * 1.04f, 2.0f * s->radius + s->card + 0.3f);
}

float tree_crown(tree_variant_t variant) {
    const species_t* s = species(variant);
    return s->radius + 0.5f * s->card;
}

float tree_trunk(tree_variant_t variant) {
    return species(variant)->trunk;
}

bool tree_is_solid(tree_variant_t variant) {
    return variant != TREE_HAZEL && variant != TREE_THORN && variant != TREE_SALLOW;
}

bool tree_is_from_forest(tree_variant_t variant) {
    const species_t* s = species(variant);
    return s->crown_start > 0.45f && s->height > 15.0f;
}

#define UP (vec3(0, 1, 0))

// Some species share a texture, but not the color: the one of spruce is too red for others. 't' is the height, 0 at the
// ground and 1 in the crown.
static uint32_t bark_tint(const species_t* s, float light, float t) {
    vec3_t c = vec3(1, 1, 1);
    switch (s->cell) {
        // the upper part of a pine is orange
        case FOLIAGE_PINE:
            c = vm_lerp(vec3(0.95f, 0.97f, 1), vec3(1.30f, 0.90f, 0.66f), smooth(0.25f, 0.65f, t));
            break;
        case FOLIAGE_ALDER: c = vec3(0.70f, 0.87f, 0.94f); break;
        case FOLIAGE_WILLOW: c = vec3(1.25f, 1.20f, 1.08f); break;
        case FOLIAGE_SALLOW: c = vec3(0.86f, 0.84f, 0.74f); break;
        case FOLIAGE_LINDEN: c = vec3(1.10f, 1.10f, 1.06f); break;
        case FOLIAGE_ROWAN: c = vec3(0.92f, 0.89f, 0.82f); break;
        case FOLIAGE_HAZEL: c = vec3(0.92f, 0.76f, 0.60f); break;
        case FOLIAGE_THORN: c = vec3(0.55f, 0.62f, 0.62f); break;
        case FOLIAGE_APPLE: c = vec3(0.93f, 1.12f, 1.16f); break;
        // only the trunk and thick branches of a birch are white
        case FOLIAGE_BIRCH: c = t < 1.0f ? c : vec3(0.36f, 0.29f, 0.25f); break;
        default: break;
    }
    const uint32_t r = to_u8(0.5f * light * c.x), g = to_u8(0.5f * light * c.y), b = to_u8(0.5f * light * c.z);
    return r << 16 | g << 8 | b;
}

// lerps to 'b' and normalizes
static vec3_t turn_to(vec3_t a, vec3_t b, float t) {
    return vm_normalize(vm_lerp(a, b, t));
}

// The lower end of a trunk is wider and stands on the roots, this ends 1.2 m above the ground.
#define FLARE_TOP (1.2f)
#define FLARE_POINTS (4)
static int add_flare(pipe_point_t* points, float r, uint32_t tint) {
    static const float y[FLARE_POINTS] = { -0.8f, 0.0f, 0.25f, 0.6f };
    static const float w[FLARE_POINTS] = { 2.10f, 1.62f, 1.33f, 1.12f };
    for (int i = 0; i < FLARE_POINTS; i++) {
        points[i] = (pipe_point_t){ vec3(0, y[i], 0), w[i] * r, tint };
    }
    return FLARE_POINTS;
}

static void add_trunk(mesh_t* m, const pipe_point_t* points, int num, float r, int sides) {
    m->around = fmaxf(1.0f, roundf(2.4f * VECMATH_PI * r));
    mesh_pipe(m, points, num, sides);
    m->around = 0.0f;
}

//=== conifers =================================================================
typedef struct {
    vec3_t root, out;           // 'out' is horizontal
    float len, width;
    float rise, sag, tip;       // the branch goes up, then down, and the end up again
    float hang;                 // how much the twigs on both sides hang down
    float roll;                 // one side is higher than the other
    float open;                 // 0: dark at the root, because it's inside of the crown
    float ao, sway;
} bough_t;

static vec3_t bough_point(const bough_t* b, float t) {
    const float lift = b->rise * t - b->sag * t * t + b->tip * t * t * t;
    return vm_add(mad3(b->root, b->out, b->len * t), vec3(0.0f, lift * b->len, 0.0f));
}

// A branch with the shape of a roof, so it's visible from below, from above, and from the side.
static void add_bough(mesh_t* m, foliage_cell_t cell, const bough_t* b, int segs) {
    const vec3_t side = vec3(-b->out.z, 0.0f, b->out.x);
    const int first = m->num_verts;
    for (int i = 0; i <= segs; i++) {
        const float t = (float)i / (float)segs;
        const vec3_t p = bough_point(b, t);
        for (int k = -1; k <= 1; k++) {
            const float w = (float)k * b->width;
            const float down = b->hang + (float)k * b->roll;
            const vec3_t q = mad3(p, side, w * cosf(down));
            const vec3_t n = vec3(b->out.x * 0.7f, 0.75f, b->out.z * 0.7f);
            mesh_vertex(m, &(mesh_vertex_t){
                .pos = vec3(q.x, q.y - fabsf(w) * sinf(down), q.z),
                .normal = vm_normalize(mad3(n, side, 0.45f * (float)k + 0.5f * b->roll)),
                .uv = foliage_uv(cell, 0.5f + 0.5f * (float)k, t),
                .ao = b->ao * mix(mix(0.30f, 1.0f, b->open), 1.0f, smooth(0.0f, 0.8f, t)) * (k == 0 ? 1.0f : 0.88f),
                .sway = b->sway * (0.3f + 0.7f * t),
            });
        }
    }
    for (int i = 0; i < segs; i++) {
        for (int k = 0; k < 2; k++) {
            const int a = first + 3 * i + k;
            mesh_triangle(m, a, a + 1, a + 4);
            mesh_triangle(m, a, a + 4, a + 3);
        }
    }
}

// The twigs of a fir are flat. A single one is only a line from the side, so each branch has two more of them, in
// different heights and tilted.
static void add_fir_twigs(mesh_t* m, const bough_t* b, rng_t* rng, int lod) {
    for (int k = -1; k <= 1; k += 2) {
        const float flip = (float)k, a = flip * rng_range(rng, 0.45f, 0.80f), c = cosf(a), s = sinf(a);
        const float len = b->len * rng_range(rng, 0.48f, 0.66f);
        add_bough(m, FOLIAGE_FIR, &(bough_t){
            .root = bough_point(b, rng_range(rng, 0.18f, 0.42f)),
            .out = vec3(b->out.x * c - b->out.z * s, 0.0f, b->out.x * s + b->out.z * c),
            .len = len, .width = 0.42f * len + 0.08f,
            .rise = b->rise + rng_range(rng, -0.55f, 0.20f), .sag = 0.35f, .tip = 0.25f,
            .hang = rng_range(rng, 0.35f, 0.65f), .roll = flip * rng_range(rng, 0.1f, 0.5f), .open = 0.35f,
            .ao = b->ao * rng_range(rng, 0.80f, 1.0f), .sway = b->sway + 0.05f,
        }, lod == 0 ? 2 : 1);
    }
}

// A dead spruce has lost its needles and thin twigs. The branches are too thin for a texture.
static void build_dead(mesh_t* m, const species_t* s, rng_t* rng, int lod) {
    const float h = s->height, start = s->crown_start * h;
    const int sides = lod == 0 ? 8 : 5;
    m->material = (uint8_t)s->bark;
    m->tint = 0x747270;
    mesh_tube(m, vec3(0, -0.8f, 0), vec3(0, 0.35f, 0), 1.7f * s->trunk, 1.2f * s->trunk, sides, false);
    // the top is broken
    mesh_tube(m, vec3(0, 0.35f, 0), vec3(0.15f, h, 0.1f), 1.2f * s->trunk, 0.22f * s->trunk, sides, true);
    m->tint = 0x5C5A58;
    for (int i = 0; i < s->num; i++) {
        const float t = ((float)i + rng_range(rng, 0.0f, 0.9f)) / (float)s->num;
        const float a = 2.399963f * (float)i + rng_range(rng, -0.6f, 0.6f);
        // most of them are broken, only a few still have their full length
        const float k = rng_range(rng, 0.0f, 1.0f), rest = 0.12f + 0.9f * k * k;
        const float full = s->radius * (1.0f - 0.8f * t), len = rest * full, down = rng_range(rng, 0.35f, 0.6f);
        const vec3_t from = vec3(0.12f * t, mix(start, 0.97f * h, t), 0.08f * t);
        // thicker with less detail, otherwise they would disappear in the distance
        const float r = (lod == 0 ? 0.022f : 0.035f) + 0.012f * full;
        enum { NUM = 5 };
        pipe_point_t points[NUM];
        for (int j = 0; j < NUM; j++) {
            // hangs down in a bow, and the end goes up again
            const float x = len * (float)j / (NUM - 1), u = x / full;
            const float b = a + 0.25f * noise2(4.0f * u + (float)i, 7.5f, 330);
            const float drop = full * down * (1.5f * u * u - 0.8f * u * u * u) + 0.1f * x;
            const vec3_t p = vm_add(from, vec3(x * cosf(b), -drop, x * sinf(b)));
            points[j] = (pipe_point_t){ p, r * (1.0f - 0.85f * u), m->tint };
        }
        mesh_pipe(m, points, lod == 0 ? NUM : 3, 3);
    }
    m->tint = 0x808080;
}

// A side shoot of the hops: it hangs down from the pole, the leaves are at its upper side and the cones at the end.
static void add_shoot(mesh_t* m, vec3_t root, vec3_t dir, float len, float hang, float light) {
    const foliage_shape_t* shape = foliage_shape(FOLIAGE_HOP);
    const vec3_t side = vm_normalize(vm_cross(dir, UP));
    const int first = m->num_verts;
    for (int i = 0; i <= 2; i++) {
        const float t = 0.5f * (float)i, w = 0.5f * shape->two[i];
        vec3_t p = vm_add(root, vm_mul(dir, len * t));
        p.y -= hang * len * t * t;
        const vec3_t n = vm_normalize(vec3(p.x + 0.4f * dir.x, 0.35f, p.z + 0.4f * dir.z));
        for (int k = -1; k <= 1; k += 2) {
            // the sides hang down, so that it isn't flat
            const vec3_t q = vm_add(p, vm_mul(side, (float)k * w * len));
            mesh_vertex(m, &(mesh_vertex_t){
                .pos = vec3(q.x, q.y - 0.12f * len * w, q.z), .normal = vm_normalize(mad3(n, side, 0.5f * (float)k)),
                .uv = foliage_uv(FOLIAGE_HOP, 0.5f + (float)k * w, t), .ao = light * mix(0.40f, 1.0f, t),
                .sway = 0.15f + 0.35f * t,
            });
        }
    }
    for (int i = 0; i < 2; i++) {
        const int v = first + 2 * i;
        mesh_triangle(m, v, v + 1, v + 3);
        mesh_triangle(m, v, v + 3, v + 2);
    }
}

// Two bines climb around the pole, and hang over at the top.
static void build_hop(mesh_t* m, const species_t* s, rng_t* rng, int lod) {
    const float h = s->height, start = s->crown_start * h;
    m->material = (uint8_t)s->bark;
    m->tint = 0x908A80;
    mesh_tube(m, vec3(0, -0.4f, 0), vec3(0.06f, h, 0.04f), s->trunk, 0.6f * s->trunk, lod == 0 ? 7 : 4, true);
    m->tint = 0x4E5A34;
    for (int k = 0; k < 2 && lod == 0; k++) {
        enum { NUM = 40 };
        pipe_point_t points[NUM];
        for (int i = 0; i < NUM; i++) {
            const float t = step01(i, NUM), a = 34.0f * t + VECMATH_PI * (float)k;
            // they come out of the same root
            const float r = 0.055f + 0.16f * smooth(0.05f, 0.0f, t);
            points[i] = (pipe_point_t){
                vec3(0.06f * t + r * cosf(a), 0.97f * h * t, 0.04f * t + r * sinf(a)), 0.012f, m->tint,
            };
        }
        mesh_pipe(m, points, NUM, 3);
    }
    m->tint = 0x808080;
    m->material = MESH_FOLIAGE;
    const int num = lod == 0 ? s->num : s->num / 2;
    for (int i = 0; i < num; i++) {
        // a bit more leaves in the upper half
        const float t = powf(step01(i, num), 0.88f), a = 2.399963f * (float)i + rng_range(rng, -0.5f, 0.5f);
        const float gaps = 0.85f + 0.55f * noise2(3.1f * t * h, 0.5f, 331);
        const float len = mix(0.34f, 0.60f, smooth(0.05f, 0.55f, t)) * gaps * rng_range(rng, 0.75f, 1.2f);
        // the ones at the top first go up, and then bend down
        const float rise = mix(-0.1f, 1.3f, smooth(0.86f, 1.0f, t)) + rng_range(rng, -0.35f, 0.25f);
        const vec3_t dir = vm_normalize(vec3(cosf(a), rise, sinf(a)));
        const vec3_t root = vec3(0.06f * t, mix(start, 0.985f * h, t), 0.04f * t);
        add_shoot(m, root, dir, (lod == 0 ? 1.0f : 1.25f) * len, mix(0.8f, 1.35f, t), mix(0.60f, 1.0f, t));
    }
}

// A branch which points to the viewer is only visible from its edge, so it can't hide the trunk. These short twigs grow
// around the trunk, some of them are always in front of it.
static void add_inner_twigs(mesh_t* m, const species_t* s, float bottom, float top, int seed, int lod) {
    const int num = clampi((int)((top - bottom) / 0.45f), 6, 50);
    for (int i = 0; i < num; i++) {
        if (lod > 0 && hash2(i, 7) % 2 == 0) {
            // random, every second one would be a gap on one side
            continue;
        }
        rng_t own = rng_init(hash2(seed, 2000 + i)), *rng = &own;
        const float t = ((float)i + rng_float(rng)) / (float)num;
        const float a = 2.399963f * (float)i + rng_range(rng, -0.4f, 0.4f);
        const vec3_t away = vec3(cosf(a), 0.0f, sinf(a)), along = vec3(-away.z, 0.0f, away.x);
        // the crown is narrow at the top
        const float size = s->radius * mix(0.27f, 0.10f, t) * rng_range(rng, 0.8f, 1.2f);
        const vec3_t middle = mad3(vec3(0.0f, mix(bottom, top, t), 0.0f), away, s->trunk * (1.0f - t) + 0.25f * size);
        add_bough(m, s->cell, &(bough_t){
            .root = mad3(middle, along, -0.5f * size), .out = along, .len = size, .width = 0.55f * size,
            .rise = rng_range(rng, -0.3f, 0.1f), .hang = rng_range(rng, 1.0f, 1.3f), .open = 1.0f,
            .ao = rng_range(rng, 0.42f, 0.60f), .sway = 0.1f,
        }, 1);
    }
}

static void build_conifer(mesh_t* m, const species_t* s, rng_t* tree_rng, int lod) {
    const float h = s->height, start = s->crown_start * h;
    // the highest branches
    const float top = mix(0.965f, 0.925f, s->nest) * h;
    const int sides = lod == 0 ? 12 : 6;
    m->material = (uint8_t)s->bark;
    pipe_point_t trunk[FLARE_POINTS + 4];
    int num_trunk = add_flare(trunk, s->trunk, m->tint);
    trunk[num_trunk++] = (pipe_point_t){ vec3(0, FLARE_TOP, 0), s->trunk, m->tint };
    // inside of the crown it's as dark as the branches around it
    const float end = top + 0.015f * h, inside = fmaxf(start, FLARE_TOP) + 0.01f * h;
    const uint32_t dark = 0x1E2419;
    for (int i = 0; i < 2; i++) {
        const float y = inside + 0.04f * h * (float)i;
        const float r = s->trunk * mix(1.0f, 0.06f, (y - FLARE_TOP) / (end - FLARE_TOP));
        trunk[num_trunk++] = (pipe_point_t){ vec3(0, y, 0), r, i == 0 ? m->tint : dark };
    }
    trunk[num_trunk++] = (pipe_point_t){ vec3(0, end, 0), 0.06f * s->trunk, dark };
    add_trunk(m, trunk, num_trunk, s->trunk, sides);
    m->material = MESH_FOLIAGE;
    const bool fir = s->cell == FOLIAGE_FIR;
    const int seed = rng_int(tree_rng, 100000), num = s->num;
    for (int i = 0; i < num; i++) {
        rng_t own = rng_init(hash2(seed, i)), *rng = &own;
        // the upper branches are closer together
        const float t = powf(((float)i + rng_range(rng, 0.0f, 0.9f)) / (float)num, fir ? 0.88f : 0.72f);
        const float cone = fir ? powf(1.0f - 0.94f * t, 0.55f) : powf(1.0f - 0.97f * t, 0.80f);
        const float shape = mix(cone, powf(1.0f - 0.90f * t, 0.50f), s->nest);
        const float a = 2.399963f * (float)i + rng_range(rng, -0.45f, 0.45f);
        // some sides of the crown are less dense, and some branches are too short
        const float side = 1.0f + 0.22f * noise2(cosf(a) + 3.0f, sinf(a) + 6.0f * t + h, 320);
        const float len = 0.35f + s->radius * shape * side * smooth(-0.15f, 0.12f, t) * rng_range(rng, 0.68f, 1.12f);
        const float hang = (fir ? 0.50f : mix(1.15f, 0.85f, t)) * rng_range(rng, 0.8f, 1.2f);
        const float vary = fir ? 0.22f : 0.10f;
        const bough_t bough = {
            .root = vec3(0, mix(start, top, t), 0),
            .out = vec3(cosf(a), 0.0f, sinf(a)),
            .len = len,
            .width = 0.40f * len + (fir ? 0.10f : 0.16f),
            // the old branches of both droop, and their ends go up again
            .rise = (fir ? 0.05f + 0.75f * t * t : mix(-0.22f, 0.75f, t * t * t)) + rng_range(rng, -vary, vary),
            .sag = (fir ? 0.75f : 0.85f) * (1.0f - (fir ? 0.8f : 0.6f) * t),
            .tip = (fir ? 0.48f : 0.42f) * (1.0f - 0.6f * t),
            .hang = hang,
            .ao = (0.72f + 0.34f * t) * rng_range(rng, 0.82f, 1.08f),
            .sway = 0.35f * t + 0.1f,
        };
        // The second level has the same branches, a missing one would be a gap. The short ones at the top don't bend.
        add_bough(m, s->cell, &bough, lod == 0 ? 3 : (t < 0.6f ? 2 : 1));
        if (fir) {
            add_fir_twigs(m, &bough, rng, lod);
        }
    }
    add_inner_twigs(m, s, start + 0.03f * h, 0.93f * top, seed, lod);
    // The highest shoot of an old fir nearly stops growing, but the branches around it don't.
    const int num_nest = s->nest > 0.0f ? 18 : 0;
    for (int i = 0; i < num_nest; i++) {
        rng_t own = rng_init(hash2(seed, 1000 + i)), *rng = &own;
        const float a = 2.399963f * (float)i + rng_range(rng, -0.3f, 0.3f);
        // the long ones are lower, so the top is a flat dome, and one side is always wider
        const float low = rng_range(rng, 0.0f, 1.0f);
        const float len = s->radius * mix(0.26f, 0.52f, low) * (1.0f + 0.25f * cosf(a));
        add_bough(m, s->cell, &(bough_t){
            .root = vec3(0, top - 0.035f * low * h, 0), .out = vec3(cosf(a), 0.0f, sinf(a)),
            .len = len, .width = 0.55f * len, .rise = mix(0.80f, 0.55f, low), .sag = 0.10f, .hang = 0.2f,
            .ao = rng_range(rng, 0.85f, 1.08f), .sway = 0.4f,
        }, lod == 0 ? 3 : 2);
    }
    // the top
    for (int k = 0; k < 3; k++) {
        const float a = 2.1f * (float)k;
        add_bough(m, s->cell, &(bough_t){
            .root = vec3(0, top - 0.02f * h, 0), .out = vec3(cosf(a), 0.0f, sinf(a)), .len = 0.20f, .width = 0.24f,
            .rise = mix(0.055f, 0.030f, s->nest) * h / 0.20f, .hang = 0.3f, .ao = 1.0f, .sway = 0.5f,
        }, 1);
    }
    // dead branches below the crown
    for (int i = 0; i < 9 && lod == 0 && s->crown_start > 0.1f; i++) {
        const float a = 2.4f * (float)i, t = (float)i / 9.0f;
        add_bough(m, FOLIAGE_DEAD, &(bough_t){
            .root = vec3(0, mix(0.35f, 1.05f, t) * start, 0), .out = vec3(cosf(a), 0.0f, sinf(a)),
            .len = 0.45f * s->radius * rng_range(tree_rng, 0.4f, 1.0f), .width = 0.4f, .sag = 0.25f, .hang = 0.2f,
            .ao = 0.8f, .sway = 0.05f,
        }, 1);
    }
}

//=== broadleaf trees ==========================================================
// The wood is a tree of knots, each one is connected to its parent.
typedef struct {
    vec3_t pos, dir;
    int parent;                 // -1 at the ground, always smaller than the own index
    int next;                   // the thickest child, -1 at the end
    int num_children;
    bool has_leaves;            // at the end of a branch
    float path;                 // distance to the trunk along the branches
    float area;                 // of the cross section, 1 is the end of a branch
    float radius;
} knot_t;

#define MAX_KNOTS (4096)
#define MAX_TWIGS (1024)
#define MAX_ENDS (512)
#define TRUNK_PARTS (7)
#define TRUNK_KNOTS (4)         // in each part, only for finding a place for the branches

typedef struct {
    mesh_t* m;
    const species_t* s;
    rng_t* rng;                 // used in the same way for all levels of detail
    int lod;
    int num_ids;                // also counts the twigs without leaves
    int num_twigs;
    int num_ends;
    int num_knots;
    vec3_t twigs[MAX_TWIGS];    // only the ones with leaves
    vec3_t ends[MAX_ENDS];      // of the branches
    knot_t knots[MAX_KNOTS];
} crown_t;

// radius of the crown in this height
static float crown_radius(const species_t* s, float y) {
    const float t = (y / s->height - s->crown_start) / (1.0f - s->crown_start);
    if (t <= 0.0f || t >= 1.0f) {
        return 0.0f;
    }
    // with rising branches, the crown is already wide at its lower end
    const float round = s->rise > 0.0f ? 0.38f : 0.62f;
    return s->radius * powf(sinf(VECMATH_PI * powf(t, logf(0.5f) / logf(s->widest))), round);
}

// How much light gets to a point in the crown: 1 at the surface, and close to 0 in the middle.
static float crown_light(const species_t* s, vec3_t p) {
    const float r = sqrtf(p.x * p.x + p.z * p.z);
    // most of the light comes from above
    const float side = crown_radius(s, p.y) - r, top = 0.6f * (s->height - p.y);
    // the outer leaves are all in the light
    const float depth = fmaxf(fminf(side, top) / s->radius - 0.24f, 0.0f);
    return expf(-4.0f * depth);
}

// distance to the surface of the crown
static float crown_reach(const species_t* s, vec3_t p, vec3_t dir, float limit) {
    // rising branches are allowed to be outside at the lower end
    const float bottom = s->height * (s->crown_start + (s->rise > 0.0f ? 0.15f * (1.0f - s->crown_start) : 0.0f));
    float d = 0.0f;
    while (d < limit) {
        d += 0.2f;
        const vec3_t q = mad3(p, dir, d);
        const float r = sqrtf(q.x * q.x + q.z * q.z);
        if (r > crown_radius(s, q.y) && (q.y > bottom || r > 0.55f * s->radius) && q.y > s->crown_start * s->height) {
            break;
        }
    }
    return fminf(d, limit);
}

// The light depends on the position in the crown and in the leaves of one branch, but not on the direction of the
// card. Otherwise, the cards would be visible as polygons.
static void leaf_vertex(const crown_t* c, vec3_t p, vec3_t bunch, vec2_t uv, float sway) {
    const species_t* s = c->s;
    const float bottom = s->crown_start * s->height, half = 0.5f * (s->height - bottom);
    const vec3_t rel = vec3(p.x / s->radius, (p.y - bottom - half) / half, p.z / s->radius);
    const vec3_t around = vm_normalize(vm_sub(p, bunch));
    const vec3_t out = mad3(vm_mul(vm_normalize(rel), 0.75f), around, 0.60f);
    float ao = mix(0.10f, 1.0f, crown_light(s, p));
    ao *= mix(0.72f, 1.0f, sat(0.55f + 0.6f * around.y)) * mix(0.80f, 1.05f, sat(0.5f + 0.5f * rel.y));
    mesh_vertex(c->m, &(mesh_vertex_t){
        .pos = p, .normal = vm_normalize(mad3(out, UP, 0.30f)), .uv = uv, .ao = ao, .sway = sway,
    });
}

// Leaves need light, there are none in the middle of the crown. They would only cost time: nobody can see them.
static bool has_leaves(const species_t* s, vec3_t p) {
    return crown_light(s, p) > (s->height < 10.0f ? 0.40f : 0.48f);
}

// a few cards around the same twig
static void add_leaves(crown_t* c, vec3_t p, vec3_t dir, vec3_t bunch, bool is_end) {
    const species_t* s = c->s;
    const int id = c->num_ids++;
    // the numbers must not depend on the level of detail
    rng_t rng = rng_init(hash_u32((uint32_t)id * 31 + (uint32_t)s->cell));
    // the branches of shrubs are close together, so they need fewer leaves
    if (!has_leaves(s, p) || (s->height < 8.0f && id % 4 == 3)) {
        return;
    }
    assert(c->num_twigs < MAX_TWIGS);
    c->twigs[c->num_twigs++] = p;
    // the ends of the branches are the outline of the tree, it must be the same in the distance
    if (c->lod > 0 && !is_end && id % 2 != 0) {
        return;
    }
    const int cards = 1 + (id & 1), segs = c->lod == 0 ? 2 : 1;
    const float turn = rng_range(&rng, 0.0f, VECMATH_PI);
    const foliage_shape_t* shape = foliage_shape(s->cell);
    c->m->material = MESH_FOLIAGE;
    for (int k = 0; k < cards; k++) {
        vec3_t d = vm_add(dir, rng_vec3(&rng, 0.75f));
        d = vm_normalize(vec3(d.x, d.y * (1.0f - 0.8f * s->flat), d.z));
        const vec3_t x = vm_normalize(vm_cross(d, fabsf(d.y) > 0.9f ? vec3(1, 0, 0) : UP)), y = vm_cross(x, d);
        // 'x' is horizontal
        const float a = mix(1.0f, 0.22f, s->flat) * (turn + VECMATH_PI * (float)k / (float)cards);
        const float len = s->card * rng_range(&rng, 0.8f, 1.15f) * (c->lod == 0 ? 1.15f : 1.28f);
        const vec3_t side = vm_add(vm_mul(x, 0.46f * len * cosf(a)), vm_mul(y, 0.46f * len * sinf(a)));
        // the larger cards of the second level end at the same place, otherwise the crown would grow in the transition
        const vec3_t root = mad3(p, d, (c->lod == 0 ? -0.42f : -0.49f) * len);
        const int first = c->m->num_verts;
        for (int i = 0; i <= segs; i++) {
            const float t = (float)i / (float)segs;
            vec3_t q = mad3(root, d, len * t);
            // leaves are heavy
            q.y -= (0.16f + s->hang) * len * t * t;
            const float sway = 0.25f + 0.35f * t, w = segs == 1 ? shape->one[i] : shape->two[i];
            leaf_vertex(c, mad3(q, side, -w), bunch, foliage_uv(s->cell, 0.5f - 0.5f * w, t), sway);
            leaf_vertex(c, mad3(q, side, w), bunch, foliage_uv(s->cell, 0.5f + 0.5f * w, t), sway);
        }
        for (int i = 0; i < segs; i++) {
            const int v = first + 2 * i;
            mesh_triangle(c->m, v, v + 1, v + 3);
            mesh_triangle(c->m, v, v + 3, v + 2);
        }
    }
}

// Leaves at the end of the branches and of their side branches. This only finds the places, the wood comes later.
static void grow(crown_t* c, vec3_t p, vec3_t dir, float len, int depth) {
    const int segs = depth == 0 ? 5 : 3;
    const float step = len / (float)segs;
    const vec3_t bunch = mad3(p, dir, 0.55f * len);
    vec3_t end = p;
    bool found = false;
    for (int i = 0; i < segs; i++) {
        // branches aren't straight, and they grow towards the light
        dir = turn_to(vm_normalize(vm_add(dir, rng_vec3(c->rng, 0.20f))), UP, depth == 0 ? 0.07f : 0.04f);
        p = mad3(p, dir, step);
        if (depth == 0 && i < segs - 1) {
            // side branches, they are shorter at the end
            for (int k = 0; k < 2; k++) {
                const vec3_t side = vm_normalize(vm_cross(dir, UP));
                const vec3_t rise = vec3(0.0f, rng_range(c->rng, -0.30f, 0.55f), 0.0f);
                const vec3_t to = vm_add(vm_mul(side, k == 0 ? 1.0f : -1.0f), rise);
                const vec3_t d = turn_to(dir, vm_normalize(to), rng_range(c->rng, 0.45f, 0.75f));
                const float want = len * (0.62f - 0.09f * (float)i) * rng_range(c->rng, 0.7f, 1.1f);
                const float l = crown_reach(c->s, p, d, want);
                if (i == 0 && k == 1) {
                    continue;
                }
                grow(c, p, d, fmaxf(l, 0.5f), 1);
            }
        }
        if (depth > 0 || i == segs - 1) {
            add_leaves(c, p, dir, bunch, i == segs - 1);
            // the branches of shrubs would be visible outside of the leaves
            if (has_leaves(c->s, p) && !(found && c->s->height < 8.0f)) {
                end = p;
                found = true;
            }
        }
    }
    // twigs which are close together share a branch
    for (int i = 0; i < c->num_ends && found; i++) {
        found = vm_length(vm_sub(c->ends[i], end)) > 0.8f * c->s->card;
    }
    if (found && c->num_ends < MAX_ENDS) {
        c->ends[c->num_ends++] = end;
    }
}

// Branches don't grow evenly, and then the sky is visible through the middle of the crown. This looks at the crown from
// several sides, and adds side branches where no twig is in the way. The outline isn't changed.
static void fill_holes(crown_t* c) {
    enum { SIDES = 7 };
    const species_t* s = c->s;
    const float bottom = s->crown_start * s->height, step = 0.40f * s->card, size = 0.45f * s->card;
    for (int i = 0; i < SIDES; i++) {
        const float a = VECMATH_PI * ((float)i + 0.5f) / SIDES;
        const vec3_t right = vec3(cosf(a), 0.0f, sinf(a)), front = vec3(-sinf(a), 0.0f, cosf(a));
        for (float y = bottom + step; y < s->height - step; y += step) {
            const float r = crown_radius(s, y), edge = 0.7f * r;
            if (r < 0.7f * s->radius && y < 0.5f * (bottom + s->height)) {
                // the trunk is visible below the crown
                continue;
            }
            for (float x = -edge; x <= edge; x += step) {
                bool covered = false;
                for (int k = 0; k < c->num_twigs && !covered; k++) {
                    const float dx = vm_dot(c->twigs[k], right) - x, dy = c->twigs[k].y - y;
                    covered = dx * dx + dy * dy < size * size;
                }
                if (covered) {
                    continue;
                }
                // in front of the middle or behind it
                const float depth = sqrtf(0.64f * r * r - x * x) * (rng_float(c->rng) < 0.5f ? -1.0f : 1.0f);
                const vec3_t p = vm_add(vec3(0.0f, y, 0.0f), vm_add(vm_mul(right, x), vm_mul(front, depth)));
                const vec3_t out = vm_normalize(vec3(p.x, 0.3f * r, p.z));
                const vec3_t dir = vm_normalize(vm_add(out, rng_vec3(c->rng, 0.9f)));
                grow(c, mad3(p, dir, -0.8f * s->card), dir, 1.6f * s->card, 1);
            }
        }
    }
}

static int add_knot(crown_t* c, int parent, vec3_t pos, vec3_t dir, float path) {
    if (c->num_knots == MAX_KNOTS) {
        return parent;
    }
    if (parent >= 0) {
        c->knots[parent].num_children++;
    }
    c->knots[c->num_knots] = (knot_t){ .pos = pos, .dir = dir, .parent = parent, .next = -1, .path = path };
    return c->num_knots++;
}

// The best place for a new branch: it's short, and it doesn't turn back.
static int find_knot(const crown_t* c, vec3_t to, int first) {
    int best = first;
    float best_cost = 1e9f;
    for (int i = first; i < c->num_knots; i++) {
        const knot_t* k = &c->knots[i];
        const vec3_t d = vm_sub(to, k->pos);
        const float dist = vm_length(d), turn = 1.0f - vm_dot(d, k->dir) / fmaxf(dist, 1e-3f);
        // not too many branches at the same place
        const float cost = dist * (1.0f + 1.6f * turn) + 0.45f * k->path + 0.35f * (float)k->num_children;
        if (cost < best_cost) {
            best_cost = cost;
            best = i;
        }
    }
    return best;
}

// A branch starts nearly in the direction of its parent, and turns up to the light at its end.
static void add_branch(crown_t* c, int from, vec3_t to, float crooked, bool has_leaves) {
    const knot_t k = c->knots[from];
    const vec3_t d = vm_sub(to, k.pos);
    const float dist = vm_length(d);
    if (dist < 0.05f) {
        return;
    }
    const vec3_t dir = vm_mul(d, 1.0f / dist);
    const vec3_t p1 = mad3(k.pos, turn_to(k.dir, dir, 0.55f), 0.36f * dist);
    const vec3_t p2 = mad3(to, turn_to(dir, UP, 0.25f), -0.30f * dist);
    const int num = clampi((int)(dist / 0.9f + 0.5f), 2, 10);
    vec3_t last = k.pos;
    int parent = from;
    for (int i = 1; i <= num; i++) {
        const float t = (float)i / (float)num;
        const vec3_t a = vm_lerp(k.pos, p1, t), b = vm_lerp(p1, p2, t), e = vm_lerp(p2, to, t);
        vec3_t p = vm_lerp(vm_lerp(a, b, t), vm_lerp(b, e, t), t);
        if (i < num) {
            p = vm_add(p, rng_vec3(c->rng, crooked * dist / (float)num));
        }
        parent = add_knot(c, parent, p, vm_normalize(vm_sub(p, last)), k.path + t * dist);
        last = p;
    }
    c->knots[parent].has_leaves = has_leaves;
}

// A branch is as thick as all of its side branches together. Without leaves it's dead and has no thickness.
static void find_radius(crown_t* c, float radius) {
    float area = 0.0f;
    for (int i = c->num_knots - 1; i >= 0; i--) {
        knot_t* k = &c->knots[i];
        k->area += k->has_leaves ? 1.0f : 0.0f;
        area = fmaxf(area, k->area);
        if (k->parent >= 0 && k->area > 0.0f) {
            knot_t* parent = &c->knots[k->parent];
            if (parent->next < 0 || k->area > c->knots[parent->next].area) {
                parent->next = i;
            }
            // long branches get thinner to their end, but the trunk below the crown has the same size everywhere
            parent->area += k->area + (k->path > 0.0f ? 0.3f : 0.0f);
        }
    }
    for (int i = 0; i < c->num_knots; i++) {
        c->knots[i].radius = radius * sqrtf(c->knots[i].area / area);
    }
}

// It's darker inside the crown. Only the thick branches have the color of the trunk.
static pipe_point_t wood_point(const crown_t* c, const knot_t* k, float radius) {
    const float t = k->radius > 0.35f * c->s->trunk ? 0.99f : 1.0f;
    return (pipe_point_t){ k->pos, radius, bark_tint(c->s, mix(0.25f, 0.9f, crown_light(c->s, k->pos)), t) };
}

// In the distance, the thin branches are hidden by the leaves. This isn't true for the ones below the crown of a tree
// in the open.
static float thinnest_branch(const crown_t* c) {
    const bool hidden = c->s->crown_start > 0.45f;
    return c->lod == 0 ? 0.010f : (hidden ? fmaxf(0.035f, 0.15f * c->s->trunk) : 0.024f);
}

static void draw_branches(crown_t* c, int first) {
    const float thin = thinnest_branch(c);
    c->m->material = (uint8_t)c->s->bark;
    for (int i = first; i < c->num_knots; i++) {
        const knot_t* k = &c->knots[i];
        const knot_t* parent = k->parent >= 0 ? &c->knots[k->parent] : 0;
        if ((parent && k->parent >= first && parent->next == i) || k->radius < thin) {
            continue;
        }
        pipe_point_t points[MESH_MAX_PIPE];
        int num = 0;
        if (parent) {
            // a bit wider where it leaves the other branch
            points[num++] = wood_point(c, parent, fminf(1.4f * k->radius, 0.95f * parent->radius));
        }
        int at = i;
        while (at >= 0 && c->knots[at].radius >= thin && num < MESH_MAX_PIPE) {
            points[num++] = wood_point(c, &c->knots[at], c->knots[at].radius);
            at = c->knots[at].next;
            // every second knot is enough for thin branches, and in the distance
            if ((c->lod > 0 || k->radius < 0.05f) && at >= 0 && c->knots[at].next >= 0) {
                at = c->knots[at].next;
            }
        }
        if (num < 2) {
            continue;
        }
        points[num - 1].radius *= 0.3f;
        const float r = k->radius;
        mesh_pipe(c->m, points, num, c->lod > 0 ? (r > 0.1f ? 4 : 3) : (r > 0.12f ? 7 : (r > 0.05f ? 4 : 3)));
    }
}

static int compare_ends(const void* a, const void* b) {
    const vec3_t *p = a, *q = b;
    const float d = (p->x * p->x + p->z * p->z) - (q->x * q->x + q->z * q->z);
    return d < 0.0f ? -1 : (d > 0.0f ? 1 : 0);
}

// Starts with the trunk and a few large branches. Then each twig grows out of the branch which is the closest one.
static void build_wood(crown_t* c, const vec3_t* trunk, float first) {
    const species_t* s = c->s;
    const bool crooked = s->bark == MATERIAL_OAK || s->bark == MATERIAL_PINE || s->cell == FOLIAGE_THORN;
    const float bend = crooked ? 0.20f : 0.10f;
    // shrubs have many stems instead of a trunk
    const bool shrub = s->crown_start <= 0.05f;
    int start = 0, wood = 0;
    if (shrub) {
        for (int i = 0; i < s->num; i++) {
            const float a = 2.399963f * (float)i, r = 0.05f + 0.03f * (float)i;
            const vec3_t p = vec3(r * cosf(a), -0.1f, r * sinf(a));
            add_knot(c, -1, p, vm_normalize(vec3(0.5f * cosf(a), 1.0f, 0.5f * sinf(a))), 0.0f);
        }
    } else {
        const int num = TRUNK_PARTS * TRUNK_KNOTS;
        for (int i = 0; i <= num; i++) {
            const int part = clampi(i / TRUNK_KNOTS, 0, TRUNK_PARTS - 1);
            const float t = (float)(i - part * TRUNK_KNOTS) / TRUNK_KNOTS;
            const vec3_t p = vm_lerp(trunk[part], trunk[part + 1], t);
            add_knot(c, i - 1, p, UP, 0.0f);
            start = p.y < first ? i : start;
        }
        wood = c->num_knots;
        const int limbs = clampi(s->num / 3, 4, 8);
        for (int i = 0; i < limbs; i++) {
            const float t = ((float)i + 0.3f) / (float)limbs;
            const int from = start + (int)((float)(num - start) * powf(t, 0.8f));
            const float a = 2.399963f * (float)i + rng_range(c->rng, -0.4f, 0.4f);
            const float up = mix(fmaxf(s->rise, 0.25f), 1.25f, t);
            const vec3_t dir = vec3(cosf(a) * cosf(up), sinf(up), sinf(a) * cosf(up)), p = c->knots[from].pos;
            add_branch(c, from, mad3(p, dir, 0.62f * crown_reach(s, p, dir, s->height)), bend, false);
        }
    }
    // from the inside to the outside, so that the outer ones find a branch
    qsort(c->ends, (size_t)c->num_ends, sizeof(vec3_t), compare_ends);
    for (int i = 0; i < c->num_ends; i++) {
        add_branch(c, find_knot(c, c->ends[i], start), c->ends[i], bend, true);
    }
    find_radius(c, s->trunk);
    if (!shrub) {
        pipe_point_t points[FLARE_POINTS + TRUNK_PARTS + 2];
        int num = add_flare(points, s->trunk, bark_tint(s, 1.0f, 0.0f));
        for (int i = 0; i <= TRUNK_PARTS; i++) {
            const float t = (float)i / TRUNK_PARTS;
            const uint32_t tint = bark_tint(s, mix(0.3f, 1.0f, crown_light(s, trunk[i])), 0.99f * t);
            points[num++] = (pipe_point_t){ trunk[i], c->knots[i * TRUNK_KNOTS].radius, tint };
        }
        // the end is hidden in the branch which continues the trunk
        const int next = c->knots[wood - 1].next;
        if (next >= 0) {
            points[num++] = wood_point(c, &c->knots[next], 0.3f * c->knots[next].radius);
        }
        c->m->material = (uint8_t)s->bark;
        add_trunk(c->m, points, num, s->trunk, c->lod == 0 ? 12 : 7);
    }
    draw_branches(c, wood);
}

// A few points of a leaf card. The first one is in the middle.
enum { PART_POINTS = 9 };
typedef struct {
    vec3_t points[PART_POINTS];
    int num;
} part_t;

static bool touches(const part_t* a, const part_t* b, float card) {
    if (vm_length(vm_sub(a->points[0], b->points[0])) > 1.9f * card) {
        return false;
    }
    for (int i = 0; i < a->num; i++) {
        for (int k = 0; k < b->num; k++) {
            if (vm_length(vm_sub(a->points[i], b->points[k])) < 0.42f * card) {
                return true;
            }
        }
    }
    return false;
}

static part_t card_part(const mesh_t* m, int first, int num_verts) {
    vec3_t corners[4];
    for (int i = 0; i < 4; i++) {
        const float* p = m->verts[first + (i < 2 ? i : num_verts - 4 + i)].pos;
        corners[i] = vec3(p[0], p[1], p[2]);
    }
    part_t part = { .num = PART_POINTS };
    for (int i = 0; i < PART_POINTS; i++) {
        // the painted twig doesn't reach the corners
        const int k = (i + 4) % PART_POINTS;
        const float u = 0.5f + 0.35f * (float)(k % 3 - 1), v = 0.5f + 0.35f * (float)(k / 3 - 1);
        part.points[i] = vm_lerp(vm_lerp(corners[0], corners[1], u), vm_lerp(corners[2], corners[3], u), v);
    }
    return part;
}

static bool touches_wood(const crown_t* c, const part_t* part) {
    const float thin = thinnest_branch(c);
    for (int i = 0; i < c->num_knots; i++) {
        const knot_t* k = &c->knots[i];
        if (k->parent < 0 || k->radius < thin) {
            continue;
        }
        const vec3_t start = c->knots[k->parent].pos, dir = vm_sub(k->pos, start);
        for (int j = 0; j < part->num; j++) {
            const vec3_t to = vm_sub(part->points[j], start);
            const float t = sat(vm_dot(to, dir) / fmaxf(vm_dot(dir, dir), 1e-6f));
            if (vm_length(vm_sub(to, vm_mul(dir, t))) < 0.28f * c->s->card) {
                return true;
            }
        }
    }
    return false;
}

// Some branches are too thin to be drawn. When the other leaves around the end of such a branch are missing too, the
// last ones would float in the air. This removes groups of a few cards which don't touch the rest of the tree, larger
// ones look like a part of the crown. The leaves are at the start of the mesh, with 'num_indices'.
static void drop_loose_leaves(crown_t* c, int num_indices) {
    enum { MAX_GROUP = 8 };
    mesh_t* m = c->m;
    const int segs = c->lod == 0 ? 2 : 1, card_verts = 2 * (segs + 1), card_indices = 6 * segs;
    const int num = num_indices / card_indices;
    part_t* parts = malloc((size_t)num * sizeof(part_t));
    int* group = malloc((size_t)num * sizeof(int));     // the cards, one group after the other
    bool* found = calloc((size_t)num, sizeof(bool));
    bool* loose = calloc((size_t)num, sizeof(bool));
    for (int i = 0; i < num; i++) {
        parts[i] = card_part(m, i * card_verts, card_verts);
    }
    for (int i = 0, end = 0; i < num; i++) {
        if (found[i]) {
            continue;
        }
        const int start = end;
        found[i] = true;
        group[end++] = i;
        for (int k = start; k < end; k++) {
            for (int j = 0; j < num; j++) {
                if (!found[j] && touches(&parts[group[k]], &parts[j], c->s->card)) {
                    found[j] = true;
                    group[end++] = j;
                }
            }
        }
        bool is_loose = end - start <= MAX_GROUP;
        for (int k = start; k < end && is_loose; k++) {
            is_loose = !touches_wood(c, &parts[group[k]]);
        }
        for (int k = start; k < end; k++) {
            loose[group[k]] = is_loose;
        }
    }
    int to = 0;
    for (int i = 0; i < m->num_indices; i++) {
        if (i >= num_indices || !loose[i / card_indices]) {
            m->indices[to++] = m->indices[i];
        }
    }
    m->num_indices = to;
    free(loose);
    free(found);
    free(group);
    free(parts);
}

static void build_broadleaf(mesh_t* m, const species_t* s, rng_t* rng, int lod) {
    crown_t* c = calloc(1, sizeof(crown_t));
    c->m = m;
    c->s = s;
    c->rng = rng;
    c->lod = lod;
    const float h = s->height, first = 0.92f * s->crown_start * h, fork = s->fork * h;
    // the trunk is a bit bent
    vec3_t trunk[TRUNK_PARTS + 1];
    const float foot = fminf(FLARE_TOP, 0.2f * h);
    trunk[0] = vec3(0, foot, 0);
    for (int i = 1; i <= TRUNK_PARTS; i++) {
        // straighter in the forest, where all trees grow up to the light
        const float bend = (s->crown_start > 0.45f ? 0.004f : 0.012f) * h;
        trunk[i] = vec3(trunk[i - 1].x + rng_range(rng, -bend, bend), mix(foot, fork, (float)i / TRUNK_PARTS),
                        trunk[i - 1].z + rng_range(rng, -bend, bend));
    }
    for (int i = 0; i < s->num; i++) {
        const float t = ((float)i + 0.5f) / (float)s->num;
        const float y = fminf(mix(first, fork, powf(t, 0.8f)), fork);
        const float k = sat((y - trunk[0].y) / (fork - trunk[0].y)) * TRUNK_PARTS;
        const int seg = clampi((int)k, 0, TRUNK_PARTS - 1);
        const vec3_t p = vm_lerp(trunk[seg], trunk[seg + 1], k - (float)seg);
        // the lower branches are nearly horizontal, the last one continues the trunk
        const float a = 2.399963f * (float)i + rng_range(rng, -0.35f, 0.35f);
        const float up = mix(fmaxf(s->rise, 0.12f), 1.42f, powf(t, 1.15f)) + rng_range(rng, -0.12f, 0.12f);
        const vec3_t dir = vec3(cosf(a) * cosf(up), sinf(up), sinf(a) * cosf(up));
        const float len = crown_reach(s, p, dir, h) * rng_range(rng, 0.78f, 1.0f);
        grow(c, p, dir, fmaxf(len - 0.3f * s->card, 0.6f), 0);
    }
    if (s->cell != FOLIAGE_PINE) {
        // a pine has separate clumps of needles
        fill_holes(c);
    }
    const int num_indices = m->num_indices;
    build_wood(c, trunk, first);
    drop_loose_leaves(c, num_indices);
    free(c);
}

// Draws the outer leaves first. They hide most of the other ones, which are then rejected by the depth test. The
// trunk and the branches are last. The triangles of a card stay together: they share vertices, and the GPU only
// remembers the last few of them.
typedef struct {
    float key;
    int first, num;         // triangles
} card_t;

static int compare_cards(const void* a, const void* b) {
    const card_t *ca = a, *cb = b;
    if (ca->key != cb->key) {
        return ca->key > cb->key ? -1 : 1;
    }
    return ca->first - cb->first;
}

static void sort_from_outside(mesh_t* m, const species_t* s) {
    const int num = m->num_indices / 3;
    const size_t size = (size_t)m->num_indices * sizeof(uint32_t);
    card_t* cards = malloc((size_t)num * sizeof(card_t));
    uint32_t* old = malloc(size);
    memcpy(old, m->indices, size);
    const float bottom = s->crown_start * s->height, half = 0.5f * (s->height - bottom);
    int num_cards = 0;
    uint32_t last = 0;      // vertex of the current card
    for (int i = 0; i < num; i++) {
        const uint32_t* t = &old[3 * i];
        // each card has its own vertices, which are all behind the ones of the previous card
        if (i == 0 || (t[0] > last && t[1] > last && t[2] > last)) {
            cards[num_cards++] = (card_t){ .first = i };
        }
        card_t* card = &cards[num_cards - 1];
        for (int k = 0; k < 3; k++) {
            const vertex_t* v = &m->verts[t[k]];
            const float x = v->pos[0] / s->radius, y = (v->pos[1] - bottom - half) / half, z = v->pos[2] / s->radius;
            card->key += v->color[3] == MESH_FOLIAGE ? x * x + y * y + z * z : -1.0f;
            last = t[k] > last ? t[k] : last;
        }
        card->num++;
    }
    for (int i = 0; i < num_cards; i++) {
        cards[i].key /= 3.0f * (float)cards[i].num;
    }
    qsort(cards, (size_t)num_cards, sizeof(card_t), compare_cards);
    uint32_t* to = m->indices;
    for (int i = 0; i < num_cards; i++) {
        const size_t n = 3 * (size_t)cards[i].num;
        memcpy(to, &old[3 * cards[i].first], n * sizeof(uint32_t));
        to += n;
    }
    free(old);
    free(cards);
}

// Only little light gets below the canopy of a forest, to the trunks and the lower side of the crowns.
static void shade_below_crown(mesh_t* m, const species_t* s) {
    const float bottom = s->crown_start * s->height;
    for (int i = 0; i < m->num_verts; i++) {
        vertex_t* v = &m->verts[i];
        const float light = mix(0.34f, 1.0f, smooth(0.75f * bottom, 0.90f * s->height, v->pos[1]));
        for (int k = 0; k < 3; k++) {
            v->color[k] = (uint8_t)((float)v->color[k] * light + 0.5f);
        }
    }
}

void tree_build(mesh_t* m, tree_variant_t variant, int lod) {
    const species_t* s = species(variant);
    rng_t rng = rng_init(hash_u32((uint32_t)variant * 16 + 3));
    if (variant == TREE_DEAD) {
        build_dead(m, s, &rng, lod);
    } else if (variant == TREE_HOP) {
        build_hop(m, s, &rng, lod);
        sort_from_outside(m, s);
    } else if (s->card > 0.0f) {
        build_broadleaf(m, s, &rng, lod);
        sort_from_outside(m, s);
    } else {
        build_conifer(m, s, &rng, lod);
        sort_from_outside(m, s);
    }
    if (tree_is_from_forest(variant)) {
        shade_below_crown(m, s);
    }
}

// Cut with an axe years ago: a flat notch on one side, a slope from the other one, and a step where it broke. The
// notch is at -x.
void tree_build_stump(mesh_t* m, int lod) {
    enum { MAX_SIDES = 14, ROWS = 4 };
    const int sides = lod == 0 ? MAX_SIDES : 7;
    const float r = TREE_STUMP_RADIUS;
    rng_t rng = rng_init(hash_u32(531));
    static const float heights[ROWS] = { -0.35f, 0.02f, 0.14f, 1.0f }, widths[ROWS] = { 1.9f, 1.55f, 1.18f, 1.0f };
    int idx[ROWS][MAX_SIDES + 1];
    vec3_t rim[MAX_SIDES + 1];
    float bumps[MAX_SIDES];
    for (int i = 0; i < sides; i++) {
        bumps[i] = rng_range(&rng, -1.0f, 1.0f);
    }
    m->material = MATERIAL_OAK;
    m->tint = 0x6C6A64;
    for (int i = 0; i <= sides; i++) {
        const float a = step_angle(i % sides, sides), c = cosf(a), n = sinf(a), bump = bumps[i % sides];
        // the roots are wide at the bottom
        const float root = 0.16f * cosf(5.0f * a + 0.4f);
        for (int k = 0; k < ROWS; k++) {
            const float w = r * (widths[k] + (k < 2 ? root : 0.0f) + 0.05f * bump);
            const float top = 0.24f + 0.09f * sat(1.0f - c) * (c > 0.0f ? 1.0f : 0.2f) + 0.012f * bump;
            const vec3_t pos = vec3(w * c, k == ROWS - 1 ? top : heights[k], w * n);
            idx[k][i] = mesh_vertex(m, &(mesh_vertex_t){
                .pos = pos, .normal = vm_normalize(vec3(c, k < 2 ? 0.5f : 0.1f, n)),
                .uv = vec2(2.0f * (float)i / (float)sides, 1.3f * pos.y), .ao = k < 2 ? 0.6f : 1.0f,
            });
            rim[i] = pos;
        }
    }
    for (int k = 0; k < ROWS - 1; k++) {
        for (int i = 0; i < sides; i++) {
            mesh_triangle(m, idx[k][i], idx[k + 1][i], idx[k + 1][i + 1]);
            mesh_triangle(m, idx[k][i], idx[k + 1][i + 1], idx[k][i + 1]);
        }
    }
    // The wood is grey, with a dark and rotten heart. It has its own small texture coordinates.
    static const float rings[4] = { 1.0f, 0.90f, 0.45f, 0.0f };
    static const uint32_t tints[4] = { 0x3C3830, 0x6E685E, 0x5A5248, 0x332C25 };
    m->material = MATERIAL_BEECH;
    int prev[MAX_SIDES + 1];
    for (int k = 0; k < 4; k++) {
        m->tint = tints[k];
        for (int i = 0; i <= sides; i++) {
            const float x = rim[i].x * rings[k], z = rim[i].z * rings[k];
            const float slope = x < 0.0f ? 0.0f : 0.09f * (1.0f - x / r);
            const vec3_t pos = vec3(x, k == 0 ? rim[i].y : 0.25f + slope, z);
            const int cur = mesh_vertex(m, &(mesh_vertex_t){
                .pos = pos, .normal = vm_normalize(vec3(x < 0.0f ? 0.0f : 0.35f, 1.0f, 0.0f)),
                .uv = vec2(2.6f * x, 2.6f * z), .ao = 1.0f,
            });
            if (k > 0 && i > 0) {
                mesh_triangle(m, prev[i - 1], idx[0][i - 1], cur);
                mesh_triangle(m, prev[i - 1], cur, prev[i]);
            }
            idx[0][i] = cur;
        }
        memcpy(prev, idx[0], sizeof(prev));
    }
    m->tint = 0x808080;
}

const char* tree_name(tree_variant_t variant) {
    static const char* names[NUM_TREE_VARIANTS] = {
        [TREE_SPRUCE] = "spruce", [TREE_FIR] = "fir", [TREE_BEECH] = "beech", [TREE_OAK] = "oak",
        [TREE_LINDEN] = "linden", [TREE_ROWAN] = "rowan", [TREE_APPLE] = "apple tree", [TREE_THORN] = "blackthorn",
        [TREE_HAZEL] = "hazel", [TREE_DEAD] = "dead tree", [TREE_MAPLE] = "maple", [TREE_BIRCH] = "birch",
        [TREE_PINE] = "pine", [TREE_ALDER] = "alder", [TREE_WILLOW] = "crack willow", [TREE_SALLOW] = "goat willow",
        [TREE_ASPEN] = "aspen", [TREE_HOP] = "hops",
    };
    // only the first variant of a species has a name
    while (!names[variant]) {
        variant--;
    }
    return names[variant];
}
