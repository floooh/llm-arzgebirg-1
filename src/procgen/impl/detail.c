// LLM maintained
#include <stdlib.h>
#include "procgen/detail.h"
#include "procgen/impl/building_parts.h"
#include "procgen/impl/detail_list.h"
#include "base/noise.h"

#define THIN (0.04f)            // nobody sees the shape of leaves which are thinner than this

void detail_list_free(detail_list_t* list) {
    free(list->items);
    *list = (detail_list_t){ 0 };
}

detail_t* detail_list_add(detail_list_t* list, const mesh_t* mesh, detail_type_t type, mat44_t frame, vec3_t scale,
                          uint32_t tint, float variation) {
    if (list->num == list->cap) {
        list->cap = list->cap > 0 ? 2 * list->cap : 64;
        list->items = realloc(list->items, (size_t)list->cap * sizeof(detail_t));
    }
    const mat44_t m = vm_mul(frame, mesh->transform);
    detail_t* res = &list->items[list->num++];
    *res = (detail_t){
        .type = type, .pos = vec3(m.w.x, m.w.y, m.w.z), .rot = quat_from_mat44(m), .scale = scale, .tint = tint,
        .variation = variation,
    };
    return res;
}

//=== shared by leaves and twigs ===============================================
// There are thousands of leaves in a garden, so both sides use the same vertices. The normal isn't the real one, it
// points up and away from the plant. This looks right from both sides, because light shines through leaves.
static int leaf_vertex(vec3_t p, vec3_t normal) {
    return mesh_vertex(ctx.m, &(mesh_vertex_t){
        .pos = p, .normal = vm_normalize(normal), .uv = vec2(p.x + p.y, p.z), .ao = 1.0f,
    });
}

static void leaf_triangle(int a, int b, int c) {
    mesh_triangle(ctx.m, a, b, c);
    mesh_triangle(ctx.m, a, c, b);
}

//=== wood and stone ===========================================================
static void pale(float h, bool simple) {
    const float hw = 0.055f, hd = 0.015f;
    use(MATERIAL_PLANKS, 0x808080);
    if (!simple) {
        mesh_box(ctx.m, vec3(0.0f, 0.5f * h, 0.0f), vec3(2.0f * hw, h, 2.0f * hd));
        return;
    }
    mesh_quad(ctx.m, vec3(-hw, 0, hd), vec3(hw, 0, hd), vec3(hw, h, hd), vec3(-hw, h, hd));
    mesh_quad(ctx.m, vec3(hw, 0, -hd), vec3(-hw, 0, -hd), vec3(-hw, h, -hd), vec3(hw, h, -hd));
}

// a section of a fence
static void pales(bool simple) {
    mesh_t* m = ctx.m;
    const mat44_t transform = m->transform;
    const float foot = 0.15f;
    const int num = 8;
    for (int i = 0; i < num; i++) {
        const float x = (((float)i + 0.5f) / (float)num - 0.5f) * DETAIL_PALES_LENGTH;
        const vec3_t up = vec3(rnd(-0.03f, 0.03f), rnd(0.86f, 1.06f) + foot, rnd(-0.02f, 0.02f));
        m->transform = vm_mul(frame_yz44(up, vec3(0, 0, 1), vec3(x, -foot, 0)), transform);
        const int first = m->num_verts;
        pale(vm_length(up), simple);
        // another plank of the texture, see vs_instance_scene
        const float u = (float)rng_int(&ctx.rng, 11) * 0.22727f, v = rnd(0.0f, 2.5f);
        for (int k = first; k < m->num_verts; k++) {
            m->verts[k].uv[0] += u;
            m->verts[k].uv[1] += v;
        }
    }
    m->transform = transform;
}

// A piece of wood along y. The first 'bark' sides are round and have bark, the others are split.
typedef struct {
    int num, bark;
    vec2_t p[7];                // x and -z, 1 is half of the size
    vec2_t grain;               // its direction on both ends
} wood_shape_t;

static vec3_t wood_point(const wood_shape_t* s, int i, float y) {
    return vec3(0.5f * s->p[i % s->num].x, y, -0.5f * s->p[i % s->num].y);
}

