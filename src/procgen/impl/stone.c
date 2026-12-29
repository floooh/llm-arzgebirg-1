// LLM maintained
#include "procgen/stone.h"
#include "procgen/materials.h"
#include "base/noise.h"
#include "base/rng.h"

typedef struct {
    float height, radius, solid_radius;
    int num;                // stones in the group
    uint32_t seed;
} shape_t;

static const shape_t shapes[NUM_STONE_VARIANTS] = {
    [STONE_OUTCROP] = { 0.7f, 1.2f, 0.8f, 1, 499 },
    [STONE_LOOSE] = { 0.4f, 0.8f, 0.3f, 5, 515 },
    [STONE_ROUND] = { 0.34f, 0.55f, 0.4f, 1, 547 },
    [STONE_PEBBLES] = { 0.2f, 0.75f, 0.0f, 9, 563 },
};

float stone_height(stone_variant_t variant) {
    return shapes[variant].height;
}

float stone_radius(stone_variant_t variant) {
    return shapes[variant].radius;
}

float stone_solid_radius(stone_variant_t variant) {
    return shapes[variant].solid_radius;
}

bool stone_is_solid(stone_variant_t variant, float scale) {
    // the round ones are in a creek, people use them to get to the other side
    const bool round = variant == STONE_ROUND || variant == STONE_PEBBLES;
    return !round || stone_height(variant) * scale >= 0.5f;
}

// A solid piece of rock: some overlapping blocks around the same center. All of them are cut by the same three
// directions of cracks, one of them is along the layers. Seen from the center, the surface never hides itself, so it's
// a closed surface without gaps.
#define MAX_BLOCKS (5)
#define CUTS (10)
typedef struct {
    vec3_t center, size;        // half size: down the layers, across the layers, along the layers
    vec3_t u, n, v;             // the same directions
    int num_blocks;
    float layer;                // thickness of a layer
    int seed;
    vec3_t normals[MAX_BLOCKS][CUTS];
    float dist[MAX_BLOCKS][CUTS];
} body_t;

static void init_body(body_t* b, rng_t* rng, float dip, float turn) {
    const float c = cosf(turn), s = sinf(turn);
    b->u = vec3(cosf(dip) * c, -sinf(dip), cosf(dip) * s);
    b->n = vec3(sinf(dip) * c, cosf(dip), sinf(dip) * s);
    b->v = vec3(-s, 0.0f, c);
    b->seed = rng_int(rng, 10000);
    for (int k = 0; k < b->num_blocks; k++) {
        for (int i = 0; i < CUTS; i++) {
            // three pairs of planes, and some which cut off the corners
            const float sign = (i & 1) ? -1.0f : 1.0f, wide = rng_range(rng, 0.45f, 1.0f);
            const vec3_t axis = i < 2 ? b->u : (i < 4 ? b->n : b->v);
            if (i < 6) {
                b->normals[k][i] = vm_normalize(vm_add(vm_mul(axis, sign), rng_vec3(rng, 0.16f)));
                b->dist[k][i] = wide * (i < 2 ? b->size.x : (i < 4 ? b->size.y : b->size.z));
            } else {
                const vec3_t d = vm_normalize(rng_vec3(rng, 1.0f));
                const vec3_t e = vec3(
                    vm_dot(d, b->u) * b->size.x, vm_dot(d, b->n) * b->size.y, vm_dot(d, b->v) * b->size.z
                );
                b->normals[k][i] = d;
                b->dist[k][i] = vm_length(e) * rng_range(rng, 0.70f, 1.0f);
            }
        }
    }
}

// the surface in the direction 'd'
static vec3_t body_point(const body_t* b, vec3_t d, float* depth) {
    float far = 0.0f;
    for (int k = 0; k < b->num_blocks; k++) {
        float near = 1e6f;
        for (int i = 0; i < CUTS; i++) {
            const float c = vm_dot(d, b->normals[k][i]);
            if (c > 0.001f) {
                near = fminf(near, b->dist[k][i] / c);
            }
        }
        far = fmaxf(far, near);
    }
    // some layers have weathered more than others
    const float across = far * vm_dot(d, b->n) + 0.02f * noise2(3.0f * d.x + d.y, 3.0f * d.z, 341);
    const int index = (int)floorf(across / b->layer);
    const float edge = 1.0f - fabsf(vm_dot(d, b->n));
    *depth = hash_float(hash2(index, b->seed)) * edge;
    return vm_mul(d, far * (1.0f - 0.20f * *depth));
}

