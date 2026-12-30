// LLM maintained
#include "procgen/clutter.h"
#include "procgen/materials.h"
#include "base/noise.h"
#include "base/rng.h"

#define PI2 (6.2831853f)

static int add_vertex(mesh_t* m, vec3_t pos, vec3_t normal, float sway) {
    return mesh_vertex(m, &(mesh_vertex_t){
        .pos = pos, .normal = normal, .uv = vec2(pos.x + pos.y, pos.z), .ao = 1.0f, .sway = sway,
    });
}

//=== grass ====================================================================
// 0xRRGGBB, relative to the color of the ground
static uint32_t grass_tint(rng_t* rng) {
    const int light = rng_int(rng, 40);
    return (uint32_t)((150 + light) << 16 | (160 + light) << 8 | (112 + light / 2));
}

static void grass(mesh_t* m, rng_t* rng, int lod) {
    // the number of parts of a blade, the last one is the tip
    static const int num_parts[CLUTTER_NUM_LODS] = { 3, 2, 1 };
    const int num_blades = 9, parts = num_parts[lod];
    m->material = MESH_PLAIN;
    for (int i = 0; i < num_blades; i++) {
        // all levels of detail use the same random numbers, so they have the same shape
        const float turn = ((float)i + rng_float(rng)) / (float)num_blades * PI2, foot = rng_range(rng, 0.02f, 0.22f);
        const float twist = turn + rng_range(rng, -0.9f, 0.9f), h = rng_range(rng, 0.55f, 1.0f);
        const float bend = rng_range(rng, 0.10f, 0.65f), width = rng_range(rng, 0.016f, 0.026f);
        const vec3_t dir = vec3(cosf(twist), 0.0f, sinf(twist)), across = vec3(-dir.z, 0.0f, dir.x);
        const vec3_t start = vec3(cosf(turn) * foot, 0.0f, sinf(turn) * foot);
        m->tint = grass_tint(rng);
        int last = 0;
        for (int k = 0; k <= parts; k++) {
            const float t = (float)k / (float)parts;
            const float out = bend * t * t * h, slope = 2.0f * bend * t;
            const vec3_t p = vec3(start.x + dir.x * out, h * (t - 0.35f * bend * t * t), start.z + dir.z * out);
            const vec3_t along = vec3(dir.x * slope, 1.0f - 0.35f * slope, dir.z * slope);
            const vec3_t n = vm_normalize(vm_cross(across, along));
            if (k == parts) {
                mesh_triangle(m, last, last + 1, add_vertex(m, p, n, t * t));
                break;
            }
            // a blade is round, not flat
            const vec3_t side = vm_mul(across, 0.5f * width * (1.0f - 0.45f * t));
            const int a = add_vertex(m, vm_sub(p, side), vm_sub(n, vm_mul(across, 0.5f)), t * t);
            add_vertex(m, vm_add(p, side), vm_add(n, vm_mul(across, 0.5f)), t * t);
            if (k > 0) {
                mesh_triangle(m, last, last + 1, a);
                mesh_triangle(m, a, last + 1, a + 1);
            }
            last = a;
        }
    }
}

//=== forest floor =============================================================
// with three sides, the end is a point
static void stick(mesh_t* m, vec3_t a, vec3_t b, float radius) {
    const vec3_t dir = vm_normalize(vm_sub(b, a)), side = vm_normalize(vm_cross(dir, vec3(0.0f, 1.0f, 0.0f)));
    const vec3_t up = vm_cross(side, dir);
    const int first = m->num_verts;
    for (int i = 0; i < 3; i++) {
        const float angle = ((float)i / 3.0f + 0.25f) * PI2;
        const vec3_t n = vm_add(vm_mul(side, cosf(angle)), vm_mul(up, sinf(angle)));
        add_vertex(m, vm_add(a, vm_mul(n, radius)), n, 0.0f);
        add_vertex(m, vm_add(b, vm_mul(n, 0.45f * radius)), n, 0.0f);
    }
    for (int i = 0; i < 3; i++) {
        const int p = first + 2 * i, q = first + 2 * ((i + 1) % 3);
        mesh_triangle(m, p, p + 1, q);
        mesh_triangle(m, q, p + 1, q + 1);
    }
}

