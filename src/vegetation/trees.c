// LLM maintained
#include <stdlib.h>
#include <string.h>
#include "vegetation/trees.h"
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
} species_t;

static const species_t* species(int variant) {
    static const species_t list[NUM_TREE_VARIANTS] = {
        [TREE_SPRUCE + 0] = { FOLIAGE_SPRUCE, 27.0f, 0.12f, 3.5f, 0.32f, MATERIAL_SPRUCE, 190 },
        [TREE_SPRUCE + 1] = { FOLIAGE_SPRUCE, 24.0f, 0.30f, 2.8f, 0.27f, MATERIAL_SPRUCE, 145 },
        [TREE_SPRUCE + 2] = { FOLIAGE_SPRUCE, 14.0f, 0.03f, 2.8f, 0.18f, MATERIAL_SPRUCE, 150 },
        [TREE_FIR + 0] = { FOLIAGE_FIR, 29.0f, 0.34f, 3.9f, 0.40f, MATERIAL_FIR, 120 },
        [TREE_FIR + 1] = { FOLIAGE_FIR, 19.0f, 0.12f, 3.3f, 0.26f, MATERIAL_FIR, 120 },
        [TREE_BEECH + 0] = { FOLIAGE_BEECH, 27.0f, 0.36f, 7.0f, 0.36f, MATERIAL_BEECH, 30,
            1.9f, 0.74f, 0.58f, 0.05f, 0.75f, 0.75f },
        [TREE_BEECH + 1] = { FOLIAGE_BEECH, 20.0f, 0.16f, 7.2f, 0.34f, MATERIAL_BEECH, 32,
            1.8f, 0.62f, 0.46f, 0.05f, 0.45f, 0.75f },
        [TREE_BEECH + 2] = { FOLIAGE_BEECH, 12.0f, 0.12f, 3.6f, 0.14f, MATERIAL_BEECH, 20,
            1.5f, 0.80f, 0.42f, 0.05f, 0.50f, 0.75f },
        [TREE_OAK + 0] = { FOLIAGE_OAK, 19.0f, 0.22f, 7.6f, 0.52f, MATERIAL_OAK, 21, 1.9f, 0.42f, 0.50f, 0, 0.22f },
        [TREE_OAK + 1] = { FOLIAGE_OAK, 17.0f, 0.28f, 5.8f, 0.38f, MATERIAL_OAK, 20, 1.8f, 0.50f, 0.50f, 0, 0.25f },
        [TREE_LINDEN + 0] = { FOLIAGE_LINDEN, 20.0f, 0.15f, 6.4f, 0.48f, MATERIAL_OAK, 28,
            1.9f, 0.62f, 0.36f, 0.1f, 0.30f, 0.2f },
        [TREE_ROWAN + 0] = { FOLIAGE_ROWAN, 9.0f, 0.22f, 2.6f, 0.10f, MATERIAL_BEECH, 10, 1.4f, 0.55f, 0.55f },
        [TREE_APPLE] = { FOLIAGE_APPLE, 6.0f, 0.28f, 2.8f, 0.15f, MATERIAL_SPRUCE, 10, 1.3f, 0.40f, 0.50f },
        [TREE_THORN] = { FOLIAGE_THORN, 3.4f, 0.0f, 2.0f, 0.05f, MATERIAL_SPRUCE, 9, 1.0f, 0.05f, 0.45f },
        [TREE_HAZEL] = { FOLIAGE_HAZEL, 4.2f, 0.02f, 2.2f, 0.05f, MATERIAL_BEECH, 8, 1.3f, 0.06f, 0.60f },
        [TREE_DEAD] = { FOLIAGE_DEAD, 19.0f, 0.15f, 2.4f, 0.25f, MATERIAL_BEECH, 64 },
        [TREE_MAPLE] = { FOLIAGE_MAPLE, 23.0f, 0.26f, 6.0f, 0.36f, MATERIAL_MAPLE, 26,
            1.9f, 0.66f, 0.50f, 0, 0.50f, 0.3f },
        [TREE_BIRCH + 0] = { FOLIAGE_BIRCH, 18.0f, 0.28f, 3.8f, 0.15f, MATERIAL_BIRCH, 24,
            1.5f, 0.86f, 0.42f, 0.5f, 0.55f },
        [TREE_BIRCH + 1] = { FOLIAGE_BIRCH, 12.0f, 0.16f, 2.3f, 0.08f, MATERIAL_BIRCH, 18,
            1.2f, 0.90f, 0.38f, 0.3f, 0.60f },
        [TREE_PINE] = { FOLIAGE_PINE, 20.0f, 0.52f, 3.8f, 0.27f, MATERIAL_PINE, 16,
            1.6f, 0.86f, 0.62f, 0, 0.30f, 0.6f },
        [TREE_ALDER] = { FOLIAGE_ALDER, 14.0f, 0.18f, 2.9f, 0.15f, MATERIAL_SPRUCE, 20,
            1.4f, 0.90f, 0.40f, 0, 0.25f, 0.3f },
        [TREE_WILLOW] = { FOLIAGE_WILLOW, 13.0f, 0.18f, 5.0f, 0.34f, MATERIAL_OAK, 15, 1.7f, 0.36f, 0.50f, 0.4f },
        [TREE_SALLOW] = { FOLIAGE_SALLOW, 5.5f, 0.02f, 2.7f, 0.07f, MATERIAL_ASPEN, 9, 1.3f, 0.07f, 0.58f },
        [TREE_ASPEN] = { FOLIAGE_ASPEN, 19.0f, 0.36f, 3.6f, 0.18f, MATERIAL_ASPEN, 19,
            1.5f, 0.85f, 0.50f, 0.1f, 0.45f },
        [TREE_BOULDER] = { FOLIAGE_DEAD, 1.4f, 0.0f, 1.2f, 1.0f, MATERIAL_ROCK },
        [TREE_LOG] = { FOLIAGE_DEAD, 2.2f, 0.0f, 4.6f, 0.26f, MATERIAL_SPRUCE },
        [TREE_STUMP] = { FOLIAGE_DEAD, 0.8f, 0.0f, 0.6f, 0.25f, MATERIAL_SPRUCE },
    };
    return &list[variant];
}

