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

static uint32_t tint_scale(uint32_t tint, float scale) {
    uint32_t res = 0;
    for (int shift = 0; shift < 24; shift += 8) {
        res |= (uint32_t)clampi((int)((float)((tint >> shift) & 255) * scale), 0, 255) << shift;
    }
    return res;
}

// a ring around the y axis, returns the first vertex
static int add_ring(mesh_t* m, vec3_t foot, float scale, float y, float radius, float up, int sides) {
    const int first = m->num_verts;
    for (int i = 0; i < sides; i++) {
        const float angle = (float)i / (float)sides * PI2, x = cosf(angle), z = sinf(angle);
        add_vertex(m, vm_add(foot, vm_mul(vec3(x * radius, y, z * radius), scale)), vec3(x, up, z), 0.0f);
    }
    return first;
}

static void connect_rings(mesh_t* m, int lower, int upper, int sides) {
    for (int i = 0; i < sides; i++) {
        const int k = (i + 1) % sides;
        mesh_triangle(m, lower + i, upper + i, lower + k);
        mesh_triangle(m, lower + k, upper + i, upper + k);
    }
}

static void close_ring(mesh_t* m, int ring, int top, int sides) {
    for (int i = 0; i < sides; i++) {
        mesh_triangle(m, ring + i, top, ring + (i + 1) % sides);
    }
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
        const float bend = rng_range(rng, 0.10f, 0.65f), width = rng_range(rng, 0.010f, 0.018f);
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

//=== herbs ====================================================================
// The herbs are species which were found in the Ore Mountains in layers from the Middle Ages, or a little later. See
// "Herbs" in docs/spec/history.md.
#define LEAF_PARTS (5)

typedef struct {
    float len, width;
    float high;                 // of the highest point, it's behind the middle
    float parts[LEAF_PARTS];    // relative width, from the foot to the tip
    uint32_t tint;
} leaf_t;

static void leaf(mesh_t* m, const leaf_t* l, vec3_t foot, float turn, int lod) {
    static const float along[LEAF_PARTS] = { 0.15f, 0.35f, 0.55f, 0.75f, 0.92f };
    const vec3_t dir = vec3(cosf(turn), 0.0f, sinf(turn)), across = vec3(-dir.z, 0.0f, dir.x);
    const vec3_t n = vm_normalize(vec3(-dir.x * l->high, 0.6f * l->len, -dir.z * l->high));
    // it's dark in the middle of the plant
    m->tint = tint_scale(l->tint, 0.7f);
    int last = add_vertex(m, foot, n, 0.0f);
    m->tint = l->tint;
    // from far away only two parts
    const int start = lod == 0 ? 0 : 1, step = lod == 0 ? 1 : 2;
    for (int i = start; i < LEAF_PARTS; i += step) {
        const float t = along[i], bend = 1.0f - t / 0.7f, y = l->high * (1.0f - bend * bend);
        const vec3_t p = vm_add(foot, vm_add(vm_mul(dir, t * l->len), vec3(0.0f, y, 0.0f)));
        const vec3_t side = vm_mul(across, 0.5f * l->width * l->parts[i]);
        const int left = add_vertex(m, vm_sub(p, side), vm_sub(n, vm_mul(across, 0.35f)), 0.3f * y);
        const int right = add_vertex(m, vm_add(p, side), vm_add(n, vm_mul(across, 0.35f)), 0.3f * y);
        if (i == start) {
            mesh_triangle(m, last, left, right);
        } else {
            mesh_triangle(m, last, left, last + 1);
            mesh_triangle(m, last + 1, left, right);
        }
        last = left;
    }
    const vec3_t tip = vm_add(foot, vm_add(vm_mul(dir, l->len), vec3(0.0f, 0.8f * l->high, 0.0f)));
    mesh_triangle(m, last, add_vertex(m, tip, n, 0.3f * l->high), last + 1);
}

// All levels of detail of a plant have the same stems and random numbers, otherwise it would change its shape while the
// player walks towards it. From far away, only some of the leaves are left out, and the others are larger.
static bool is_drawn(int i, int lod) {
    return i % (lod + 1) == 0;
}

static float part_size(int lod) {
    return 1.0f + 0.25f * (float)lod;
}

// one of many small leaves, 'way' goes from the stem to the tip
static void leaflet(mesh_t* m, vec3_t p, vec3_t way, float width, uint32_t tint) {
    const float half = 0.5f * width / sqrtf(way.x * way.x + way.z * way.z + 1e-6f);
    const vec3_t side = vec3(-way.z * half, 0.0f, way.x * half), middle = vm_add(p, vm_mul(way, 0.45f));
    const vec3_t n = vm_normalize(vec3(-0.5f * way.x, 0.6f * vm_length(way), -0.5f * way.z));
    m->tint = tint;
    const int a = add_vertex(m, p, n, 0.3f * p.y), b = add_vertex(m, vm_sub(middle, side), n, 0.3f * p.y);
    const int c = add_vertex(m, vm_add(middle, side), n, 0.3f * p.y);
    mesh_triangle(m, a, b, c);
    mesh_triangle(m, b, add_vertex(m, vm_add(p, way), n, 0.3f * p.y), c);
}

static void stem(mesh_t* m, vec3_t a, vec3_t b, float width, uint32_t tint) {
    const vec3_t side = vec3(0.5f * width, 0.0f, 0.5f * width), n = vec3(0.7f, 0.2f, -0.7f);
    m->tint = tint;
    mesh_triangle(m, add_vertex(m, vm_sub(a, side), n, 0.3f * a.y), add_vertex(m, b, n, 0.3f * b.y),
        add_vertex(m, vm_add(a, side), n, 0.3f * a.y));
}

static uint32_t bloom(rng_t* rng, uint32_t tint, float faded) {
    // it's September, so some of them only have seeds
    return rng_float(rng) < faded ? 0x40362A : tint;
}

// the head of a flower, seen from above it's a disc
static void flower(mesh_t* m, vec3_t p, float radius, float high, int sides, uint32_t edge, uint32_t middle) {
    m->tint = edge;
    const int ring = add_ring(m, p, 1.0f, 0.0f, radius, 1.0f, sides);
    m->tint = middle;
    const int top = add_vertex(m, vm_add(p, vec3(0.0f, high, 0.0f)), vec3(0.0f, 1.0f, 0.0f), 0.3f * p.y);
    close_ring(m, ring, top, sides);
}

// a thin stalk with a long head, 'share' of the length is the head
static void spike(mesh_t* m, vec3_t foot, vec3_t top, float radius, float share, uint32_t stalk, uint32_t head) {
    const vec3_t neck = vm_lerp(top, foot, share), middle = vm_lerp(top, foot, 0.6f * share);
    for (int i = 0; i < 2; i++) {
        const vec3_t side = i == 0 ? vec3(1.0f, 0.0f, 0.0f) : vec3(0.0f, 0.0f, 1.0f), n = vec3(side.z, 0.3f, side.x);
        const vec3_t thin = vm_mul(side, 0.006f), thick = vm_mul(side, radius);
        m->tint = stalk;
        if (i == 0) {
            mesh_triangle(m, add_vertex(m, vm_sub(foot, thin), n, 0.0f), add_vertex(m, neck, n, 0.3f * neck.y),
                add_vertex(m, vm_add(foot, thin), n, 0.0f));
        }
        m->tint = head;
        const int a = add_vertex(m, neck, n, 0.3f * neck.y), b = add_vertex(m, top, n, 0.3f * top.y);
        const int c = add_vertex(m, vm_sub(middle, thick), n, 0.3f * middle.y);
        const int d = add_vertex(m, vm_add(middle, thick), n, 0.3f * middle.y);
        mesh_triangle(m, a, c, d);
        mesh_triangle(m, c, b, d);
    }
}

static vec3_t spike_top(rng_t* rng, float lean, float high) {
    const float turn = rng_float(rng) * PI2;
    return vec3(lean * cosf(turn), high, lean * sinf(turn));
}

// Plantago major: broad leaves with a stalk flat on the ground, and spikes with seeds
static void greater_plantain(mesh_t* m, rng_t* rng, int lod) {
    const vec3_t foot = vec3(0.0f, 0.01f, 0.0f);
    for (int i = 0; i < 9; i++) {
        const float young = (float)i / 9.0f;
        const leaf_t l = {
            .len = (0.5f - 0.2f * young) * rng_range(rng, 0.8f, 1.0f), .width = 0.24f - 0.06f * young,
            .high = 0.05f + 0.12f * young, .parts = { 0.14f, 0.80f, 1.0f, 0.80f, 0.40f },
            .tint = tint_scale(0x2F3A1D, rng_range(rng, 0.85f, 1.1f)),
        };
        leaf(m, &l, foot, 2.4f * (float)i + rng_range(rng, -0.3f, 0.3f), lod);
    }
    for (int i = 0; i < 3; i++) {
        spike(m, foot, spike_top(rng, 0.12f, rng_range(rng, 0.35f, 0.6f)), 0.014f, 0.6f, 0x4A4E2C, 0x54482C);
    }
}

// Polygonum aviculare: thin stems which lie on the ground, with many small leaves
static void knotgrass(mesh_t* m, rng_t* rng, int lod) {
    for (int i = 0; i < 7; i++) {
        float turn = ((float)i + rng_float(rng)) / 7.0f * PI2;
        const float len = rng_range(rng, 0.30f, 0.50f), bend = rng_range(rng, -0.12f, 0.12f);
        vec3_t p = vec3(0.0f, 0.01f, 0.0f);
        for (int k = 0; k < 7; k++) {
            const float part = len / 7.0f, size = 0.085f * part_size(lod) * rng_range(rng, 0.7f, 1.1f);
            const vec3_t dir = vec3(cosf(turn), 0.0f, sinf(turn)), side = vm_mul(vec3(-dir.z, 0.0f, dir.x), 0.006f);
            const vec3_t next = vm_add(p, vm_add(vm_mul(dir, part), vec3(0.0f, 0.008f, 0.0f)));
            const vec3_t up = vec3(0.0f, 1.0f, 0.0f);
            m->tint = 0x5A4C34;
            mesh_triangle(m, add_vertex(m, vm_sub(p, side), up, 0.0f), add_vertex(m, next, up, 0.0f),
                add_vertex(m, vm_add(p, side), up, 0.0f));
            // on both sides in turns
            const float out = turn + ((k & 1) ? 0.8f : -0.8f);
            const vec3_t way = vm_mul(vec3(cosf(out), 0.25f, sinf(out)), size);
            const uint32_t tint = tint_scale(0x38432A, rng_range(rng, 0.85f, 1.15f));
            if (is_drawn(k, lod)) {
                leaflet(m, p, way, 0.34f * size, tint);
            }
            p = next;
            turn += bend;
        }
    }
}

// Plantago lanceolata: long, narrow leaves, and dark heads on thin stalks
static void ribwort_plantain(mesh_t* m, rng_t* rng, int lod) {
    const vec3_t foot = vec3(0.0f, 0.01f, 0.0f);
    for (int i = 0; i < 10; i++) {
        const leaf_t l = {
            .len = rng_range(rng, 0.32f, 0.5f), .width = 0.065f, .high = rng_range(rng, 0.12f, 0.45f),
            .parts = { 0.4f, 0.8f, 1.0f, 0.75f, 0.35f }, .tint = tint_scale(0x2E3A1E, rng_range(rng, 0.8f, 1.1f)),
        };
        leaf(m, &l, foot, 2.4f * (float)i + rng_range(rng, -0.3f, 0.3f), lod);
    }
    for (int i = 0; i < 4; i++) {
        spike(m, foot, spike_top(rng, 0.3f, rng_range(rng, 0.7f, 1.0f)), 0.020f, 0.10f, 0x4C522E, 0x3A2C1E);
    }
}

// Rumex obtusifolius: large leaves, in late summer with a rust-brown stalk full of seeds
static void broad_leaved_dock(mesh_t* m, rng_t* rng, int lod) {
    const vec3_t foot = vec3(0.0f, 0.01f, 0.0f);
    for (int i = 0; i < 6; i++) {
        const leaf_t l = {
            .len = rng_range(rng, 0.36f, 0.5f), .width = rng_range(rng, 0.13f, 0.18f),
            .high = rng_range(rng, 0.10f, 0.32f), .parts = { 0.3f, 0.95f, 1.0f, 0.8f, 0.4f },
            // the old ones turn red
            .tint = tint_scale(i == 0 ? 0x40291A : 0x2F3B1E, rng_range(rng, 0.85f, 1.1f)),
        };
        leaf(m, &l, foot, 2.4f * (float)i + rng_range(rng, -0.3f, 0.3f), lod);
    }
    const vec3_t top = spike_top(rng, 0.08f, 1.0f);
    spike(m, foot, top, 0.045f, 0.6f, 0x3C2C1E, 0x3A2418);
    for (int i = 0; i < 4; i++) {
        const vec3_t start = vm_mul(top, 0.35f + 0.12f * (float)i), way = spike_top(rng, 0.10f, 0.20f);
        spike(m, start, vm_add(start, way), 0.022f, 0.8f, 0x3C2C1E, 0x3E2719);
    }
}

// Cirsium arvense: leaves with spines all along the stem
static void creeping_thistle(mesh_t* m, rng_t* rng, int lod) {
    const vec3_t top = spike_top(rng, 0.06f, 0.85f);
    for (int i = 0; i < 11; i++) {
        const float t = (float)i / 11.0f;
        const leaf_t l = {
            .len = 0.40f - 0.22f * t, .width = 0.17f - 0.07f * t, .high = 0.06f + 0.08f * t,
            .parts = { 0.35f, 1.0f, 0.40f, 0.85f, 0.15f }, .tint = tint_scale(0x313C28, rng_range(rng, 0.85f, 1.1f)),
        };
        leaf(m, &l, vm_mul(top, t), 2.4f * (float)i + rng_range(rng, -0.3f, 0.3f), lod);
    }
    spike(m, vec3(0.0f, 0.0f, 0.0f), top, 0.018f, 0.07f, 0x343E28, 0x54384E);
    for (int i = 0; i < 2; i++) {
        const vec3_t start = vm_mul(top, 0.75f + 0.1f * (float)i);
        // one of them already has seeds
        const uint32_t head = i == 0 ? 0x5E584C : 0x54384E;
        spike(m, start, vm_add(start, spike_top(rng, 0.10f, 0.16f)), 0.016f, 0.35f, 0x343E28, head);
    }
}

// Rumex acetosella: small, on poor soil. Leaves like spears, and thin red stalks
static void sheeps_sorrel(mesh_t* m, rng_t* rng, int lod) {
    for (int i = 0; i < 9; i++) {
        const vec3_t foot = spike_top(rng, rng_range(rng, 0.0f, 0.16f), 0.01f);
        const leaf_t l = {
            .len = rng_range(rng, 0.22f, 0.36f), .width = 0.09f, .high = rng_range(rng, 0.06f, 0.24f),
            .parts = { 0.12f, 1.0f, 0.50f, 0.45f, 0.25f },
            .tint = tint_scale(i % 3 == 0 ? 0x3E281B : 0x343C20, rng_range(rng, 0.85f, 1.1f)),
        };
        leaf(m, &l, foot, 2.4f * (float)i + rng_range(rng, -0.3f, 0.3f), lod);
    }
    for (int i = 0; i < 5; i++) {
        const vec3_t foot = spike_top(rng, 0.10f, 0.0f), way = spike_top(rng, 0.12f, rng_range(rng, 0.6f, 1.0f));
        spike(m, foot, vm_add(foot, way), 0.018f, 0.5f, 0x40261C, 0x45291E);
    }
}

// The stems of a high plant start close to each other, and lean to the outside.
static vec3_t stem_top(rng_t* rng, int i, int num, float lean, float high) {
    const float turn = ((float)i + rng_range(rng, 0.2f, 0.8f)) / (float)num * PI2;
    return vec3(lean * cosf(turn), high * rng_range(rng, 0.75f, 1.0f), lean * sinf(turn));
}

// Urtica dioica: pairs of leaves, each one is turned by 90 degrees to the one below it
static void stinging_nettle(mesh_t* m, rng_t* rng, int lod) {
    const int num = 6, num_pairs = 7;
    for (int i = 0; i < num; i++) {
        const vec3_t top = stem_top(rng, i, num, 0.22f, 1.0f), foot = vm_mul(vec3(top.x, 0.0f, top.z), 0.4f);
        const float turn = rng_float(rng) * PI2;
        stem(m, foot, top, 0.012f, 0x2C3420);
        for (int k = 0; k < 2 * num_pairs; k++) {
            const float t = 0.22f + 0.78f * (float)(k / 2) / (float)(num_pairs - 1);
            const float angle = turn + 0.25f * PI2 * (float)(k / 2) + 0.5f * PI2 * (float)(k & 1);
            const float len = 0.17f * part_size(lod) * (1.15f - 0.65f * t);
            const vec3_t way = vm_mul(vec3(cosf(angle), -0.35f, sinf(angle)), len);
            const uint32_t tint = tint_scale(0x28361C, rng_range(rng, 0.8f, 1.15f));
            if (is_drawn(k / 2, lod)) {
                leaflet(m, vm_lerp(foot, top, t), way, 0.55f * len, tint);
            }
        }
    }
}

// Artemisia vulgaris: dark red stems, narrow leaves, and many tiny grey flowers at the top
static void mugwort(mesh_t* m, rng_t* rng, int lod) {
    const int num = 6, num_leaves = 18;
    for (int i = 0; i < num; i++) {
        const vec3_t top = stem_top(rng, i, num, 0.24f, 1.0f), foot = vm_mul(vec3(top.x, 0.0f, top.z), 0.3f);
        spike(m, foot, top, 0.008f, 0.30f, 0x38281E, 0x4A4A38);
        for (int k = 0; k < num_leaves; k++) {
            const float t = 0.12f + 0.80f * (float)k / (float)num_leaves, angle = 2.4f * (float)k + (float)i;
            const float len = 0.20f - 0.13f * t;
            const vec3_t p = vm_lerp(foot, top, t);
            const bool twig = t > 0.55f;
            const vec3_t way = vm_mul(vec3(cosf(angle), twig ? 0.9f : 0.3f, sinf(angle)), len);
            if (is_drawn(k, lod)) {
                leaflet(m, p, way, 0.26f * part_size(lod) * len, twig ? 0x4A4A38 : 0x2C3622);
            }
        }
    }
}

// Arctium minus: very large leaves, and burs. The greater one only grows below 500 m
static void lesser_burdock(mesh_t* m, rng_t* rng, int lod) {
    const vec3_t foot = vec3(0.0f, 0.02f, 0.0f), top = spike_top(rng, 0.10f, 0.95f);
    for (int i = 0; i < 6; i++) {
        const leaf_t l = {
            .len = rng_range(rng, 0.42f, 0.60f), .width = rng_range(rng, 0.26f, 0.34f),
            .high = rng_range(rng, 0.14f, 0.36f), .parts = { 0.12f, 0.85f, 1.0f, 0.75f, 0.35f },
            .tint = tint_scale(0x323C22, rng_range(rng, 0.85f, 1.1f)),
        };
        leaf(m, &l, foot, 2.4f * (float)i + rng_range(rng, -0.3f, 0.3f), lod);
    }
    stem(m, foot, top, 0.030f, 0x3A3022);
    for (int i = 0; i < 6; i++) {
        const vec3_t start = vm_mul(top, 0.35f + 0.10f * (float)i);
        const vec3_t way = spike_top(rng, 0.20f - 0.02f * (float)i, 0.14f);
        const vec3_t end = vm_add(start, way);
        stem(m, start, end, 0.012f, 0x3A3022);
        leaflet(m, start, vm_mul(vec3(-way.x, 0.03f, -way.z), 0.9f), 0.10f, 0x323C22);
        for (int k = 0; k < 2; k++) {
            const vec3_t p = vm_lerp(end, start, 0.35f * (float)k);
            flower(m, p, 0.026f, 0.036f, 4, 0x3C3424, i & 1 ? 0x5E3450 : 0x44382A);
        }
    }
}

// Tanacetum vulgare: leaves like a feather, and flat groups of yellow buttons
static void tansy(mesh_t* m, rng_t* rng, int lod) {
    const int num = 6, num_leaves = 10, num_heads = 13;
    for (int i = 0; i < num; i++) {
        const vec3_t top = stem_top(rng, i, num, 0.26f, 0.95f), foot = vm_mul(vec3(top.x, 0.0f, top.z), 0.35f);
        stem(m, foot, top, 0.014f, 0x323620);
        for (int k = 0; k < num_leaves; k++) {
            const float t = 0.10f + 0.75f * (float)k / (float)num_leaves, angle = 2.4f * (float)k + (float)i;
            const float len = 0.22f - 0.13f * t;
            const vec3_t way = vm_mul(vec3(cosf(angle), 0.35f, sinf(angle)), len);
            const uint32_t tint = tint_scale(0x2A361A, rng_range(rng, 0.8f, 1.15f));
            if (is_drawn(k, lod)) {
                leaflet(m, vm_lerp(foot, top, t), way, 0.42f * part_size(lod) * len, tint);
            }
        }
        const uint32_t head = bloom(rng, 0x7E6212, 0.35f);
        for (int k = 0; k < num_heads; k++) {
            const float angle = 2.4f * (float)k, dist = 0.105f * sqrtf((float)k / (float)num_heads);
            const vec3_t p = vm_add(top, vec3(dist * cosf(angle), rng_range(rng, -0.012f, 0.012f), dist * sinf(angle)));
            if (is_drawn(k, lod)) {
                flower(m, p, 0.016f * part_size(lod), 0.012f, lod == 0 ? 5 : 4, head, head);
            }
        }
    }
}

// Linaria vulgaris: narrow leaves, and pale yellow flowers, the lowest ones already have seeds
static void toadflax(mesh_t* m, rng_t* rng, int lod) {
    const int num = 7, num_leaves = 10, num_flowers = 8;
    for (int i = 0; i < num; i++) {
        const vec3_t top = stem_top(rng, i, num, 0.20f, 0.60f), foot = vm_mul(vec3(top.x, 0.0f, top.z), 0.5f);
        stem(m, foot, top, 0.010f, 0x344028);
        for (int k = 0; k < num_leaves; k++) {
            const float t = 0.08f + 0.60f * (float)k / (float)num_leaves, angle = 2.4f * (float)k + (float)i;
            const vec3_t way = vm_mul(vec3(cosf(angle), 0.8f, sinf(angle)), 0.070f);
            if (is_drawn(k, lod)) {
                leaflet(m, vm_lerp(foot, top, t), way, 0.012f * part_size(lod), 0x34422A);
            }
        }
        for (int k = 0; k < num_flowers; k++) {
            const float t = 0.70f + 0.30f * (float)k / (float)num_flowers, angle = 2.4f * (float)k;
            const vec3_t way = vm_mul(vec3(cosf(angle), 0.55f, sinf(angle)), 0.055f - 0.09f * (t - 0.70f));
            leaflet(m, vm_lerp(foot, top, t), way, 0.026f, k < 3 ? 0x3A4028 : 0x8E8448);
        }
    }
}

// Knautia arvensis: lilac heads on long thin stalks, only a few leaves at the ground
static void field_scabious(mesh_t* m, rng_t* rng, int lod) {
    const int num = 7;
    for (int i = 0; i < 7; i++) {
        const leaf_t l = {
            .len = rng_range(rng, 0.18f, 0.28f), .width = 0.060f, .high = rng_range(rng, 0.05f, 0.14f),
            .parts = { 0.5f, 1.0f, 0.6f, 0.8f, 0.4f }, .tint = tint_scale(0x323E22, rng_range(rng, 0.85f, 1.1f)),
        };
        leaf(m, &l, vec3(0.0f, 0.01f, 0.0f), 2.4f * (float)i, lod);
    }
    for (int i = 0; i < num; i++) {
        const vec3_t top = stem_top(rng, i, num, 0.24f, 0.80f), foot = vm_mul(vec3(top.x, 0.0f, top.z), 0.2f);
        stem(m, foot, top, 0.009f, 0x3A4428);
        const vec3_t way = vm_mul(vec3(-top.z, 0.10f, top.x), 0.45f);
        leaflet(m, vm_lerp(foot, top, 0.4f), way, 0.018f, 0x323E22);
        const uint32_t head = bloom(rng, 0x6C6088, 0.4f);
        flower(m, top, 0.025f, 0.014f, lod == 0 ? 7 : 5, head, head);
    }
}

// Leontodon autumnalis: a rosette like a small dandelion, and yellow heads on branched stalks
static void autumn_hawkbit(mesh_t* m, rng_t* rng, int lod) {
    const int num = 8;
    for (int i = 0; i < 8; i++) {
        const leaf_t l = {
            .len = rng_range(rng, 0.14f, 0.22f), .width = 0.042f, .high = rng_range(rng, 0.02f, 0.05f),
            .parts = { 0.3f, 0.7f, 0.4f, 1.0f, 0.5f }, .tint = tint_scale(0x303C1E, rng_range(rng, 0.85f, 1.1f)),
        };
        leaf(m, &l, vec3(0.0f, 0.01f, 0.0f), 2.4f * (float)i, lod);
    }
    for (int i = 0; i < num; i++) {
        const vec3_t top = stem_top(rng, i, num, 0.20f, 0.45f), foot = vec3(0.0f, 0.01f, 0.0f);
        stem(m, foot, top, 0.008f, 0x3A4426);
        const uint32_t head = bloom(rng, 0x8A6C14, 0.3f);
        flower(m, top, 0.021f, 0.007f, lod == 0 ? 7 : 5, head, head);
    }
}

static void path_herb(mesh_t* m, rng_t* rng, int variant, int lod) {
    m->material = MESH_PLAIN;
    if ((variant & 1) == 0) {
        greater_plantain(m, rng, lod);
    } else {
        knotgrass(m, rng, lod);
    }
}

static void field_herb(mesh_t* m, rng_t* rng, int variant, int lod) {
    m->material = MESH_PLAIN;
    switch (variant) {
        case 0: ribwort_plantain(m, rng, lod); break;
        case 1: broad_leaved_dock(m, rng, lod); break;
        case 2: creeping_thistle(m, rng, lod); break;
        default: sheeps_sorrel(m, rng, lod); break;
    }
}

static void verge_herb(mesh_t* m, rng_t* rng, int variant, int lod) {
    m->material = MESH_PLAIN;
    switch (variant) {
        case 0: stinging_nettle(m, rng, lod); break;
        case 1: mugwort(m, rng, lod); break;
        case 2: lesser_burdock(m, rng, lod); break;
        default: creeping_thistle(m, rng, lod); break;
    }
}

static void verge_flower(mesh_t* m, rng_t* rng, int variant, int lod) {
    m->material = MESH_PLAIN;
    switch (variant) {
        case 0: tansy(m, rng, lod); break;
        case 1: toadflax(m, rng, lod); break;
        case 2: field_scabious(m, rng, lod); break;
        default: autumn_hawkbit(m, rng, lod); break;
    }
}

//=== fields and roads =========================================================
static void stubble(mesh_t* m, rng_t* rng) {
    static const uint32_t tints[3] = { 0x948256, 0x82724C, 0x9E8D62 };
    m->material = MESH_PLAIN;
    for (int i = 0; i < 8; i++) {
        const float turn = rng_float(rng) * PI2, dist = 0.42f * sqrtf(rng_float(rng)), twist = rng_float(rng) * PI2;
        const vec3_t foot = vec3(dist * cosf(turn), 0.0f, dist * sinf(turn));
        const vec3_t top = vm_add(foot, vec3(rng_range(rng, -0.2f, 0.2f), rng_range(rng, 0.6f, 1.0f),
            rng_range(rng, -0.2f, 0.2f)));
        // it's cut, so it has the same width at both ends
        const vec3_t side = vm_mul(vec3(cosf(twist), 0.0f, sinf(twist)), 0.018f), n = vec3(-side.z, 0.01f, side.x);
        m->tint = tints[i % (int)COUNTOF(tints)];
        const int a = add_vertex(m, vm_sub(foot, side), n, 0.0f), b = add_vertex(m, vm_add(foot, side), n, 0.0f);
        const int c = add_vertex(m, vm_sub(top, side), n, 0.0f), d = add_vertex(m, vm_add(top, side), n, 0.0f);
        mesh_triangle(m, a, b, c);
        mesh_triangle(m, c, b, d);
    }
}

static void straw(mesh_t* m, rng_t* rng) {
    static const uint32_t tints[3] = { 0x86754F, 0x766748, 0x64573E };
    m->material = MESH_PLAIN;
    for (int i = 0; i < 16; i++) {
        const float turn = rng_float(rng) * PI2, dist = 0.5f * rng_float(rng), spin = rng_float(rng) * PI2;
        const vec3_t middle = vec3(dist * cosf(turn), rng_range(rng, 0.025f, 0.05f), dist * sinf(turn));
        const float len = rng_range(rng, 0.04f, 0.20f);
        const vec3_t half = vm_mul(vec3(cosf(spin), rng_range(rng, -0.06f, 0.06f), sinf(spin)), len);
        const vec3_t side = vm_mul(vm_normalize(vec3(-half.z, 0.0f, half.x)), 0.005f), n = vec3(0.0f, 1.0f, 0.0f);
        m->tint = tints[i % (int)COUNTOF(tints)];
        const int a = add_vertex(m, vm_sub(vm_sub(middle, half), side), n, 0.0f);
        const int b = add_vertex(m, vm_add(vm_sub(middle, half), side), n, 0.0f);
        const int c = add_vertex(m, vm_sub(vm_add(middle, half), side), n, 0.0f);
        const int d = add_vertex(m, vm_add(vm_add(middle, half), side), n, 0.0f);
        mesh_triangle(m, a, b, c);
        mesh_triangle(m, c, b, d);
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

// a crooked branch with side branches, on some of them grows moss
static void branch(mesh_t* m, rng_t* rng, int variant) {
    enum { NUM_RINGS = 5, SIDES = 4 };
    static const uint32_t tints[CLUTTER_NUM_VARIANTS] = { 0xB0A89C, 0x8C8276, 0xC4BCB0, 0x9C9082 };
    const float radius = rng_range(rng, 0.022f, 0.038f);
    const bool mossy = (variant & 1) == 1;
    vec3_t points[NUM_RINGS];
    m->material = MATERIAL_OAK;
    float z = 0.0f;
    int last = 0;
    for (int i = 0; i < NUM_RINGS; i++) {
        const float t = (float)i / (float)(NUM_RINGS - 1), r = radius * (1.0f - 0.75f * t);
        z += i > 0 ? rng_range(rng, -0.07f, 0.07f) : 0.0f;
        // it only touches the ground at some places
        points[i] = vec3(t - 0.5f, 0.8f * r + (i & 1) * rng_range(rng, 0.0f, 0.03f), z);
        const int first = m->num_verts;
        for (int k = 0; k < SIDES; k++) {
            const float angle = (float)k / (float)SIDES * PI2;
            const vec3_t n = vec3(0.0f, cosf(angle), sinf(angle));
            m->tint = mossy && k == 0 && i < NUM_RINGS - 1 ? 0x84983C : tints[variant];
            add_vertex(m, vm_add(points[i], vm_mul(n, r)), n, 0.0f);
        }
        for (int k = 0; k < SIDES && i > 0; k++) {
            const int next = (k + 1) % SIDES;
            mesh_triangle(m, last + k, first + k, last + next);
            mesh_triangle(m, last + next, first + k, first + next);
        }
        last = first;
    }
    m->tint = tints[variant];
    for (int i = 1; i < NUM_RINGS - 1; i++) {
        const float side = (i & 1) == 0 ? 1.0f : -1.0f, len = rng_range(rng, 0.10f, 0.34f) * (1.2f - 0.25f * (float)i);
        const vec3_t dir = vec3(rng_range(rng, 0.5f, 1.0f), rng_range(rng, -0.02f, 0.45f), side);
        stick(m, points[i], vm_add(points[i], vm_mul(dir, len)), 0.45f * radius);
    }
}

static void leaves(mesh_t* m, rng_t* rng, int lod) {
    // beech and maple, from yellow to brown
    static const uint32_t tints[5] = { 0x7A5230, 0x6A4226, 0x86683A, 0x5A3C26, 0x745A3E };
    const int num = 8;
    m->material = MESH_PLAIN;
    for (int i = 0; i < num; i++) {
        const float turn = ((float)i + rng_float(rng)) / (float)num * PI2, dist = rng_range(rng, 0.08f, 0.50f);
        const float spin = rng_float(rng) * PI2, len = rng_range(rng, 0.08f, 0.13f), width = 0.64f * len;
        const vec3_t dir = vec3(cosf(spin), 0.0f, sinf(spin)), across = vec3(-dir.z, 0.0f, dir.x);
        const vec3_t c = vec3(cosf(turn) * dist, rng_range(rng, 0.02f, 0.05f), sinf(turn) * dist);
        // The sides are higher than the line between the two ends, dry leaves curl up. The flat ones are only in the
        // texture of the ground.
        const float side = rng_range(rng, 0.03f, 0.09f), end = rng_range(rng, 0.00f, 0.10f);
        m->tint = tints[rng_int(rng, COUNTOF(tints))];
        const vec3_t along = vm_mul(dir, len), up = vec3(0.0f, end, 0.0f);
        const int a = add_vertex(m, vm_add(vm_sub(c, along), up), vec3(0.0f, 1.0f, 0.0f), 0.0f);
        const int b = add_vertex(m, vm_add(c, along), vec3(0.0f, 1.0f, 0.0f), 0.0f);
        for (int k = 0; k < 2; k++) {
            const float s = k == 0 ? -1.0f : 1.0f, lean = -6.0f * side * s;
            const vec3_t n = vec3(across.x * lean, 1.0f, across.z * lean);
            const vec3_t p = vm_add(c, vec3(across.x * width * s, side, across.z * width * s));
            // two corners on each side, from far away only one
            const vec3_t half = lod == 0 ? vm_mul(along, 0.45f) : vec3(0.0f, 0.0f, 0.0f);
            const int first = add_vertex(m, vm_sub(p, half), n, 0.0f);
            const int last = lod == 0 ? add_vertex(m, vm_add(p, half), n, 0.0f) : first;
            if (k == 0) {
                mesh_triangle(m, a, b, last);
                if (lod == 0) {
                    mesh_triangle(m, a, last, first);
                }
            } else {
                mesh_triangle(m, a, last, b);
                if (lod == 0) {
                    mesh_triangle(m, a, first, last);
                }
            }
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

//=== mushrooms ================================================================
typedef struct {
    uint32_t cap, stem;
    float radius, stem_radius;      // relative to the height
    float edge, middle;             // height of the edge of the cap, and between the edge and the top
    int num;
    bool dots;
} mushroom_t;

static void mushroom(mesh_t* m, rng_t* rng, int variant) {
    static const mushroom_t kinds[CLUTTER_NUM_VARIANTS] = {
        // cep, fly agaric, chanterelle, russula
        { 0x6E4426, 0xC8B898, 0.52f, 0.20f, 0.52f, 0.82f, 1, false },
        { 0xB02A18, 0xD8D0C0, 0.44f, 0.08f, 0.70f, 0.90f, 2, true },
        { 0xBE7C26, 0xB07A34, 0.46f, 0.10f, 0.92f, 1.00f, 3, false },
        { 0x8A4A44, 0xD0C8B8, 0.50f, 0.11f, 0.74f, 0.92f, 2, false },
    };
    enum { CAP_SIDES = 7, STEM_SIDES = 4 };
    const mushroom_t* s = &kinds[variant];
    m->material = MESH_PLAIN;
    const float start = rng_float(rng) * PI2;
    for (int i = 0; i < s->num; i++) {
        const float angle = start + 2.4f * (float)i, dist = i == 0 ? 0.0f : rng_range(rng, 0.75f, 1.15f);
        const float scale = i == 0 ? 1.0f : rng_range(rng, 0.45f, 0.80f);
        const vec3_t foot = vec3(dist * cosf(angle), 0.0f, dist * sinf(angle));
        m->tint = s->stem;
        const int bottom = add_ring(m, foot, scale, -0.05f, 1.2f * s->stem_radius, 0.0f, STEM_SIDES);
        const int top = add_ring(m, foot, scale, s->edge + 0.05f, s->stem_radius, 0.0f, STEM_SIDES);
        connect_rings(m, bottom, top, STEM_SIDES);
        // the lower side of the cap is in the shadow of the cap
        m->tint = s->dots ? 0xA8A090 : s->stem;
        const int below = add_ring(m, foot, scale, s->edge, s->radius, -3.0f, CAP_SIDES);
        const int center = add_vertex(
            m, vm_add(foot, vec3(0.0f, scale * (s->edge + 0.05f), 0.0f)), vec3(0.0f, -1.0f, 0.0f), 0.0f
        );
        m->tint = s->cap;
        const int edge = add_ring(m, foot, scale, s->edge, s->radius, 0.5f, CAP_SIDES);
        const int middle = add_ring(m, foot, scale, s->middle, 0.68f * s->radius, 1.4f, CAP_SIDES);
        // the one of a chanterelle has a hollow
        const float high = s->edge > 0.9f ? 0.84f : 1.0f;
        const int tip = add_vertex(m, vm_add(foot, vec3(0.0f, scale * high, 0.0f)), vec3(0.0f, 1.0f, 0.0f), 0.0f);
        connect_rings(m, edge, middle, CAP_SIDES);
        for (int k = 0; k < CAP_SIDES; k++) {
            const int next = (k + 1) % CAP_SIDES;
            mesh_triangle(m, below + next, center, below + k);
            mesh_triangle(m, middle + k, tip, middle + next);
        }
        m->tint = 0xE8E0D0;
        for (int k = 0; k < 9 && s->dots; k++) {
            // on the cap, between its top and the edge
            const float a = 2.4f * (float)k, t = 0.12f + 0.09f * (float)k, r = t * s->radius, size = 0.055f;
            const float y = t < 0.68f ? mix(1.0f, s->middle, t / 0.68f) : mix(s->middle, s->edge, (t - 0.68f) / 0.32f);
            int corners[3];
            for (int j = 0; j < 3; j++) {
                const float b = a + (float)j / 3.0f * PI2;
                const vec3_t p = vec3(r * cosf(a) + size * cosf(b), y + 0.03f, r * sinf(a) + size * sinf(b));
                corners[j] = add_vertex(m, vm_add(foot, vm_mul(p, scale)), vec3(cosf(a) * t, 1.0f, sinf(a) * t), 0.0f);
            }
            mesh_triangle(m, corners[0], corners[2], corners[1]);
        }
    }
}

//=== droppings ================================================================
static void horse_droppings(mesh_t* m, rng_t* rng) {
    enum { SIDES = 5 };
    m->material = MESH_PLAIN;
    for (int i = 0; i < 5; i++) {
        // one on top of the others
        const float turn = 2.4f * (float)i, dist = i == 0 ? 0.0f : rng_range(rng, 0.20f, 0.34f);
        const float r = rng_range(rng, 0.13f, 0.19f);
        const vec3_t foot = vec3(dist * cosf(turn), i == 0 ? 0.14f : 0.0f, dist * sinf(turn));
        m->tint = (i & 1) ? 0x54432C : 0x624E32;
        const int lower = add_ring(m, foot, r, 0.0f, 0.95f, 0.2f, SIDES);
        const int upper = add_ring(m, foot, r, 1.0f, 0.75f, 1.0f, SIDES);
        const int top = add_vertex(m, vm_add(foot, vec3(0.0f, 1.35f * r, 0.0f)), vec3(0.0f, 1.0f, 0.0f), 0.0f);
        connect_rings(m, lower, upper, SIDES);
        close_ring(m, upper, top, SIDES);
    }
}

// flat, in layers which get smaller to the middle
static void cow_dung(mesh_t* m, rng_t* rng) {
    enum { SIDES = 9, NUM_RINGS = 5 };
    static const struct { float r, y, up; uint32_t tint; } rings[NUM_RINGS] = {
        { 0.50f, -0.03f, 0.5f, 0x2A2219 }, { 0.46f, 0.06f, 2.0f, 0x31281D }, { 0.32f, 0.06f, 3.0f, 0x282018 },
        { 0.27f, 0.10f, 2.0f, 0x342B1F }, { 0.13f, 0.10f, 3.0f, 0x2A2219 },
    };
    m->material = MESH_PLAIN;
    const float bend = rng_float(rng) * PI2, stretch = rng_range(rng, 0.75f, 1.0f);
    int last = 0;
    for (int k = 0; k < NUM_RINGS; k++) {
        m->tint = rings[k].tint;
        const int first = m->num_verts;
        for (int i = 0; i < SIDES; i++) {
            const float angle = (float)i / (float)SIDES * PI2;
            const float round = 0.90f + 0.10f * sinf(2.0f * angle + bend) + 0.06f * sinf(3.0f * angle - bend);
            const float r = rings[k].r * round;
            const float x = cosf(angle), z = sinf(angle);
            add_vertex(m, vec3(x * r, rings[k].y, z * r * stretch), vec3(x, rings[k].up, z), 0.0f);
        }
        if (k > 0) {
            connect_rings(m, last, first, SIDES);
        }
        last = first;
    }
    close_ring(m, last, add_vertex(m, vec3(0.0f, 0.15f, 0.0f), vec3(0.0f, 1.0f, 0.0f), 0.0f), SIDES);
}

//=== stones ===================================================================
typedef enum { STONE_KIND_ROUND, STONE_KIND_SHARP, STONE_KIND_MOSSY, STONE_KIND_CLOD } stone_kind_t;

// Only the part above the ground: two rings and the top. Round stones share their vertices.
static void stone(mesh_t* m, rng_t* rng, stone_kind_t kind) {
    enum { SIDES = 5, NUM = 2 * SIDES + 1 };
    const bool round = kind == STONE_KIND_ROUND, mossy = kind == STONE_KIND_MOSSY;
    vec3_t p[NUM];
    const float depth = rng_range(rng, 0.55f, 0.90f), height = rng_range(rng, round ? 0.26f : 0.30f, 0.50f);
    const float rough = round ? 0.07f : (kind == STONE_KIND_CLOD ? 0.30f : 0.22f);
    for (int i = 0; i < SIDES; i++) {
        const float angle = ((float)i + rng_range(rng, -rough, rough)) / (float)SIDES * PI2;
        const vec3_t d = vec3(0.5f * cosf(angle), 0.0f, 0.5f * depth * sinf(angle));
        const float lower = rng_range(rng, 1.0f - rough, 1.0f), upper = lower * rng_range(rng, 0.76f - rough, 0.76f);
        p[i] = vec3(d.x * lower, -0.08f, d.z * lower);
        p[i + SIDES] = vec3(d.x * upper, height * rng_range(rng, 0.84f - rough, 0.84f), d.z * upper);
    }
    p[2 * SIDES] = vec3(rng_range(rng, -rough, rough) * 0.5f, height, rng_range(rng, -rough, rough) * 0.5f);
    // Gneiss breaks into flat pieces. They lie there at an angle, with a wide foot in the ground.
    const float tilt = rng_range(rng, 0.15f, 0.45f);
    for (int i = SIDES; i < NUM && !round; i++) {
        const float narrow = i < 2 * SIDES ? rng_range(rng, 0.70f, 1.05f) : 1.0f;
        p[i] = vec3(p[i].x * narrow, 0.55f * p[i].y + tilt * p[i].x, p[i].z * narrow);
    }
    int tris[3 * SIDES][3];
    for (int i = 0; i < SIDES; i++) {
        const int k = (i + 1) % SIDES;
        const int a = i + SIDES, b = k + SIDES, parts[3][3] = { { i, a, k }, { k, a, b }, { a, 2 * SIDES, b } };
        for (int j = 0; j < 9; j++) {
            tris[3 * i + j / 3][j % 3] = parts[j / 3][j % 3];
        }
    }
    m->material = kind == STONE_KIND_CLOD ? MATERIAL_SOIL : MATERIAL_GNEISS;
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
        if (mossy) {
            const bool top = n.y > 0.70f;
            m->material = top ? MATERIAL_MOSS : MATERIAL_GNEISS;
            m->tint = top ? 0x808080 : 0x40423A;
        }
        const int a = add_vertex(m, p[t[0]], n, 0.0f), b = add_vertex(m, p[t[1]], n, 0.0f);
        mesh_triangle(m, a, b, add_vertex(m, p[t[2]], n, 0.0f));
    }
}

void clutter_mesh(mesh_t* m, clutter_type_t type, int variant, int lod) {
    rng_t rng = rng_init(hash3((int)type, variant, 811));
    switch (type) {
        case CLUTTER_GRASS: grass(m, &rng, lod); break;
        case CLUTTER_LEAVES: leaves(m, &rng, lod); break;
        case CLUTTER_PATH_HERB: path_herb(m, &rng, variant, lod); break;
        case CLUTTER_FIELD_HERB: field_herb(m, &rng, variant, lod); break;
        case CLUTTER_VERGE_HERB: verge_herb(m, &rng, variant, lod); break;
        case CLUTTER_VERGE_FLOWER: verge_flower(m, &rng, variant, lod); break;
        // the others only have a few triangles, a simpler one wouldn't be faster
        case CLUTTER_TWIG: twig(m, &rng); break;
        case CLUTTER_BRANCH: branch(m, &rng, variant); break;
        case CLUTTER_CONE: cone(m, &rng); break;
        case CLUTTER_PEBBLE: stone(m, &rng, STONE_KIND_ROUND); break;
        case CLUTTER_STONE: stone(m, &rng, STONE_KIND_SHARP); break;
        case CLUTTER_MOSSY_STONE: stone(m, &rng, STONE_KIND_MOSSY); break;
        case CLUTTER_CLOD: stone(m, &rng, STONE_KIND_CLOD); break;
        case CLUTTER_STUBBLE: stubble(m, &rng); break;
        case CLUTTER_STRAW: straw(m, &rng); break;
        case CLUTTER_HORSE_DROPPINGS: horse_droppings(m, &rng); break;
        case CLUTTER_COW_DUNG: cow_dung(m, &rng); break;
        case CLUTTER_MUSHROOM: mushroom(m, &rng, variant); break;
        case NUM_CLUTTER_TYPES: break;
    }
}