static void wood(const wood_shape_t* s, material_t bark, uint32_t skin, uint32_t split) {
    mesh_t* m = ctx.m;
    // different parts of the bark, about 10 cm for a side of a log with 16 cm
    const float u = 0.7f;
    if (s->bark == s->num) {
        use(bark, skin);
        const int first = m->num_verts;
        for (int i = 0; i <= s->num; i++) {
            const vec3_t p = wood_point(s, i, 0.0f), n = vm_normalize(p);
            for (int k = -1; k <= 1; k += 2) {
                mesh_vertex(m, &(mesh_vertex_t){
                    .pos = vec3(p.x, 0.5f * (float)k, p.z), .normal = n, .uv = vec2(u * (float)i, 0.5f * (float)k),
                    .ao = 1.0f,
                });
            }
        }
        for (int i = 0; i < s->num; i++) {
            const int a = first + 2 * i;
            mesh_triangle(m, a, a + 2, a + 3);
            mesh_triangle(m, a, a + 3, a + 1);
        }
    }
    for (int i = 0; i < s->num && s->bark < s->num; i++) {
        const bool is_bark = i < s->bark;
        use(is_bark ? bark : MATERIAL_PLANKS, is_bark ? skin : split);
        const float u0 = u * (float)i, u1 = u0 + u;
        mesh_quad_uv(m, (vec3_t[4]){
            wood_point(s, i, -0.5f), wood_point(s, i + 1, -0.5f), wood_point(s, i + 1, 0.5f), wood_point(s, i, 0.5f),
        }, (vec2_t[4]){ { u0, 0 }, { u1, 0 }, { u1, 1 }, { u0, 1 } });
    }
    use(MATERIAL_PLANKS, split);
    for (int k = -1; k <= 1; k += 2) {
        const int first = m->num_verts;
        for (int i = 0; i < s->num; i++) {
            const vec3_t p = wood_point(s, i, 0.5f * (float)k);
            mesh_vertex(m, &(mesh_vertex_t){
                .pos = p, .normal = vec3(0, (float)k, 0), .ao = 1.0f,
                .uv = vec2(p.x * s->grain.y - p.z * s->grain.x, p.x * s->grain.x + p.z * s->grain.y),
            });
        }
        for (int i = 1; i < s->num - 1; i++) {
            mesh_triangle(m, first, first + (k > 0 ? i : i + 1), first + (k > 0 ? i + 1 : i));
        }
    }
}

static void billet(int kind, bool simple) {
    static const wood_shape_t shapes[DETAIL_NUM_BILLETS] = {
        { 7, 7, { { 1, 0 }, { 0.62f, 0.78f }, { -0.22f, 0.97f }, { -0.9f, 0.43f }, { -0.9f, -0.43f },
            { -0.22f, -0.97f }, { 0.62f, -0.78f } }, { 0.95f, 0.31f } },
        { 5, 4, { { 1, -0.85f }, { 0.75f, 0.45f }, { 0, 0.95f }, { -0.75f, 0.45f }, { -1, -0.85f } },
            { -0.77f, 0.64f } },
        { 4, 2, { { -0.9f, -0.6f }, { 0, -1 }, { 0.85f, -0.75f }, { 0.05f, 1 } }, { 0.45f, 0.89f } },
    };
    static const wood_shape_t rough =
        { 4, 4, { { 0.9f, -0.8f }, { 0.6f, 0.8f }, { -0.7f, 0.8f }, { -0.9f, -0.8f } }, { 0.77f, 0.64f } };
    wood(simple ? &rough : &shapes[kind], MATERIAL_SPRUCE, 0x7C746C, 0x988468);
}

static void round_log(material_t bark, bool simple) {
    wood_shape_t s = { .num = simple ? 4 : 6, .grain = { 0.77f, 0.64f } };
    s.bark = s.num;
    for (int i = 0; i < s.num; i++) {
        const float a = step_angle(i, s.num);
        s.p[i] = vec2(cosf(a), sinf(a));
    }
    wood(&s, bark, 0x787066, 0x9A8668);
}

// The size of one log doesn't matter from far away, only that there are many round ends with gaps between them.
static void stack(void) {
    mesh_t* m = ctx.m;
    const float r = 0.5f;
    use(MATERIAL_FIREWOOD, 0x808080);
    for (int k = -1; k <= 1; k += 2) {
        const float x = r * (float)k;
        mesh_quad_uv(m, (vec3_t[4]){ { -x, -r, x }, { x, -r, x }, { x, r, x }, { -x, r, x } },
            (vec2_t[4]){ { 0, 0 }, { 1, 0 }, { 1, 1 }, { 0, 1 } });
    }
    use(MATERIAL_LOGS, 0x8A7A62);
    for (int k = -1; k <= 1; k += 2) {
        const float x = r * (float)k;
        mesh_quad_uv(m, (vec3_t[4]){ { x, -r, x }, { x, -r, -x }, { x, r, -x }, { x, r, x } },
            (vec2_t[4]){ { 0, 0 }, { 1, 0 }, { 1, 1 }, { 0, 1 } });
    }
    use(MATERIAL_PLANKS, 0x7C6E58);
    mesh_quad_uv(m, (vec3_t[4]){ { -r, r, r }, { r, r, r }, { r, r, -r }, { -r, r, -r } },
        (vec2_t[4]){ { 0, 0 }, { 1, 0 }, { 1, 1 }, { 0, 1 } });
}