static void add_body_triangle(mesh_t* m, const body_t* b, const vec3_t p[3], const float depth[3]) {
    const vec3_t cross = vm_cross(vm_sub(p[1], p[0]), vm_sub(p[2], p[0]));
    if (vm_length(cross) < 1e-7f) {
        return;
    }
    const vec3_t normal = vm_normalize(cross);
    const bool flat = fabsf(vm_dot(normal, b->n)) > 0.75f;
    int idx[3];
    for (int i = 0; i < 3; i++) {
        const vec3_t q = vm_add(b->center, p[i]);
        idx[i] = mesh_vertex(m, &(mesh_vertex_t){
            .pos = q, .normal = normal,
            // the layers of the texture are parallel to the ones of the rock
            .uv = vm_mul(vec2(vm_dot(p[i], b->v), vm_dot(p[i], flat ? b->u : b->n)), 0.6f),
            .ao = mix(0.45f, 1.0f, smooth(-0.3f, 0.7f, q.y)) * (1.0f - 0.35f * depth[i]),
        });
    }
    mesh_triangle(m, idx[0], idx[1], idx[2]);
}

static void add_body(mesh_t* m, const body_t* b, int rings, int segs) {
    for (int j = 0; j < rings; j++) {
        for (int i = 0; i < segs; i++) {
            vec3_t p[4];
            float depth[4];
            for (int k = 0; k < 4; k++) {
                const float a = step_angle((i + (k & 1)) % segs, segs);
                // the lower part is in the ground
                const float e = VECMATH_PI * (-0.20f + 0.70f * (float)(j + (k >> 1)) / (float)rings);
                p[k] = body_point(b, vec3(cosf(e) * cosf(a), sinf(e), cosf(e) * sinf(a)), &depth[k]);
            }
            add_body_triangle(m, b, (vec3_t[3]){ p[0], p[2], p[1] }, (float[3]){ depth[0], depth[2], depth[1] });
            add_body_triangle(m, b, (vec3_t[3]){ p[1], p[2], p[3] }, (float[3]){ depth[1], depth[2], depth[3] });
        }
    }
}

// 'x' is the direction of the dip
static void build_sharp(mesh_t* m, const shape_t* s, rng_t* rng, bool detail) {
    m->material = MATERIAL_ROCK;
    m->tint = 0x909090;
    const float r = s->radius;
    if (s->num > 1) {
        for (int i = 0; i < s->num; i++) {
            const float a = 2.4f * (float)i, dist = 0.75f * r * sqrtf(((float)i + 0.5f) / (float)s->num);
            const float size = r * rng_range(rng, 0.20f, 0.45f);
            body_t body = {
                .center = vec3(dist * cosf(a), 0.05f * size, dist * sinf(a)),
                .size = vec3(size, 0.55f * size, 0.8f * size), .num_blocks = 1, .layer = 0.05f,
            };
            init_body(&body, rng, rng_range(rng, -0.4f, 0.4f), rng_range(rng, 0.0f, 6.28f));
            add_body(m, &body, detail ? 7 : 4, detail ? 14 : 8);
        }
    } else {
        body_t body = {
            .center = vec3(0.0f, -0.12f * r, 0.0f), .size = vec3(0.85f * r, 0.50f * r, 1.05f * r),
            .num_blocks = MAX_BLOCKS, .layer = 0.08f,
        };
        init_body(&body, rng, 0.50f, 0.0f);
        add_body(m, &body, detail ? 20 : 9, detail ? 40 : 18);
    }
}

