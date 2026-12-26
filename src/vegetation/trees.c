// LLM maintained
#include "vegetation/trees.h"
#include "procgen/foliage.h"
#include "procgen/materials.h"
#include "base/noise.h"
#include "base/rng.h"

typedef struct {
    foliage_cell_t cell;
    float height;           // of the whole tree
    float crown_start;      // where the branches start, relative to the height
    float radius;           // of the crown
    float trunk;            // radius at the ground
    material_t bark;
    int num;                // whorls of a conifer, or bunches of leaves
    float card;             // size of a bunch of leaves
    float round;            // shape of the crown: 0 is wide at the top, 1 at the bottom
} species_t;

static const species_t* species(int variant) {
    static const species_t list[NUM_TREE_VARIANTS] = {
        [TREE_SPRUCE + 0] = { FOLIAGE_SPRUCE, 27.0f, 0.10f, 3.7f, 0.34f, MATERIAL_BARK, 34, 0, 0 },
        [TREE_SPRUCE + 1] = { FOLIAGE_SPRUCE, 24.0f, 0.24f, 3.0f, 0.28f, MATERIAL_BARK, 28, 0, 0 },
        [TREE_SPRUCE + 2] = { FOLIAGE_SPRUCE, 15.0f, 0.03f, 3.0f, 0.20f, MATERIAL_BARK, 24, 0, 0 },
        [TREE_FIR + 0] = { FOLIAGE_FIR, 29.0f, 0.28f, 4.0f, 0.42f, MATERIAL_BEECH, 26, 0, 0 },
        [TREE_FIR + 1] = { FOLIAGE_FIR, 19.0f, 0.12f, 3.6f, 0.28f, MATERIAL_BEECH, 22, 0, 0 },
        [TREE_BEECH + 0] = { FOLIAGE_BEECH, 25.0f, 0.34f, 6.2f, 0.42f, MATERIAL_BEECH, 190, 2.9f, 0.4f },
        [TREE_BEECH + 1] = { FOLIAGE_BEECH, 21.0f, 0.22f, 5.6f, 0.36f, MATERIAL_BEECH, 170, 2.7f, 0.5f },
        [TREE_BEECH + 2] = { FOLIAGE_BEECH, 12.0f, 0.14f, 3.6f, 0.18f, MATERIAL_BEECH, 95, 2.2f, 0.6f },
        [TREE_OAK + 0] = { FOLIAGE_OAK, 20.0f, 0.24f, 7.4f, 0.55f, MATERIAL_BARK, 185, 2.8f, 0.3f },
        [TREE_OAK + 1] = { FOLIAGE_OAK, 17.0f, 0.28f, 5.8f, 0.42f, MATERIAL_BARK, 150, 2.7f, 0.4f },
        [TREE_LINDEN + 0] = { FOLIAGE_LINDEN, 19.0f, 0.17f, 6.6f, 0.52f, MATERIAL_BARK, 200, 2.7f, 0.7f },
        [TREE_ROWAN + 0] = { FOLIAGE_ROWAN, 9.0f, 0.22f, 2.9f, 0.13f, MATERIAL_BEECH, 80, 1.9f, 0.4f },
        [TREE_APPLE + 0] = { FOLIAGE_APPLE, 6.2f, 0.28f, 2.9f, 0.17f, MATERIAL_BARK, 85, 1.6f, 0.4f },
        [TREE_APPLE + 1] = { FOLIAGE_APPLE, 7.4f, 0.26f, 2.5f, 0.16f, MATERIAL_BARK, 80, 1.6f, 0.6f },
        [TREE_HAZEL + 0] = { FOLIAGE_HAZEL, 4.2f, 0.02f, 2.3f, 0.05f, MATERIAL_BEECH, 60, 1.7f, 0.5f },
        [TREE_DEAD + 0] = { FOLIAGE_DEAD, 19.0f, 0.15f, 2.0f, 0.27f, MATERIAL_BARK, 14, 0, 0 },
        [TREE_BOULDER] = { FOLIAGE_DEAD, 1.4f, 0.0f, 1.2f, 1.0f, MATERIAL_ROCK, 0, 0, 0 },
    };
    return &list[variant];
}

float tree_extent(int variant) {
    const species_t* s = species(variant);
    return fmaxf(s->height * 1.03f, 2.0f * s->radius + s->card + 0.3f);
}

float tree_trunk(int variant) {
    return species(variant)->trunk;
}

typedef struct {
    vec3_t root, dir, side;     // 'side' is half of the width
    float len, droop;
    float ao_root, ao_tip;
    float sway;
    vec3_t out;                 // for the normal
} card_t;