// The twigs stick out at the thin end, at the other one they are cut.
static void bundle(bool simple) {
    enum { SEGS = 6, CUT = 6, TWIGS = 14 };
    static const vec2_t rings[3] = { { -0.75f, 0.18f }, { 0.0f, 0.15f }, { 0.75f, 0.20f } };
    mesh_t* m = ctx.m;
    use(MATERIAL_THATCH, 0x665646);
    const int first = m->num_verts;
    for (int i = 0; i <= SEGS; i++) {
        const float a = step_angle(i, SEGS), y = sinf(a), z = cosf(a);
        for (int k = 0; k < 3; k++) {
            mesh_vertex(m, &(mesh_vertex_t){
                .pos = vec3(rings[k].x, rings[k].y * y, rings[k].y * z), .normal = vec3(0, y, z),
                .uv = vec2(1.2f * step01(i, SEGS + 1), rings[k].x), .ao = 1.0f,
            });
        }
    }
    for (int i = 0; i < SEGS; i++) {
        for (int k = 0; k < 2; k++) {
            const int a = first + 3 * i + k;
            mesh_triangle(m, a, a + 3, a + 4);
            mesh_triangle(m, a, a + 4, a + 1);
        }
    }
    use(MESH_PLAIN, 0x241C15);
    for (int k = 0; k < 3; k += 2) {
        const int center = m->num_verts;
        const float side = k > 0 ? 1.0f : -1.0f;
        for (int i = 0; i < SEGS; i++) {
            const float a = step_angle(i, SEGS), r = rings[k].y;
            mesh_vertex(m, &(mesh_vertex_t){
                .pos = vec3(rings[k].x, r * sinf(a), r * cosf(a)), .normal = vec3(side, 0, 0), .ao = 1.0f,
            });
        }
        for (int i = 1; i < SEGS - 1; i++) {
            mesh_triangle(m, center, center + (k > 0 ? i + 1 : i), center + (k > 0 ? i : i + 1));
        }
    }
    for (int i = 0; i < (simple ? 0 : CUT); i++) {
        const float a = 2.4f * (float)i, r = 0.17f * sqrtf(rnd(0.0f, 1.0f)), y = r * sinf(a), z = r * cosf(a);
        use(MATERIAL_SPRUCE, shade(0x6E6458, 0.2f));
        mesh_tube(m, vec3(-0.65f, y, z), vec3(-0.75f - rnd(0.02f, 0.10f), y, z), 0.022f, 0.020f, 3, true);
    }
    for (int i = 0; i < (simple ? 0 : TWIGS); i++) {
        const float a = 2.4f * (float)i, r = 0.18f * sqrtf(rnd(0.1f, 1.0f)), spread = rnd(1.1f, 1.9f), t = 0.012f;
        const vec3_t n = vec3(0, sinf(a), cosf(a)), side = vec3(0, t * cosf(a), -t * sinf(a));
        const vec3_t from = vec3(0.5f, r * n.y, r * n.z);
        const vec3_t to = vec3(0.5f + rnd(0.35f, 0.75f), spread * from.y, spread * from.z);
        use(MATERIAL_SPRUCE, shade(0x6E6458, 0.2f));
        leaf_triangle(leaf_vertex(vm_sub(from, side), n), leaf_vertex(vm_add(from, side), n), leaf_vertex(to, n));
    }
}

// twice as often as on walls, because one can get close to them
static void stone_face(vec3_t a, vec3_t b, vec3_t c, vec3_t d) {
    const vec3_t p[4] = { a, b, c, d };
    const vec3_t cross = vm_cross(vm_sub(c, a), vm_sub(d, b));
    const vec3_t n = vec3(fabsf(cross.x), fabsf(cross.y), fabsf(cross.z));
    vec2_t uv[4];
    for (int i = 0; i < 4; i++) {
        const vec3_t q = vm_mul(p[i], 2.0f);
        // the same directions as in vs_instance, see render.glsl
        uv[i] = n.y > 0.6f * vm_length(n) ? vec2(q.x, q.z) : (n.x > n.z ? vec2(q.z, q.y) : vec2(q.x, q.y));
    }
    mesh_quad_uv(ctx.m, p, uv);
}

// A flat piece of rock with corners. The simple one has only four sides.
static void field_stone(material_t material, uint32_t tint, bool simple) {
    enum { SEGS = 6, RINGS = 3 };
    static const float radius[RINGS] = { 0.90f, 1.0f, 0.74f }, height[RINGS] = { -0.5f, 0.12f, 0.5f };
    const int segs = simple ? 4 : SEGS, step = simple ? 2 : 1;
    const float lean_x = rnd(-0.5f, 0.5f), lean_z = rnd(-0.5f, 0.5f);
    vec3_t p[RINGS][SEGS];
    for (int i = 0; i < segs; i++) {
        // more like a rectangle than like a circle
        const float a = step_angle(i, segs) + (simple ? 0.25f * VECMATH_PI : 0.0f) + rnd(-0.35f, 0.35f);
        const float c = cosf(a), s = sinf(a);
        const float r = 0.5f * rnd(0.85f, 1.1f) / powf(powf(fabsf(c), 4.0f) + powf(fabsf(s), 4.0f), 0.25f);
        for (int k = 0; k < RINGS; k++) {
            const float x = radius[k] * r * c, z = radius[k] * r * s;
            p[k][i] = vec3(x, height[k] + (k > 0 ? lean_x * x + lean_z * z + rnd(-0.10f, 0.10f) : 0.0f), z);
        }
    }
    use(material, tint);
    for (int i = 0; i < segs; i++) {
        const int j = (i + 1) % segs;
        for (int k = step; k < RINGS; k += step) {
            stone_face(p[k - step][j], p[k - step][i], p[k][i], p[k][j]);
        }
    }
    const vec3_t* top = p[RINGS - 1];
    stone_face(top[3], top[2], top[1], top[0]);
    if (!simple) {
        stone_face(top[0], top[5], top[4], top[3]);
    }
}