static void twig(mesh_t* m, rng_t* rng) {
    static const uint32_t tints[3] = { 0x5C4C3C, 0x6C5E4E, 0x4A3C2E };
    m->material = MESH_PLAIN;
    m->tint = tints[rng_int(rng, COUNTOF(tints))];
    const float radius = rng_range(rng, 0.014f, 0.024f);
    const vec3_t a = vec3(-0.5f, radius, 0.0f), b = vec3(0.5f, 1.5f * radius, rng_range(rng, -0.12f, 0.12f));
    stick(m, a, b, radius);
    // a side twig, some only have a stump of it
    const float t = rng_range(rng, 0.3f, 0.6f), len = rng_range(rng, 0.06f, 0.40f);
    const float z = rng_float(rng) < 0.5f ? -1.0f : 1.0f;
    const vec3_t p = vm_lerp(a, b, t);
    const vec3_t dir = vec3(0.75f, rng_range(rng, 0.05f, 0.30f), 0.65f * z);
    stick(m, p, vm_add(p, vm_mul(dir, len)), 0.6f * radius);
}

static void leaves(mesh_t* m, rng_t* rng, int lod) {
    // beech and maple, from yellow to brown
    static const uint32_t tints[5] = { 0x7A5230, 0x6A4226, 0x86683A, 0x5A3C26, 0x745A3E };
    const int num = 4, corners = lod == 0 ? 6 : 4;
    m->material = MESH_PLAIN;
    for (int i = 0; i < num; i++) {
        const float turn = ((float)i + rng_float(rng)) / (float)num * PI2, dist = rng_range(rng, 0.10f, 0.36f);
        const float spin = rng_float(rng) * PI2, len = rng_range(rng, 0.08f, 0.13f), width = 0.64f * len;
        const vec3_t dir = vec3(cosf(spin), 0.0f, sinf(spin)), across = vec3(-dir.z, 0.0f, dir.x);
        const vec3_t c = vec3(cosf(turn) * dist, rng_range(rng, 0.02f, 0.05f), sinf(turn) * dist);
        // the sides and the ends are higher than the middle, dry leaves curl up
        const float side = rng_range(rng, 0.01f, 0.07f), end = rng_range(rng, 0.00f, 0.05f);
        m->tint = tints[rng_int(rng, COUNTOF(tints))];
        const int mid = add_vertex(m, c, vec3(0.0f, 1.0f, 0.0f), 0.0f);
        for (int k = 0; k < corners; k++) {
            const float a = (float)k / (float)corners * PI2, x = cosf(a) * len, z = sinf(a) * width, s = sinf(a);
            const vec3_t p = vec3(c.x + dir.x * x + across.x * z, c.y + side * s * s + end * (1.0f - s * s),
                                  c.z + dir.z * x + across.z * z);
            const float lean = -6.0f * side * s;
            add_vertex(m, p, vec3(across.x * lean, 1.0f, across.z * lean), 0.0f);
        }
        for (int k = 0; k < corners; k++) {
            mesh_triangle(m, mid, mid + 1 + (k + 1) % corners, mid + 1 + k);
        }
    }
}

static void cone(mesh_t* m, rng_t* rng) {
    const int sides = 4;
    const float r = rng_range(rng, 0.13f, 0.17f), lift = 0.9f * r;
    // along x, from the stalk to the tip
    const struct { float x, r; } rings[2] = { { -0.25f, r }, { 0.22f, 0.85f * r } };
    m->material = MESH_PLAIN;
    m->tint = rng_float(rng) < 0.5f ? 0x6E4A30 : 0x5C3E2A;
    const int first = add_vertex(m, vec3(-0.5f, lift, 0.0f), vec3(-1.0f, 0.0f, 0.0f), 0.0f);
    for (int k = 0; k < 2; k++) {
        for (int i = 0; i < sides; i++) {
            const float angle = ((float)i + 0.5f * (float)k) / (float)sides * PI2;
            const vec3_t n = vec3(0.0f, cosf(angle), sinf(angle));
            add_vertex(m, vm_add(vec3(rings[k].x, lift, 0.0f), vm_mul(n, rings[k].r)), n, 0.0f);
        }
    }
    const int last = add_vertex(m, vec3(0.5f, lift, 0.0f), vec3(1.0f, 0.0f, 0.0f), 0.0f);
    for (int i = 0; i < sides; i++) {
        const int a = first + 1 + i, b = first + 1 + (i + 1) % sides, c = a + sides, d = b + sides;
        mesh_triangle(m, first, a, b);
        mesh_triangle(m, a, c, b);
        mesh_triangle(m, b, c, d);
        mesh_triangle(m, last, d, c);
    }
}