float tree_extent(int variant) {
    const species_t* s = species(variant);
    return fmaxf(s->height * 1.04f, 2.0f * s->radius + s->card + 0.3f);
}

float tree_trunk(int variant) {
    return species(variant)->trunk;
}

#define UP (vec3(0, 1, 0))

// Some species share a texture, but not the color. 't' is the height, 0 at the ground and 1 in the crown.
static uint32_t bark_tint(const species_t* s, float light, float t) {
    vec3_t c = vec3(1, 1, 1);
    switch (s->cell) {
        // the upper part of a pine is orange
        case FOLIAGE_PINE:
            c = vm_lerp(vec3(0.95f, 0.97f, 1), vec3(1.30f, 0.90f, 0.66f), smooth(0.25f, 0.65f, t));
            break;
        case FOLIAGE_ALDER: c = vec3(0.80f, 0.82f, 0.82f); break;
        case FOLIAGE_WILLOW: c = vec3(1.25f, 1.20f, 1.08f); break;
        case FOLIAGE_SALLOW: c = vec3(0.86f, 0.84f, 0.74f); break;
        case FOLIAGE_LINDEN: c = vec3(1.10f, 1.10f, 1.06f); break;
        case FOLIAGE_ROWAN: c = vec3(0.92f, 0.89f, 0.82f); break;
        case FOLIAGE_HAZEL: c = vec3(0.92f, 0.76f, 0.60f); break;
        case FOLIAGE_THORN: c = vec3(0.62f, 0.58f, 0.54f); break;
        case FOLIAGE_APPLE: c = vec3(1.05f, 1.05f, 1.02f); break;
        // only the trunk and thick branches of a birch are white
        case FOLIAGE_BIRCH: c = t < 1.0f ? c : vec3(0.60f, 0.52f, 0.46f); break;
        default: break;
    }
    const uint32_t r = to_u8(0.5f * light * c.x), g = to_u8(0.5f * light * c.y), b = to_u8(0.5f * light * c.z);
    return r << 16 | g << 8 | b;
}

static vec3_t random_vec(rng_t* rng, float size) {
    return vec3(rng_range(rng, -size, size), rng_range(rng, -size, size), rng_range(rng, -size, size));
}