// A few large stones instead of all the small ones, for the middle distance.
static void large_stones(bool is_heap) {
    mesh_t* m = ctx.m;
    const mat44_t transform = m->transform;
    const float len = is_heap ? DETAIL_HEAP_LENGTH : DETAIL_BANK_LENGTH;
    const int num = is_heap ? 5 : 11;
    for (int i = 0; i < num; i++) {
        const bool top = is_heap && i >= 3;
        // one in each part, so that there are no large gaps
        const float part = ((float)i + rnd(0.0f, 1.0f)) / (is_heap ? 3.0f : 11.0f) - 0.5f;
        const float x = (top ? rnd(-0.25f, 0.25f) : part) * len;
        const float z = is_heap ? rnd(-0.6f, 0.6f) * (top ? 0.5f : 1.0f)
            : 0.55f * (rnd(-1.0f, 1.0f) + rnd(-1.0f, 1.0f));
        const float r = is_heap ? rnd(0.42f, 0.78f) : rnd(0.30f, 0.48f);
        // the ground below a bank is higher in the middle
        const float y = is_heap ? (top ? 0.3f : 0.0f) + 0.1f * r : rnd(-0.05f, 0.35f) * r - 0.08f * fabsf(z);
        const float a = rnd(0.0f, 6.28f);
        const vec3_t dx = vec3(2.0f * r * cosf(a), 0.0f, -2.0f * r * sinf(a));
        const vec3_t dz = vm_mul(vec3(-dx.z, 0.0f, dx.x), rnd(0.7f, 1.0f));
        m->transform = vm_mul(frame44(dx, vec3(0, 1.2f * r, 0), dz, vec3(x, y, z)), transform);
        field_stone(MATERIAL_ROCK, shade(0x808080, 0.16f), true);
    }
    m->transform = transform;
}

// All stones of a bank or a heap, along x. From far away, a few faces with different normals and colors are enough. The
// ground isn't flat, so they start below it.
static void bank(bool is_heap, bool simple) {
    enum { PARTS = 4 };
    static const float heap[PARTS + 1] = { 0.0f, 0.75f, 1.0f, 0.75f, 0.0f };
    if (!simple) {
        large_stones(is_heap);
        return;
    }
    const float len = is_heap ? DETAIL_HEAP_LENGTH : 1.03f * DETAIL_BANK_LENGTH, height = is_heap ? 0.8f : 0.6f;
    vec3_t p[PARTS + 1][3];
    for (int i = 0; i <= PARTS; i++) {
        const bool is_end = i == 0 || i == PARTS;
        // the ends are the same in all parts of a bank, so that they fit together
        const float x = ((float)i / (float)PARTS - 0.5f + (is_end ? 0.0f : rnd(-0.05f, 0.05f))) * len;
        const float h = height * (is_heap ? heap[i] : 0.8f) * (is_end ? 1.0f : rnd(0.7f, 1.4f));
        const float side = is_end ? 0.0f : rnd(-0.25f, 0.25f), width = is_heap && is_end ? 0.3f : 0.85f;
        p[i][0] = vec3(x, -0.3f, width * (is_end ? 1.0f : rnd(0.8f, 1.15f)));
        p[i][1] = vec3(x, h, side);
        p[i][2] = vec3(x, -0.3f, -width * (is_end ? 1.0f : rnd(0.8f, 1.15f)));
    }
    for (int i = 0; i < PARTS; i++) {
        for (int k = 0; k < 2; k++) {
            use(MATERIAL_ROCK, shade(0x808080, 0.3f));
            stone_face(p[i][k], p[i + 1][k], p[i + 1][k + 1], p[i][k + 1]);
        }
    }
}

//=== in the fields ============================================================
static vec3_t around(float angle, float radius, float y) {
    return vec3(radius * cosf(angle), y, radius * sinf(angle));
}

// Straw and hay let some light through. With normals which look more upwards, the side in the shadow isn't black.
static void soften(int first) {
    for (int i = first; i < ctx.m->num_verts; i++) {
        int8_t* n = ctx.m->verts[i].normal;
        const vec3_t soft = vm_normalize(vec3((float)n[0], (float)n[1] + 110.0f, (float)n[2]));
        n[0] = to_s8(soft.x);
        n[1] = to_s8(soft.y);
        n[2] = to_s8(soft.z);
    }
}