//=== stones ===================================================================
// Only the part above the ground: two rings and the top. 'round' stones share their vertices.
static void stone(mesh_t* m, rng_t* rng, bool round) {
    enum { SIDES = 5, NUM = 2 * SIDES + 1 };
    vec3_t p[NUM];
    const float depth = rng_range(rng, 0.55f, 0.90f), height = rng_range(rng, round ? 0.26f : 0.30f, 0.50f);
    const float rough = round ? 0.07f : 0.22f;
    for (int i = 0; i < SIDES; i++) {
        const float angle = ((float)i + rng_range(rng, -rough, rough)) / (float)SIDES * PI2;
        const vec3_t d = vec3(0.5f * cosf(angle), 0.0f, 0.5f * depth * sinf(angle));
        const float lower = rng_range(rng, 1.0f - rough, 1.0f), upper = lower * rng_range(rng, 0.76f - rough, 0.76f);
        p[i] = vec3(d.x * lower, -0.08f, d.z * lower);
        p[i + SIDES] = vec3(d.x * upper, height * rng_range(rng, 0.84f - rough, 0.84f), d.z * upper);
    }
    p[2 * SIDES] = vec3(rng_range(rng, -rough, rough) * 0.5f, height, rng_range(rng, -rough, rough) * 0.5f);
    int tris[3 * SIDES][3];
    for (int i = 0; i < SIDES; i++) {
        const int k = (i + 1) % SIDES;
        const int a = i + SIDES, b = k + SIDES, parts[3][3] = { { i, a, k }, { k, a, b }, { a, 2 * SIDES, b } };
        for (int j = 0; j < 9; j++) {
            tris[3 * i + j / 3][j % 3] = parts[j / 3][j % 3];
        }
    }
    m->material = MATERIAL_GNEISS;
    m->tint = 0x808080;
    const int first = m->num_verts;
    for (int i = 0; i < NUM && round; i++) {
        const vec3_t n = vec3(p[i].x, p[i].y * 1.6f + 0.02f, p[i].z / (depth * depth));
        add_vertex(m, p[i], n, 0.0f);
    }
    for (int i = 0; i < 3 * SIDES; i++) {
        const int* t = tris[i];
        if (round) {
            mesh_triangle(m, first + t[0], first + t[1], first + t[2]);
            continue;
        }
        const vec3_t d = vm_sub(p[t[1]], p[t[0]]), e = vm_sub(p[t[2]], p[t[0]]), n = vm_normalize(vm_cross(d, e));
        const int a = add_vertex(m, p[t[0]], n, 0.0f), b = add_vertex(m, p[t[1]], n, 0.0f);
        mesh_triangle(m, a, b, add_vertex(m, p[t[2]], n, 0.0f));
    }
}

void clutter_mesh(mesh_t* m, clutter_type_t type, int variant, int lod) {
    rng_t rng = rng_init(hash3((int)type, variant, 811));
    switch (type) {
        case CLUTTER_GRASS: grass(m, &rng, lod); break;
        case CLUTTER_LEAVES: leaves(m, &rng, lod); break;
        // the others only have a few triangles, a simpler one wouldn't be faster
        case CLUTTER_TWIG: twig(m, &rng); break;
        case CLUTTER_CONE: cone(m, &rng); break;
        case CLUTTER_PEBBLE: stone(m, &rng, true); break;
        case CLUTTER_STONE: stone(m, &rng, false); break;
        case NUM_CLUTTER_TYPES: break;
    }
}