// a bent rectangle with a twig
static void add_card(mesh_t* m, foliage_cell_t cell, const card_t* c, int segs) {
    int prev[2] = { 0, 0 };
    for (int i = 0; i <= segs; i++) {
        const float t = (float)i / (float)segs;
        vec3_t p = mad3(c->root, c->dir, c->len * t);
        p.y -= c->droop * t * t * c->len;
        const vec3_t n = vm_normalize(mad3(c->out, vec3(0, 1, 0), 0.55f));
        int cur[2];
        for (int k = 0; k < 2; k++) {
            cur[k] = mesh_vertex(m, &(mesh_vertex_t){
                .pos = mad3(p, c->side, k == 0 ? -1.0f : 1.0f),
                .normal = n,
                .uv = foliage_uv(cell, (float)k, t),
                .ao = mix(c->ao_root, c->ao_tip, t),
                .sway = c->sway * (0.4f + 0.6f * t),
            });
        }
        if (i > 0) {
            mesh_triangle(m, prev[0], prev[1], cur[1]);
            mesh_triangle(m, prev[0], cur[1], cur[0]);
        }
        prev[0] = cur[0];
        prev[1] = cur[1];
    }
}

static void add_trunk(mesh_t* m, const species_t* s, vec3_t top, int lod) {
    m->material = (uint8_t)s->bark;
    const int segs = lod == 0 ? 9 : 5;
    const vec3_t foot = vec3(0, 0.05f * s->height, 0);
    // wider at the ground
    mesh_tube(m, vec3(0, -0.8f, 0), vec3(0, 0.35f, 0), 1.75f * s->trunk, 1.25f * s->trunk, segs, false);
    mesh_tube(m, vec3(0, 0.35f, 0), foot, 1.25f * s->trunk, 0.95f * s->trunk, segs, false);
    mesh_tube(m, foot, top, 0.95f * s->trunk, 0.12f * s->trunk, segs, false);
}

static void build_conifer(mesh_t* m, const species_t* s, rng_t* rng, int lod) {
    const float h = s->height, start = s->crown_start * h;
    add_trunk(m, s, vec3(0, 0.99f * h, 0), lod);
    m->material = MESH_FOLIAGE;
    const bool fir = s->cell == FOLIAGE_FIR, dead = s->cell == FOLIAGE_DEAD;
    const int whorls = lod == 0 ? s->num : s->num / 2;
    for (int i = 0; i < whorls; i++) {
        const float t = powf((float)i / (float)whorls, 0.92f);
        const float y = mix(start, 0.985f * h, t);
        // firs have a flat top
        const float shape = fir ? powf(1.0f - 0.92f * t, 0.62f) : powf(1.0f - 0.95f * t, 0.85f);
        const float len = s->radius * shape * smooth(-0.12f, 0.10f, t) + 0.35f;
        const int num = dead ? 3 : (lod == 0 ? (t > 0.85f ? 4 : 6) : 5);
        const float turn = rng_range(rng, 0.0f, 6.28f);
        for (int k = 0; k < num; k++) {
            const float a = turn + step_angle(k, num) + rng_range(rng, -0.25f, 0.25f);
            const float l = len * rng_range(rng, 0.8f, 1.12f) * (lod == 0 ? 1.0f : 1.05f);
            // the lower branches hang down, the upper ones grow upwards
            const float pitch = (fir ? 0.02f : -0.18f) + 0.65f * t * t + rng_range(rng, -0.08f, 0.08f);
            const vec3_t out = vec3(cosf(a), 0.0f, sinf(a));
            const vec3_t dir = vec3(out.x * cosf(pitch), sinf(pitch), out.z * cosf(pitch));
            const vec3_t side = vec3(-out.z, 0.0f, out.x);
            const float width = l * (lod == 0 ? 0.42f : 0.62f) + 0.12f;
            const card_t card = {
                .root = vec3(0, y + rng_range(rng, -0.3f, 0.3f), 0),
                .dir = dir,
                .side = vm_mul(side, width),
                .len = l,
                .droop = fir ? 0.08f : 0.26f * (1.0f - t),
                .ao_root = 0.35f + 0.25f * t,
                .ao_tip = 0.85f + 0.25f * t,
                .sway = 0.35f * t + 0.1f,
                .out = out,
            };
            add_card(m, s->cell, &card, lod == 0 ? 2 : 1);
            if (!dead) {
                // a second one with a different angle, so that the branch is also visible from the side
                card_t hang = card;
                const float tilt = (k & 1) ? 0.95f : -0.95f;
                hang.side =
                    vm_mul(vm_normalize(vec3(side.x * cosf(tilt), sinf(tilt), side.z * cosf(tilt))), width * 0.85f);
                hang.root.y -= 0.06f;
                hang.ao_root *= 0.85f;
                hang.ao_tip *= 0.85f;
                add_card(m, s->cell, &hang, 1);
            }
        }
    }
    if (!dead) {
        // the top
        for (int k = 0; k < 2; k++) {
            const float a = 1.5f * (float)k;
            add_card(m, s->cell, &(card_t){
                .root = vec3(0, 0.93f * h, 0), .dir = vec3(0, 1, 0), .side = vec3(0.32f * cosf(a), 0, 0.32f * sinf(a)),
                .len = 0.085f * h, .ao_root = 0.9f, .ao_tip = 1.1f, .sway = 0.5f, .out = vec3(0.2f, 0.4f, 0.1f),
            }, 1);
        }
    }
}