// Sheaves lean against each other, with another one as a roof on top. The band in the middle of a sheaf is its
// narrowest part.
static void shock(bool simple) {
    enum { NUM = 8 };
    mesh_t* m = ctx.m;
    const float h = 1.25f;
    if (simple) {
        use(MATERIAL_STRAW, 0xB8A67C);
        mesh_tube(m, vec3(0, -0.2f, 0), vec3(0, 0.75f * h, 0), 0.72f, 0.34f, 7, false);
        mesh_tube(m, vec3(0, 0.70f * h, 0), vec3(0, h + 0.2f, 0), 0.55f, 0.10f, 7, true);
        return;
    }
    use(MATERIAL_THATCH, 0xB8A67C);
    for (int i = 0; i < NUM; i++) {
        const float a = step_angle(i, NUM) + rnd(-0.12f, 0.12f);
        const vec3_t foot = around(a, 0.52f, -0.1f), top = around(a, 0.14f, h * rnd(0.9f, 1.0f));
        const vec3_t band = vm_lerp(foot, top, 0.6f);
        mesh_tube(m, foot, band, 0.17f, 0.10f, 6, false);
        mesh_tube(m, band, top, 0.10f, 0.20f, 6, false);
    }
    // the ears hang down
    mesh_tube(m, vec3(0, h - 0.28f, 0), vec3(0, h + 0.05f, 0), 0.50f, 0.17f, 10, false);
    mesh_tube(m, vec3(0, h + 0.05f, 0), vec3(0, h + 0.34f, 0), 0.10f, 0.17f, 8, true);
}

static void haycock(bool simple) {
    const int segs = simple ? 7 : 14;
    use(MATERIAL_THATCH, 0x8E8E58);
    mesh_tube(ctx.m, vec3(0, -0.25f, 0), vec3(0, 0.45f, 0), 1.0f, 0.86f, segs, false);
    mesh_tube(ctx.m, vec3(0, 0.45f, 0), vec3(0, 0.82f, 0), 0.86f, 0.5f, segs, false);
    mesh_tube(ctx.m, vec3(0, 0.82f, 0), vec3(0, 1, 0), 0.5f, 0.05f, segs, false);
}

static void dung(bool simple) {
    const int segs = simple ? 5 : 10;
    use(MATERIAL_DUNG, 0x746C64);
    mesh_tube(ctx.m, vec3(0, -0.45f, 0), vec3(0, 0.55f, 0), 1.0f, 0.7f, segs, false);
    mesh_tube(ctx.m, vec3(0, 0.55f, 0), vec3(0, 1, 0), 0.7f, 0.15f, segs, true);
}

static void haystack(bool simple) {
    const int segs = simple ? 7 : 14;
    use(MATERIAL_STRAW, 0x807A68);
    mesh_tube(ctx.m, vec3(0, -0.4f, 0), vec3(0, 1.35f, 0), 1.28f, 1.5f, segs, false);
    mesh_tube(ctx.m, vec3(0, 1.35f, 0), vec3(0, 2.4f, 0), 1.5f, 0.83f, segs, false);
    mesh_tube(ctx.m, vec3(0, 2.4f, 0), vec3(0, 3, 0), 0.83f, 0.06f, segs, false);
    use(MATERIAL_SPRUCE, 0x808080);
    mesh_tube(ctx.m, vec3(0, 2.7f, 0), vec3(0, 3.6f, 0), 0.05f, 0.04f, simple ? 3 : 5, true);
}

//=== graves ===================================================================
// nearly a rectangle, and low in the middle of a frame of grass
static void grave(material_t material, uint32_t tint, bool simple) {
    enum { MAX_SEGS = 10, MAX_RINGS = 3 };
    static const vec2_t full[MAX_RINGS] = { { 1.0f, -0.5f }, { 0.78f, 0.62f }, { 0.40f, 1.0f } };
    static const vec2_t coarse[2] = { { 1.0f, -0.5f }, { 0.65f, 0.85f } };
    const vec2_t* rings = simple ? coarse : full;
    const int segs = simple ? 6 : MAX_SEGS, num = simple ? COUNTOF(coarse) : COUNTOF(full);
    vec3_t p[MAX_SEGS][MAX_RINGS];
    for (int i = 0; i < segs; i++) {
        const float a = step_angle(i, segs), c = cosf(a), s = sinf(a);
        const float r = 1.0f / powf(powf(fabsf(c), 4.0f) + powf(fabsf(s), 4.0f), 0.25f);
        for (int k = 0; k < num; k++) {
            const float y = k == 0 ? rings[k].y : rings[k].y * rnd(0.85f, 1.15f);
            p[i][k] = vec3(r * rings[k].x * c, y, r * rings[k].x * s);
        }
    }
    use(material, tint);
    for (int i = 0; i < segs; i++) {
        const int j = (i + 1) % segs;
        for (int k = 1; k < num; k++) {
            mesh_quad(ctx.m, p[j][k - 1], p[i][k - 1], p[i][k], p[j][k]);
        }
        mesh_tri(ctx.m, p[j][num - 1], p[i][num - 1], vec3(0, 0.98f, 0));
    }
}