// lerps to 'b' and normalizes
static vec3_t turn_to(vec3_t a, vec3_t b, float t) {
    return vm_normalize(vm_lerp(a, b, t));
}

// The lower end of a trunk is wider and stands on the roots, this ends 1.2 m above the ground.
#define FLARE_TOP (1.2f)
static void add_flare(mesh_t* m, float r, int sides) {
    static const float y[5] = { -0.8f, 0.0f, 0.25f, 0.6f, FLARE_TOP };
    static const float w[5] = { 2.10f, 1.62f, 1.33f, 1.12f, 1.0f };
    // the same for the whole trunk, otherwise the pattern would break between two parts
    m->around = fmaxf(1.0f, roundf(2.4f * VECMATH_PI * r));
    for (int i = 0; i < 4; i++) {
        mesh_tube(m, vec3(0, y[i], 0), vec3(0, y[i + 1], 0), w[i] * r, w[i + 1] * r, sides, false);
    }
}

//=== conifers =================================================================
typedef struct {
    vec3_t root, out;           // 'out' is horizontal
    float len, width;
    float rise, sag, tip;       // the branch goes up, then down, and the end up again
    float hang;                 // how much the twigs on both sides hang down
    float ao, sway;
} bough_t;

// A branch with the shape of a roof, so it's visible from below, from above, and from the side.
static void add_bough(mesh_t* m, foliage_cell_t cell, const bough_t* b, int segs) {
    const vec3_t side = vec3(-b->out.z, 0.0f, b->out.x);
    const int first = m->num_verts;
    for (int i = 0; i <= segs; i++) {
        const float t = (float)i / (float)segs;
        const float lift = b->rise * t - b->sag * t * t + b->tip * t * t * t;
        const vec3_t p = vm_add(mad3(b->root, b->out, b->len * t), vec3(0.0f, lift * b->len, 0.0f));
        for (int k = -1; k <= 1; k++) {
            const float w = (float)k * b->width;
            const vec3_t q = mad3(p, side, w * cosf(b->hang));
            const vec3_t n = vec3(b->out.x * 0.7f, 0.75f, b->out.z * 0.7f);
            mesh_vertex(m, &(mesh_vertex_t){
                .pos = vec3(q.x, q.y - fabsf(w) * sinf(b->hang), q.z),
                .normal = vm_normalize(mad3(n, side, 0.45f * (float)k)),
                .uv = foliage_uv(cell, 0.5f + 0.5f * (float)k, t),
                .ao = b->ao * mix(0.30f, 1.0f, smooth(0.0f, 0.8f, t)) * (k == 0 ? 1.0f : 0.88f),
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
        const float a = 2.399963f * (float)i + rng_range(rng, -0.4f, 0.4f);
        const float len = s->radius * (1.0f - 0.75f * t) * rng_range(rng, 0.25f, 1.1f);
        const vec3_t from = vec3(0.12f * t, mix(start, 0.97f * h, t), 0.08f * t), out = vec3(cosf(a), 0.0f, sinf(a));
        const vec3_t knee = vm_add(mad3(from, out, 0.55f * len), vec3(0.0f, -0.10f * len, 0.0f));
        const vec3_t end = vm_add(mad3(from, out, len), vec3(0.0f, -rng_range(rng, 0.25f, 0.65f) * len, 0.0f));
        // thicker with less detail, otherwise they would disappear in the distance
        const float r = lod == 0 ? 0.035f : 0.050f;
        mesh_tube(m, from, knee, r, 0.7f * r, 3, false);
        mesh_tube(m, knee, end, 0.7f * r, 0.35f * r, 3, false);
    }
    m->tint = 0x808080;
}

static void build_conifer(mesh_t* m, const species_t* s, rng_t* rng, int lod) {
    const float h = s->height, start = s->crown_start * h;
    const int sides = lod == 0 ? 12 : 6;
    m->material = (uint8_t)s->bark;
    add_flare(m, s->trunk, sides);
    mesh_tube(m, vec3(0, FLARE_TOP, 0), vec3(0, 0.98f * h, 0), s->trunk, 0.06f * s->trunk, sides, false);
    m->around = 0.0f;
    m->material = MESH_FOLIAGE;
    const bool fir = s->cell == FOLIAGE_FIR;
    const int num = lod == 0 ? s->num : s->num * 13 / 20;
    for (int i = 0; i < num; i++) {
        // the upper branches are closer together
        const float t = powf(((float)i + rng_range(rng, 0.0f, 0.9f)) / (float)num, fir ? 0.88f : 0.72f);
        // firs have a flat top
        const float shape = fir ? powf(1.0f - 0.94f * t, 0.55f) : powf(1.0f - 0.97f * t, 0.80f);
        const float a = 2.399963f * (float)i + rng_range(rng, -0.45f, 0.45f);
        // some sides of the crown are less dense, and some branches are too short
        const float side = 1.0f + 0.22f * noise2(cosf(a) + 3.0f, sinf(a) + 6.0f * t + h, 320);
        const float len = 0.35f + s->radius * shape * side * smooth(-0.15f, 0.12f, t) * rng_range(rng, 0.68f, 1.12f);
        const float hang = (fir ? 0.28f : mix(1.15f, 0.85f, t)) * rng_range(rng, 0.8f, 1.2f);
        add_bough(m, s->cell, &(bough_t){
            .root = vec3(0, mix(start, 0.965f * h, t), 0),
            .out = vec3(cosf(a), 0.0f, sinf(a)),
            .len = len,
            .width = len * (lod == 0 ? 0.40f : 0.55f) + (fir ? 0.10f : 0.16f),
            .rise = (fir ? 0.10f + 0.75f * t * t : mix(-0.22f, 0.75f, t * t * t)) + rng_range(rng, -0.10f, 0.10f),
            .sag = fir ? 0.12f * (1.0f - 0.8f * t) : 0.85f * (1.0f - 0.6f * t),
            .tip = (fir ? 0.04f : 0.42f) * (1.0f - 0.6f * t),
            .hang = hang,
            .ao = (0.72f + 0.34f * t) * rng_range(rng, 0.82f, 1.08f),
            .sway = 0.35f * t + 0.1f,
        }, lod == 0 ? 3 : 2);
    }
    // the top
    for (int k = 0; k < 3; k++) {
        const float a = 2.1f * (float)k;
        add_bough(m, s->cell, &(bough_t){
            .root = vec3(0, 0.945f * h, 0), .out = vec3(cosf(a), 0.0f, sinf(a)), .len = 0.20f, .width = 0.24f,
            .rise = 0.055f * h / 0.20f, .hang = 0.3f, .ao = 1.0f, .sway = 0.5f,
        }, 1);
    }
    // dead branches below the crown
    for (int i = 0; i < 9 && lod == 0 && s->crown_start > 0.1f; i++) {
        const float a = 2.4f * (float)i, t = (float)i / 9.0f;
        add_bough(m, FOLIAGE_DEAD, &(bough_t){
            .root = vec3(0, mix(0.35f, 1.05f, t) * start, 0), .out = vec3(cosf(a), 0.0f, sinf(a)),
            .len = 0.45f * s->radius * rng_range(rng, 0.4f, 1.0f), .width = 0.4f, .sag = 0.25f, .hang = 0.2f,
            .ao = 0.8f, .sway = 0.05f,
        }, 1);
    }
}

//=== broadleaf trees ==========================================================
typedef struct {
    mesh_t* m;
    const species_t* s;
    rng_t* rng;                 // used in the same way for all levels of detail
    int lod;
    int num_twigs;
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
static void add_leaves(crown_t* c, vec3_t p, vec3_t dir, vec3_t bunch) {
    const species_t* s = c->s;
    const int id = c->num_twigs++;
    // the numbers must not depend on the level of detail
    rng_t rng = rng_init(hash_u32((uint32_t)id * 31 + (uint32_t)s->cell));
    if (c->lod > 0 && (id % 5) > 1) {
        return;
    }
    // the branches of shrubs are close together, so they need fewer leaves
    if (!has_leaves(s, p) || (s->height < 8.0f && id % 4 == 3)) {
        return;
    }
    const int cards = c->lod == 0 ? 3 - (id & 1) : 2, segs = c->lod == 0 ? 2 : 1;
    const float turn = rng_range(&rng, 0.0f, VECMATH_PI);
    const foliage_shape_t* shape = foliage_shape(s->cell);
    c->m->material = MESH_FOLIAGE;
    for (int k = 0; k < cards; k++) {
        vec3_t d = vm_add(dir, random_vec(&rng, 0.75f));
        d = vm_normalize(vec3(d.x, d.y * (1.0f - 0.8f * s->flat), d.z));
        const vec3_t x = vm_normalize(vm_cross(d, fabsf(d.y) > 0.9f ? vec3(1, 0, 0) : UP)), y = vm_cross(x, d);
        // 'x' is horizontal
        const float a = mix(1.0f, 0.22f, s->flat) * (turn + VECMATH_PI * (float)k / (float)cards);
        const float len = s->card * rng_range(&rng, 0.8f, 1.15f) * (c->lod == 0 ? 1.0f : 1.45f);
        const vec3_t side = vm_add(vm_mul(x, 0.46f * len * cosf(a)), vm_mul(y, 0.46f * len * sinf(a)));
        // the larger cards of the second level end at the same place, otherwise the crown would grow in the transition
        const vec3_t root = mad3(p, d, (c->lod == 0 ? -0.35f : -0.55f) * len);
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

static void add_wood(const crown_t* c, vec3_t a, vec3_t b, float ra, float rb, int depth) {
    if (c->lod > 0 && depth > 1) {
        return;
    }
    c->m->material = (uint8_t)c->s->bark;
    // it's darker inside the crown
    c->m->tint = bark_tint(c->s, mix(0.25f, 0.9f, crown_light(c->s, vm_lerp(a, b, 0.5f))), 1.0f);
    mesh_tube(c->m, a, b, ra, rb, c->lod == 0 ? 7 - 2 * depth : 3, false);
    c->m->tint = 0x808080;
}

static void grow(crown_t* c, vec3_t p, vec3_t dir, float len, float radius, int depth) {
    const int segs = depth == 0 ? 5 : 3;
    const float step = len / (float)segs;
    const vec3_t bunch = mad3(p, dir, 0.55f * len);
    const bool bare = depth > 0 && !has_leaves(c->s, mad3(p, dir, 0.8f * len));
    const int visible = depth == 0 ? (c->lod == 0 ? 4 : 2) : (bare ? 0 : 1);
    for (int i = 0; i < segs; i++) {
        // branches aren't straight, and they grow towards the light
        dir = turn_to(vm_normalize(vm_add(dir, random_vec(c->rng, 0.20f))), UP, depth == 0 ? 0.07f : 0.04f);
        const vec3_t next = mad3(p, dir, step);
        const float r0 = radius * (1.0f - 0.17f * (float)i), r1 = radius * (1.0f - 0.17f * (float)(i + 1));
        if (i < visible) {
            // the rest is hidden by the leaves
            add_wood(c, p, next, r0, i == visible - 1 ? 0.4f * r1 : r1, depth + 1);
        }
        p = next;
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
                grow(c, p, d, fmaxf(l, 0.5f), 0.5f * r1, 1);
            }
        }
        if (depth > 0 || i == segs - 1) {
            add_leaves(c, p, dir, bunch);
        }
    }
}

static void build_broadleaf(mesh_t* m, const species_t* s, rng_t* rng, int lod) {
    crown_t c = { .m = m, .s = s, .rng = rng, .lod = lod };
    const float h = s->height, first = 0.92f * s->crown_start * h, fork = s->fork * h;
    // the trunk is a bit bent
    enum { NUM = 7 };
    vec3_t trunk[NUM + 1];
    const float foot = fminf(FLARE_TOP, 0.2f * h);
    trunk[0] = vec3(0, foot, 0);
    for (int i = 1; i <= NUM; i++) {
        const float bend = 0.012f * h;
        trunk[i] = vec3(trunk[i - 1].x + rng_range(rng, -bend, bend), mix(foot, fork, (float)i / NUM),
                        trunk[i - 1].z + rng_range(rng, -bend, bend));
    }
    const float thin = s->fork > 0.6f ? 0.30f : 0.62f;
    if (s->crown_start > 0.05f) {
        const int sides = lod == 0 ? 12 : 6;
        m->material = (uint8_t)s->bark;
        m->tint = bark_tint(s, 1.0f, 0.0f);
        add_flare(m, s->trunk, sides);
        for (int i = 0; i < NUM; i++) {
            const float r0 = mix(1.0f, thin, (float)i / NUM), r1 = mix(1.0f, thin, (float)(i + 1) / NUM);
            m->tint = bark_tint(s, mix(0.3f, 1.0f, crown_light(s, trunk[i])), (float)i / NUM);
            mesh_tube(m, trunk[i], trunk[i + 1], s->trunk * r0, s->trunk * r1, sides, false);
        }
        m->tint = 0x808080;
        m->around = 0.0f;
    }
    for (int i = 0; i < s->num; i++) {
        const float t = ((float)i + 0.5f) / (float)s->num;
        const float y = fminf(mix(first, fork, powf(t, 0.8f)), fork);
        const float k = sat((y - trunk[0].y) / (fork - trunk[0].y)) * NUM;
        const int seg = clampi((int)k, 0, NUM - 1);
        const vec3_t p = vm_lerp(trunk[seg], trunk[seg + 1], k - (float)seg);
        // the lower branches are nearly horizontal, the last one continues the trunk
        const float a = 2.399963f * (float)i + rng_range(rng, -0.35f, 0.35f);
        const float up = mix(fmaxf(s->rise, 0.12f), 1.42f, powf(t, 1.15f)) + rng_range(rng, -0.12f, 0.12f);
        const vec3_t dir = vec3(cosf(a) * cosf(up), sinf(up), sinf(a) * cosf(up));
        const float len = crown_reach(s, p, dir, h) * rng_range(rng, 0.78f, 1.0f);
        grow(&c, p, dir, fmaxf(len - 0.3f * s->card, 0.6f), s->trunk * mix(0.42f, 0.30f, t), 0);
    }
}

// granite with rounded edges, some moss would be nice
static void build_boulder(mesh_t* m, const species_t* s, int lod) {
    m->material = (uint8_t)s->bark;
    const int rings = lod == 0 ? 9 : 5, segs = lod == 0 ? 14 : 8;
    const int first = m->num_verts;
    for (int j = 0; j <= rings; j++) {
        for (int i = 0; i <= segs; i++) {
            const float a = step_angle(i % segs, segs), b = VECMATH_PI * (-0.25f + 0.75f * (float)j / (float)rings);
            const vec3_t d = vec3(cosf(b) * cosf(a), sinf(b), cosf(b) * sinf(a));
            const float r = 0.95f + 0.22f * noise2(d.x * 1.3f + d.y, d.z * 1.3f + 4.0f, 310) +
                            0.10f * noise2(d.x * 3.0f, d.z * 3.0f + d.y * 2.0f, 311);
            mesh_vertex(m, &(mesh_vertex_t){
                .pos = vec3(d.x * r * s->radius, d.y * r * 0.8f + 0.25f, d.z * r * s->radius * 0.8f),
                .normal = vec3(d.x, d.y * 1.4f, d.z),
                .uv = vec2((float)i / (float)segs * 5.0f, (float)j / (float)rings * 2.5f),
                .ao = mix(0.55f, 1.0f, (float)j / (float)rings),
            });
        }
    }
    for (int j = 0; j < rings; j++) {
        for (int i = 0; i < segs; i++) {
            const int k = first + j * (segs + 1) + i;
            mesh_triangle(m, k, k + segs + 1, k + 1);
            mesh_triangle(m, k + 1, k + segs + 1, k + segs + 2);
        }
    }
}

// a tree which was thrown over by the wind, with roots and broken branches
static void build_log(mesh_t* m, const species_t* s, rng_t* rng, int lod) {
    const int sides = lod == 0 ? 9 : 5;
    const float r = s->trunk, x = s->radius;
    m->material = (uint8_t)s->bark;
    mesh_tube(m, vec3(-x, 0.62f, 0), vec3(-0.6f * x, 0.32f, 0), 1.35f * r, r, sides, false);
    mesh_tube(m, vec3(-0.6f * x, 0.32f, 0), vec3(0.2f * x, 0.20f, 0.1f), r, 0.8f * r, sides, false);
    mesh_tube(m, vec3(0.2f * x, 0.20f, 0.1f), vec3(x, 0.12f, 0), 0.8f * r, 0.45f * r, sides, true);
    m->tint = 0x606060;
    for (int i = 0; i < 9; i++) {
        const float a = 0.7f * (float)i + rng_range(rng, -0.2f, 0.2f), l = rng_range(rng, 0.7f, 1.3f);
        const vec3_t end = vec3(-x - rng_range(rng, 0.0f, 0.35f), 0.62f + l * sinf(a), l * cosf(a));
        mesh_tube(m, vec3(-x + 0.1f, 0.62f, 0), end, 0.16f, 0.03f, lod == 0 ? 5 : 3, false);
    }
    for (int i = 0; i < 8; i++) {
        const float t = 0.15f + 0.1f * (float)i, a = rng_range(rng, 0.2f, 2.9f), l = rng_range(rng, 0.4f, 1.5f);
        const vec3_t from = vec3(mix(-x, x, t), 0.25f, 0);
        const vec3_t to = vec3(from.x + 0.35f * l, 0.25f + l * sinf(a), l * cosf(a));
        mesh_tube(m, from, to, 0.045f, 0.012f, 3, false);
    }
    m->tint = 0x808080;
}

static void build_stump(mesh_t* m, const species_t* s, int lod) {
    const int sides = lod == 0 ? 10 : 6;
    m->material = (uint8_t)s->bark;
    mesh_tube(m, vec3(0, -0.4f, 0), vec3(0, 0.18f, 0), 1.8f * s->trunk, 1.15f * s->trunk, sides, false);
    // the cut is old and grey
    mesh_tube(m, vec3(0, 0.18f, 0), vec3(0.02f, 0.55f, 0), 1.15f * s->trunk, s->trunk, sides, false);
    m->material = MATERIAL_BEECH;
    m->tint = 0x585249;
    mesh_tube(m, vec3(0.02f, 0.54f, 0), vec3(0.02f, 0.55f, 0), s->trunk, s->trunk, sides, true);
    m->tint = 0x808080;
}

// Draws the outer leaves first. They hide most of the other ones, which are then rejected by the depth test. The
// trunk and the branches are last.
typedef struct {
    float key;
    uint32_t index[3];
} sorted_triangle_t;

static int compare_triangles(const void* a, const void* b) {
    const float ka = ((const sorted_triangle_t*)a)->key, kb = ((const sorted_triangle_t*)b)->key;
    return ka > kb ? -1 : (ka < kb ? 1 : 0);
}

static void sort_from_outside(mesh_t* m, const species_t* s) {
    const int num = m->num_indices / 3;
    sorted_triangle_t* list = malloc((size_t)num * sizeof(sorted_triangle_t));
    const float bottom = s->crown_start * s->height, half = 0.5f * (s->height - bottom);
    for (int i = 0; i < num; i++) {
        sorted_triangle_t* t = &list[i];
        memcpy(t->index, &m->indices[3 * i], sizeof(t->index));
        const vertex_t *a = &m->verts[t->index[0]], *b = &m->verts[t->index[1]], *c = &m->verts[t->index[2]];
        const float x = (a->pos[0] + b->pos[0] + c->pos[0]) / (3.0f * s->radius);
        const float y = ((a->pos[1] + b->pos[1] + c->pos[1]) / 3.0f - bottom - half) / half;
        const float z = (a->pos[2] + b->pos[2] + c->pos[2]) / (3.0f * s->radius);
        t->key = a->color[3] == MESH_FOLIAGE ? x * x + y * y + z * z : -1.0f;
    }
    qsort(list, (size_t)num, sizeof(sorted_triangle_t), compare_triangles);
    for (int i = 0; i < num; i++) {
        memcpy(&m->indices[3 * i], list[i].index, sizeof(list[i].index));
    }
    free(list);
}

void tree_build(mesh_t* m, int variant, int lod) {
    const species_t* s = species(variant);
    rng_t rng = rng_init(hash_u32((uint32_t)variant * 16 + 3));
    if (variant == TREE_DEAD) {
        build_dead(m, s, &rng, lod);
    } else if (variant == TREE_BOULDER) {
        build_boulder(m, s, lod);
    } else if (variant == TREE_LOG) {
        build_log(m, s, &rng, lod);
    } else if (variant == TREE_STUMP) {
        build_stump(m, s, lod);
    } else if (s->card > 0.0f) {
        build_broadleaf(m, s, &rng, lod);
        sort_from_outside(m, s);
    } else {
        build_conifer(m, s, &rng, lod);
        sort_from_outside(m, s);
    }
}