static void build_broadleaf(mesh_t* m, const species_t* s, rng_t* rng, int lod) {
    const float h = s->height, start = s->crown_start * h;
    const float mid = 0.5f * (start + h), half = 0.5f * (h - start);
    if (s->crown_start > 0.05f) {
        add_trunk(m, s, vec3(0.3f, 0.86f * h, 0.2f), lod);
    }
    // main branches
    enum { NUM_MAIN = 9 };
    vec3_t ends[NUM_MAIN];
    for (int i = 0; i < NUM_MAIN; i++) {
        const float t = (float)i / NUM_MAIN;
        const float a = 2.4f * (float)i + rng_range(rng, -0.4f, 0.4f);
        const float y0 = mix(start, 0.72f * h, t), y1 = fminf(y0 + half * rng_range(rng, 0.45f, 0.75f), 0.93f * h);
        const float r = s->radius * rng_range(rng, 0.6f, 0.8f) * (1.0f - 0.45f * t);
        ends[i] = vec3(r * cosf(a), y1, r * sinf(a));
        const vec3_t root = vec3(0, y0, 0);
        const vec3_t knee = vec3(0.45f * ends[i].x, mix(y0, y1, 0.35f), 0.45f * ends[i].z);
        const float thick = s->trunk * (0.45f - 0.2f * t);
        m->material = (uint8_t)s->bark;
        mesh_tube(m, root, knee, thick, 0.7f * thick, lod == 0 ? 6 : 4, false);
        mesh_tube(m, knee, ends[i], 0.7f * thick, 0.2f * thick, lod == 0 ? 5 : 3, false);
    }
    m->material = MESH_FOLIAGE;
    const int num = lod == 0 ? s->num : s->num * 2 / 5;
    const float size = s->card * (lod == 0 ? 1.0f : 1.45f);
    for (int i = 0; i < num; i++) {
        // evenly distributed directions, most of the leaves are in the outer part of the crown
        const float u = ((float)i + 0.5f) / (float)num;
        const float cy = 1.0f - 2.0f * u, a = 2.399963f * (float)i + rng_range(rng, -0.3f, 0.3f);
        const float ring = sqrtf(fmaxf(0.0f, 1.0f - cy * cy));
        const float lump =
            0.84f + 0.42f * noise2(cosf(a) * ring * 1.6f + 5.0f + s->height, cy * 1.9f + sinf(a) * ring * 1.6f, 300);
        const float dist = ((i % 4) == 0 ? rng_range(rng, 0.35f, 0.7f) : rng_range(rng, 0.8f, 1.0f)) * lump;
        const float wide = 1.0f - s->round * 0.45f * sat(cy) + 0.15f * (1.0f - s->round) * cy;
        const vec3_t dir = vec3(ring * cosf(a), cy, ring * sinf(a));
        const vec3_t p =
            vec3(dir.x * s->radius * dist * wide, mid + dir.y * half * dist * 0.92f, dir.z * s->radius * dist * wide);
        // dark inside and at the bottom
        const float ao = mix(0.42f, 1.08f, smooth(0.35f, 1.0f, dist)) * mix(0.68f, 1.05f, 0.5f + 0.5f * cy);
        const int cards = lod == 0 ? 3 : 2;
        const float turn = rng_range(rng, 0.0f, 3.14f);
        for (int k = 0; k < cards; k++) {
            const float b = turn + VECMATH_PI * (float)k / (float)cards;
            const vec3_t side = vec3(cosf(b), rng_range(rng, -0.35f, 0.35f), sinf(b));
            const vec3_t up = vm_normalize(
                vec3(rng_range(rng, -0.6f, 0.6f) + 0.5f * dir.x, 1.0f, rng_range(rng, -0.6f, 0.6f) + 0.5f * dir.z)
            );
            add_card(
                m, s->cell,
                &(card_t){
                    .root = mad3(p, up, -0.5f * size),
                    .dir = up,
                    .side = vm_mul(side, 0.5f * size),
                    .len = size,
                    .ao_root = ao * 0.85f,
                    .ao_tip = ao,
                    .sway = 0.25f + 0.35f * (0.5f + 0.5f * cy),
                    .out = mad3(
                        dir,
                        vec3(rng_range(rng, -1.0f, 1.0f), rng_range(rng, -1.0f, 1.0f), rng_range(rng, -1.0f, 1.0f)),
                        0.28f
                    ),
                },
                1
            );
        }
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

void tree_build(mesh_t* m, int variant, int lod) {
    const species_t* s = species(variant);
    rng_t rng = rng_init(hash_u32((uint32_t)variant * 16 + 3));
    if (variant == TREE_BOULDER) {
        build_boulder(m, s, lod);
    } else if (s->card > 0.0f) {
        build_broadleaf(m, s, &rng, lod);
    } else {
        build_conifer(m, s, &rng, lod);
    }
}