static void cross(bool simple) {
    const float size = 0.07f, y = 0.70f, arm = 0.275f, slant = 0.015f;
    use(MATERIAL_PLANKS, 0x808080);
    if (!simple) {
        mesh_beam(ctx.m, vec3(0, -0.2f, 0), vec3(0, 1, 0), size, size);
        mesh_beam(ctx.m, vec3(0.1f * size, y - slant, -arm), vec3(0.1f * size, y + slant, arm), 0.8f * size,
            0.9f * size);
        return;
    }
    const float h = 0.5f * size;
    for (int side = -1; side <= 1; side += 2) {
        const float x = h * (float)side, z = -h * (float)side, a = -arm * (float)side;
        mesh_quad(ctx.m, vec3(x, 0, -z), vec3(x, 0, z), vec3(x, 1, z), vec3(x, 1, -z));
        mesh_quad(ctx.m, vec3(x, y - h, -a), vec3(x, y - h, a), vec3(x, y + h, a), vec3(x, y + h, -a));
    }
}

//=== leaves ===================================================================
// 'lift' is the height of the tip. 'bent': the widest part is in the middle, otherwise it's only a triangle.
static void leaf(vec3_t from, float angle, float len, float lift, float width, bool bent, uint32_t tint) {
    const vec3_t dir = vec3(cosf(angle), 0.0f, sinf(angle));
    const vec3_t side = vec3(-0.5f * width * dir.z, 0, 0.5f * width * dir.x);
    const vec3_t tip = vm_add(from, vec3(len * dir.x, lift, len * dir.z));
    const vec3_t n = vec3(0.6f * dir.x, 1.0f, 0.6f * dir.z);
    use(MATERIAL_PLASTER, tint);
    if (!bent) {
        leaf_triangle(
            leaf_vertex(vm_sub(from, side), n), leaf_vertex(vm_add(from, side), n), leaf_vertex(tip, n)
        );
        return;
    }
    const vec3_t mid = vm_add(from, vec3(0.55f * len * dir.x, 0.75f * lift, 0.55f * len * dir.z));
    const int a = leaf_vertex(from, n), b = leaf_vertex(vm_add(mid, side), n);
    const int c = leaf_vertex(tip, n), d = leaf_vertex(vm_sub(mid, side), n);
    leaf_triangle(a, b, c);
    leaf_triangle(a, c, d);
}

// Round, and curved upwards at the edge like a spoon. The outer ones are seen from above, the inner ones from outside.
static void round_leaf(vec3_t p, float angle, float len, float lift, bool inner, uint32_t tint) {
    // position along the leaf, across, height
    static const vec3_t shape[6] = {
        { .x = 0.10f, .y = 0.00f, .z = 0.05f }, { .x = 0.62f, .y = -0.42f, .z = 0.50f },
        { .x = 0.62f, .y = 0.00f, .z = 0.50f }, { .x = 0.62f, .y = 0.42f, .z = 0.50f },
        { .x = 0.98f, .y = -0.22f, .z = 0.95f }, { .x = 0.98f, .y = 0.22f, .z = 0.95f },
    };
    const float c = cosf(angle), s = sinf(angle), out = inner ? 1.4f : -0.2f, across = inner ? 1.2f : -1.0f;
    use(MATERIAL_PLASTER, tint);
    int v[6];
    for (int i = 0; i < 6; i++) {
        const float u = shape[i].x * len, w = shape[i].y * len;
        const vec3_t n = vec3(out * c - across * shape[i].y * s, 1.0f, out * s + across * shape[i].y * c);
        const float y = lift * shape[i].z + 0.38f * fabsf(w) * shape[i].x;
        v[i] = leaf_vertex(vec3(p.x + u * c - w * s, p.y + y, p.z + u * s + w * c), n);
    }
    leaf_triangle(v[0], v[1], v[2]);
    leaf_triangle(v[0], v[2], v[3]);
    leaf_triangle(v[1], v[4], v[2]);
    leaf_triangle(v[2], v[4], v[5]);
    leaf_triangle(v[2], v[5], v[3]);
}

static void cabbage_head(vec3_t p, float r) {
    enum { SEGS = 6 };
    const int first = ctx.m->num_verts;
    for (int i = 0; i < 2 * SEGS; i++) {
        const float a = 2.0f * VECMATH_PI * (float)(i % SEGS) / SEGS, x = cosf(a), z = sinf(a);
        const bool upper = i >= SEGS;
        const float radius = upper ? 0.80f * r : r, y = upper ? 1.5f * r : 0.5f * r;
        leaf_vertex(vec3(p.x + radius * x, p.y + y, p.z + radius * z), vec3(x, upper ? 0.9f : 0.0f, z));
    }
    const int top = leaf_vertex(vec3(p.x, p.y + 1.95f * r, p.z), vec3(0, 1, 0));
    for (int i = 0; i < SEGS; i++) {
        const int a = first + i, b = first + (i + 1) % SEGS;
        mesh_triangle(ctx.m, a, a + SEGS, b);
        mesh_triangle(ctx.m, b, a + SEGS, b + SEGS);
        mesh_triangle(ctx.m, a + SEGS, top, b + SEGS);
    }
}