// A stone which was rolled around by the water. The sum of the powers is a block with round edges: with a higher POWER,
// they would be sharper.
#define STONE_CUTS (11)
#define STONE_POWER (7.0f)
static void add_stone(mesh_t* m, rng_t* rng, vec3_t center, vec3_t size, int rings, int segs) {
    vec3_t cuts[STONE_CUTS];
    for (int i = 0; i < STONE_CUTS; i++) {
        const float y = 1.0f - 2.0f * ((float)i + 0.5f) / STONE_CUTS, a = 2.4f * (float)i + rng_range(rng, -0.5f, 0.5f);
        const float r = sqrtf(1.0f - y * y) / rng_range(rng, 0.72f, 1.0f);
        cuts[i] = vec3(r * cosf(a), y / rng_range(rng, 0.75f, 1.0f), r * sinf(a));
    }
    // the top is at size.y
    float top = 0.0f;
    for (int i = 0; i < STONE_CUTS; i++) {
        top += powf(fmaxf(cuts[i].y, 0.0f), STONE_POWER);
    }
    size.y *= powf(top, 1.0f / STONE_POWER);
    const float turn = rng_range(rng, 0.0f, 6.28f), c = cosf(turn), s = sinf(turn);
    const int first = m->num_verts;
    for (int j = 0; j <= rings; j++) {
        for (int i = 0; i <= segs; i++) {
            const float a = step_angle(i % segs, segs), e = VECMATH_PI * (-0.28f + 0.78f * (float)j / (float)rings);
            const vec3_t d = vec3(cosf(e) * cosf(a), sinf(e), cosf(e) * sinf(a));
            float sum = 0.0f;
            vec3_t n = vec3(0, 0, 0);
            for (int k = 0; k < STONE_CUTS; k++) {
                const float x = fmaxf(vm_dot(d, cuts[k]), 0.0f), p = powf(x, STONE_POWER - 1.0f);
                sum += p * x;
                n = mad3(n, cuts[k], p);
            }
            const vec3_t p = vm_mul(d, powf(sum, -1.0f / STONE_POWER));
            const vec3_t q = vec3(p.x * size.x, p.y * size.y, p.z * size.z);
            const vec3_t normal = vm_normalize(vec3(n.x / size.x, n.y / size.y, n.z / size.z));
            const vec3_t pos = vec3(center.x + c * q.x - s * q.z, center.y + q.y, center.z + s * q.x + c * q.z);
            mesh_vertex(m, &(mesh_vertex_t){
                .pos = pos,
                .normal = vec3(c * normal.x - s * normal.z, normal.y, s * normal.x + c * normal.z),
                .uv = vec2(0.6f * (pos.x + 0.6f * pos.y), 0.6f * (pos.z - 0.6f * pos.y)),
                // the lower part is wet
                .ao = mix(0.35f, 1.0f, smooth(-0.1f, 0.9f, p.y)),
            });
            if (j > 0 && i > 0) {
                const int v = first + j * (segs + 1) + i, w = v - segs - 1;
                mesh_triangle(m, w - 1, v - 1, w);
                mesh_triangle(m, w, v - 1, v);
            }
        }
    }
}

static void build_round(mesh_t* m, const shape_t* s, rng_t* rng, bool detail) {
    // the texture of plaster, vegetation.glsl makes it darker
    m->material = MATERIAL_PLASTER;
    m->tint = 0x7C7E80;
    const float r = s->radius;
    if (s->num == 1) {
        add_stone(m, rng, vec3(0, 0, 0), vec3(r, 0.62f * r, 0.78f * r), detail ? 10 : 5, detail ? 18 : 9);
        return;
    }
    for (int i = 0; i < s->num; i++) {
        const float a = 2.4f * (float)i, dist = r * sqrtf(((float)i + 0.3f) / (float)s->num);
        const float size = rng_range(rng, 0.08f, 0.20f);
        const vec3_t center = vec3(dist * cosf(a), 0.0f, dist * sinf(a));
        add_stone(m, rng, center, vec3(size, 0.6f * size, 0.8f * size), detail ? 6 : 3, detail ? 10 : 6);
    }
}

void stone_build(mesh_t* m, stone_variant_t variant, bool detail) {
    rng_t rng = rng_init(hash_u32(shapes[variant].seed));
    if (variant == STONE_OUTCROP || variant == STONE_LOOSE) {
        build_sharp(m, &shapes[variant], &rng, detail);
    } else {
        build_round(m, &shapes[variant], &rng, detail);
    }
}

const char* stone_name(stone_variant_t variant) {
    return variant == STONE_OUTCROP || variant == STONE_LOOSE ? "rock" : "stone";
}