//=== vegetables and herbs =====================================================
static void cabbage(bool simple) {
    const uint32_t green = 0x1E2C1D;
    const vec3_t p = vec3(0, 0, 0);
    for (int i = 0; i < (simple ? 5 : 9); i++) {
        // the inner ones stand up
        const bool inner = i >= 5;
        const float a = 2.4f * (float)i, len = inner ? 0.19f : 0.28f, lift = inner ? 0.21f : 0.10f;
        if (simple) {
            leaf(p, a, len, lift + 0.03f, 0.9f * len, true, shade(green, 0.15f));
        } else {
            round_leaf(p, a, len, lift, inner, shade(green, 0.15f));
        }
    }
    use(MATERIAL_PLASTER, 0x36442A);
    cabbage_head(p, simple ? 0.13f : 0.115f);
}

// Thin leaves in a tuft: onions are stiff, the ones of carrots hang down. The simple one has less of them, but wider.
static void tuft(int num, float height, float spread, float width, uint32_t tint, bool simple) {
    const int step = simple ? 2 : 1;
    const bool bent = !simple && width > THIN;
    for (int i = 0; i < num; i += step) {
        const float h = height * rnd(0.7f, 1.1f);
        const float w = width * (float)step;
        leaf(vec3(0, 0, 0), 2.4f * (float)i, spread * rnd(0.5f, 1.2f), h, w, bent, shade(tint, 0.25f));
    }
}

// a stem with leaves all around it
static void stalk(float height, int num, float len, float width, uint32_t tint, bool simple) {
    use(MATERIAL_PLASTER, 0x222A14);
    const int step = simple ? 2 : 1;
    const vec3_t top = vec3(0.03f, height, -0.02f);
    int base[3];
    for (int i = 0; i < 3; i++) {
        const float a = 2.0f * VECMATH_PI * (float)i / 3.0f, x = cosf(a), z = sinf(a);
        base[i] = leaf_vertex(vec3(0.014f * x, 0.0f, 0.014f * z), vec3(x, 0.3f, z));
    }
    const int end = leaf_vertex(top, vec3(0, 1, 0));
    for (int i = 0; i < 3; i++) {
        mesh_triangle(ctx.m, base[i], end, base[(i + 1) % 3]);
    }
    for (int i = 0; i < num; i += step) {
        const float t = 0.12f + 0.88f * step01(i, num), l = len * (1.15f - 0.65f * t);
        const float w = width * (1.1f - 0.5f * t) * (float)step;
        leaf(vm_lerp(vec3(0, 0, 0), top, t), 2.4f * (float)i, l, 0.25f * l, w, !simple && w > THIN, shade(tint, 0.2f));
    }
}

// flat, but a bit higher in the middle
static void flower(vec3_t p, float radius, uint32_t tint) {
    use(MATERIAL_PLASTER, shade(tint, 0.15f));
    const int center = leaf_vertex(vec3(p.x, p.y + 0.5f * radius, p.z), vec3(0, 1, 0));
    for (int i = 0; i < 5; i++) {
        const float a = 2.0f * VECMATH_PI * (float)i / 5.0f, x = cosf(a), z = sinf(a);
        leaf_vertex(vec3(p.x + radius * x, p.y + 0.2f * radius, p.z + radius * z), vec3(0.6f * x, 1.0f, 0.6f * z));
    }
    for (int i = 0; i < 5; i++) {
        leaf_triangle(center, center + 1 + i, center + 1 + (i + 1) % 5);
    }
}

typedef struct {
    float height, spread, width;    // of the leaves
    int leaves;
    bool tall;                      // one stem with leaves instead of a low bush
    uint32_t tint, flower;          // flower 0: it doesn't bloom in late summer
    float bloom;                    // size of the flowers
} herb_t;

// By type. Only plants which are in old lists, see "Gardens of the monastery" in docs/spec/places.md.
static const herb_t herbs[NUM_DETAIL_TYPES] = {
    [DETAIL_SAGE] = { 0.34f, 0.24f, 0.060f, 20, false, 0x2C3229, 0, 0 },
    [DETAIL_RUE] = { 0.40f, 0.20f, 0.045f, 20, false, 0x1F2B28, 0x3E3810, 0.035f },
    [DETAIL_FENNEL] = { 1.45f, 0.30f, 0.020f, 16, true, 0x1E2911, 0x40380C, 0.12f },
    [DETAIL_LOVAGE] = { 1.30f, 0.34f, 0.150f, 12, true, 0x15220E, 0, 0 },
    [DETAIL_MINT] = { 0.38f, 0.16f, 0.055f, 18, false, 0x172514, 0x2F2534, 0.040f },
    [DETAIL_IRIS] = { 0.62f, 0.16f, 0.050f, 7, false, 0x1F2C1C, 0, 0 },
    [DETAIL_POPPY] = { 0.75f, 0.20f, 0.090f, 9, true, 0x222C1F, 0x2E2B1C, 0.045f },     // only its capsules
    [DETAIL_TANSY] = { 0.95f, 0.22f, 0.070f, 13, true, 0x192511, 0x493A04, 0.090f },
    [DETAIL_HYSSOP] = { 0.48f, 0.13f, 0.022f, 18, false, 0x1C2815, 0x1A1C45, 0.040f },
    [DETAIL_MALLOW] = { 0.85f, 0.22f, 0.110f, 11, true, 0x192614, 0x45263A, 0.060f },
    [DETAIL_YARROW] = { 0.55f, 0.15f, 0.030f, 16, false, 0x242C1E, 0x474641, 0.075f },
    [DETAIL_MARIGOLD] = { 0.30f, 0.17f, 0.060f, 13, false, 0x1E2B11, 0x4D2D06, 0.055f },
    [DETAIL_LILY] = { 1.10f, 0.18f, 0.040f, 14, true, 0x1B2815, 0, 0 },    // it blooms earlier
};

static void herb(const herb_t* h, bool simple) {
    if (h->tall) {
        stalk(h->height, h->leaves, h->spread, h->width, h->tint, simple);
    } else {
        tuft(h->leaves, h->height, h->spread, h->width, h->tint, simple);
    }
    for (int i = 0; i < (h->flower ? 3 : 0); i++) {
        const float a = 2.4f * (float)i, r = (h->tall ? 0.6f * h->bloom : 0.6f * h->spread) * rnd(0.5f, 1.3f);
        const float y = h->height * (h->tall ? rnd(0.94f, 1.02f) : rnd(0.75f, 1.0f));
        flower(vec3(r * cosf(a), y, r * sinf(a)), h->bloom, h->flower);
    }
}

void detail_mesh(mesh_t* m, detail_type_t type, bool simple) {
    ctx = (parts_ctx_t){ .m = m, .rng = rng_init(hash_u32((uint32_t)type + 1)) };
    const int first = m->num_verts;
    if (type >= DETAIL_STONE && type < DETAIL_STONE + DETAIL_NUM_STONES) {
        field_stone(MATERIAL_GNEISS, 0x808080, simple);
        return;
    }
    if ((type >= DETAIL_FIELD_STONE && type < DETAIL_FIELD_STONE + DETAIL_NUM_FIELD_STONES)
        || (type >= DETAIL_RUBBLE && type < DETAIL_RUBBLE + DETAIL_NUM_FIELD_STONES)) {
        field_stone(MATERIAL_ROCK, 0x808080, simple);
        return;
    }
    if (type >= DETAIL_BILLET && type < DETAIL_BILLET + DETAIL_NUM_BILLETS) {
        billet((int)(type - DETAIL_BILLET), simple);
        return;
    }
    if (type >= DETAIL_PALES && type < DETAIL_PALES + DETAIL_NUM_PALES) {
        pales(simple);
        return;
    }
    if (type >= DETAIL_BANK && type <= DETAIL_HEAP) {
        bank(type == DETAIL_HEAP, simple);
        return;
    }
    switch (type) {
        case DETAIL_LOG: round_log(MATERIAL_SPRUCE, simple); break;
        case DETAIL_BIRCH_LOG: round_log(MATERIAL_BIRCH, simple); break;
        case DETAIL_BUNDLE: bundle(simple); break;
        case DETAIL_STACK:
            if (simple) {
                stack();
            }
            break;
        case DETAIL_SHOCK: shock(simple); soften(first); break;
        case DETAIL_HAYCOCK: haycock(simple); soften(first); break;
        case DETAIL_HAYSTACK: haystack(simple); break;
        case DETAIL_DUNG: dung(simple); break;
        case DETAIL_GRAVE: grave(MATERIAL_GRASS, 0x86867A, simple); break;
        case DETAIL_NEW_GRAVE: grave(MATERIAL_SOIL, 0x7A6A58, simple); break;
        case DETAIL_CROSS: cross(simple); break;
        case DETAIL_PALE: pale(1.0f, simple); break;
        case DETAIL_CABBAGE: cabbage(simple); break;
        case DETAIL_ONION: tuft(6, 0.35f, 0.10f, 0.022f, 0x243418, simple); break;
        case DETAIL_CARROT: tuft(9, 0.21f, 0.17f, 0.035f, 0x203412, simple); break;
        case DETAIL_BEAN: stalk(0.88f, 9, 0.20f, 0.10f, 0x243018, simple); break;
        case DETAIL_HEMP: stalk(1.75f, 13, 0.26f, 0.07f, 0x1C2C12, simple); break;
        default: herb(&herbs[type], simple); break;
    }
}
