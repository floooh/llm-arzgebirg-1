// LLM maintained
#include "procgen/impl/bridge_mesh.h"
#include "procgen/impl/building_parts.h"
#include "base/noise.h"

// y = 0 is the road at both ends, the river flows along z.
static void wooden_bridge(void) {
    const building_t* b = ctx.b;
    const float hw = 0.5f * b->w, hd = 0.5f * b->d;
    const float bed = -b->drop - 1.3f;
    mesh_t* m = ctx.m;
    // abutments
    use(MATERIAL_DRYSTONE, 0x7C7870);
    block(-hw + 0.3f, bed, 0.0f, 0.8f, -0.2f - bed, b->d + 0.3f);
    block(hw - 0.3f, bed, 0.0f, 0.8f, -0.2f - bed, b->d + 0.3f);
    const uint32_t wood = old_wood();
    use(MATERIAL_PLANKS, wood);
    if (ctx.detail) {
        const int num = (int)(b->w / 0.32f);
        for (int i = 0; i < num; i++) {
            block(
                mix(-hw, hw, ((float)i + 0.5f) / (float)num), -0.12f + rnd(0.0f, 0.02f), rnd(-0.05f, 0.05f), 0.29f,
                0.11f, b->d
            );
        }
    } else {
        block(0.0f, -0.12f, 0.0f, b->w, 0.12f, b->d);
    }
    for (int k = -1; k <= 1; k++) {
        mesh_beam(
            m, vec3(-hw - 0.3f, -0.28f, (float)k * (hd - 0.25f)), vec3(hw + 0.3f, -0.28f, (float)k * (hd - 0.25f)),
            0.3f, 0.32f
        );
    }
    // piers in the river
    const int piers = (int)ceilf(b->w / 8.0f) - 1;
    for (int i = 0; i < piers; i++) {
        const float x = mix(-hw, hw, (float)(i + 1) / (float)(piers + 1));
        for (int k = -1; k <= 1; k++) {
            const vec3_t top = vec3(x, -0.3f, (float)k * (hd - 0.25f));
            mesh_beam(m, vec3(x, bed - 0.5f, (float)k * hd * 1.05f), top, 0.28f, 0.28f);
        }
        mesh_beam(m, vec3(x, -0.50f, -hd - 0.2f), vec3(x, -0.50f, hd + 0.2f), 0.28f, 0.28f);
        mesh_beam(m, vec3(x, 0.6f - b->drop, -hd), vec3(x, -0.7f, hd), 0.09f, 0.18f);
    }
    if (bridge_has_rails(b)) {
        const int posts = (int)(b->w / 2.2f) + 2;
        for (int k = -1; k <= 1; k += 2) {
            const float z = (float)k * (hd - 0.08f);
            for (int i = 0; i < posts; i++) {
                block(mix(-hw + 0.1f, hw - 0.1f, step01(i, posts)), -0.3f, z, 0.13f, 1.35f, 0.13f);
            }
            mesh_beam(m, vec3(-hw, 1.0f, z), vec3(hw, 1.0f, z), 0.12f, 0.12f);
            mesh_beam(m, vec3(-hw, 0.55f, z), vec3(hw, 0.55f, z), 0.06f, 0.1f);
        }
    }
}

//=== the stone bridge =========================================================
// Two flat arches of thin stones with a strong pier between them, like the real one which still exists. The road is
// almost level, and the walls beside it follow it. See "Stone bridge" in docs/spec/places.md.
#define COLUMNS (44)
#define RING (0.55f)                // length of the stones around an arch
#define FILL (0.62f)                // between an arch and the road, with the ring
#define PARAPET_HEIGHT (0.80f)      // above the road, without the cap stones

typedef struct {
    float x, half;                  // middle and half of the width
    float foot, rise, radius;       // it's the upper part of a circle
} arch_t;

static arch_t make_arch(int side) {
    const building_t* b = ctx.b;
    const float edge = STONE_PIER * 0.5f, half = 0.5f * (stone_bridge_bank(b) - edge);
    const float x = (float)side * (edge + half), foot = 0.15f - b->drop;
    const float rise = fminf(0.62f * half, bridge_height(b, x) - FILL - foot);
    return (arch_t){ x, half, foot, rise, (half * half + rise * rise) / (2.0f * rise) };
}

static float arch_y(const arch_t* a, float x) {
    const float d = x - a->x;
    return a->foot + sqrtf(fmaxf(a->radius * a->radius - d * d, 0.0f)) - (a->radius - a->rise);
}

static float parapet_top(float x) {
    return bridge_height(ctx.b, x) + PARAPET_HEIGHT;
}

// a part of a wall which is parallel to the road, 'side' is where the front is
static void wall_strip(float x0, float x1, float z, float side, const float* lo, const float* hi) {
    const float xs[2] = { side > 0.0f ? x0 : x1, side > 0.0f ? x1 : x0 };
    const int i0 = side > 0.0f ? 0 : 1, i1 = 1 - i0;
    const vec3_t p[4] = {
        vec3(xs[0], lo[i0], z), vec3(xs[1], lo[i1], z), vec3(xs[1], hi[i1], z), vec3(xs[0], hi[i0], z)
    };
    vec2_t uv[4];
    for (int i = 0; i < 4; i++) {
        uv[i] = vec2(side * p[i].x + 0.4f * z, p[i].y);
    }
    mesh_quad_uv(ctx.m, p, uv);
}

// The walls on both sides, with the holes for the arches. The stones of the arches are in front of them.
static void spandrels(const arch_t* arches, uint32_t stone) {
    const building_t* b = ctx.b;
    const float hw = 0.5f * b->w, hd = 0.5f * b->d, in = hd - STONE_PARAPET, bed = -b->drop - 1.8f;
    // the edges of the arches must be borders between two columns
    float xs[COLUMNS + 5];
    int num = 0;
    const int columns = ctx.detail ? COLUMNS : COLUMNS / 2;
    for (int i = 0; i <= columns; i++) {
        xs[num++] = mix(-hw, hw, step01(i, columns + 1));
    }
    for (int i = 0; i < 4; i++) {
        const arch_t* a = &arches[i / 2];
        const float x = a->x + ((i & 1) ? a->half : -a->half);
        int k = num++;
        for (; k > 0 && xs[k - 1] > x; k--) {
            xs[k] = xs[k - 1];
        }
        xs[k] = x;
    }
    for (int i = 0; i < num - 1; i++) {
        const float x0 = xs[i], x1 = xs[i + 1], mid = 0.5f * (x0 + x1);
        if (x1 - x0 < 1e-3f) {
            continue;
        }
        float lo[2] = { bed, bed };
        for (int k = 0; k < 2; k++) {
            if (fabsf(mid - arches[k].x) < arches[k].half) {
                lo[0] = arch_y(&arches[k], x0);
                lo[1] = arch_y(&arches[k], x1);
            }
        }
        const float deck[2] = { bridge_height(b, x0), bridge_height(b, x1) };
        const float low[2] = { deck[0] - 0.05f, deck[1] - 0.05f }, top[2] = { parapet_top(x0), parapet_top(x1) };
        use(MATERIAL_MASONRY, stone);
        for (int side = -1; side <= 1; side += 2) {
            const float s = (float)side;
            wall_strip(x0, x1, s * hd, s, lo, top);
            wall_strip(x0, x1, s * in, -s, low, top);
            const float za = s > 0.0f ? hd : -in, zb = s > 0.0f ? in : -hd;
            mesh_quad(ctx.m, vec3(x0, top[0], za), vec3(x1, top[1], za), vec3(x1, top[1], zb), vec3(x0, top[0], zb));
        }
        // earth and gravel on the arches
        use(MATERIAL_ROAD, 0x8A8478);
        const vec3_t p[4] = {
            vec3(x0, deck[0], in), vec3(x1, deck[1], in), vec3(x1, deck[1], -in), vec3(x0, deck[0], -in)
        };
        vec2_t uv[4];
        for (int k = 0; k < 4; k++) {
            // turned, so that the stones aren't in rows along the road
            uv[k] = vec2(0.86f * p[k].x + 0.51f * p[k].z, 0.86f * p[k].z - 0.51f * p[k].x);
        }
        mesh_quad_uv(ctx.m, p, uv);
    }
    use(MATERIAL_MASONRY, stone);
    for (int side = -1; side <= 1; side += 2) {
        // the ends of the walls
        const float x = (float)side * hw, y = parapet_top(x), z0 = (float)side * hd;
        mesh_quad(ctx.m, vec3(x, bed, z0), vec3(x, bed, -z0), vec3(x, 0.0f, -z0), vec3(x, 0.0f, z0));
        for (int k = -1; k <= 1; k += 2) {
            const float za = (float)k * hd, zb = (float)k * in, z1 = (k == side) ? za : zb, z2 = (k == side) ? zb : za;
            mesh_quad(ctx.m, vec3(x, 0.0f, z1), vec3(x, 0.0f, z2), vec3(x, y, z2), vec3(x, y, z1));
        }
    }
}

static void below_arch(const arch_t* a, uint32_t stone) {
    const float hd = 0.5f * ctx.b->d, bed = -ctx.b->drop - 1.8f;
    const int segs = ctx.detail ? 14 : 7;
    use(MATERIAL_MASONRY, stone);
    float v = 0.0f;
    for (int i = 0; i < segs; i++) {
        const float x0 = a->x + mix(-a->half, a->half, step01(i, segs + 1));
        const float x1 = a->x + mix(-a->half, a->half, step01(i + 1, segs + 1));
        const float y0 = arch_y(a, x0), y1 = arch_y(a, x1), len = vm_length(vec2(x1 - x0, y1 - y0));
        const vec3_t p[4] = { vec3(x0, y0, -hd), vec3(x1, y1, -hd), vec3(x1, y1, hd), vec3(x0, y0, hd) };
        mesh_quad_uv(ctx.m, p, (vec2_t[4]){ { -hd, v }, { -hd, v + len }, { hd, v + len }, { hd, v } });
        v += len;
    }
    const float x0 = a->x - a->half, x1 = a->x + a->half;
    mesh_quad(ctx.m, vec3(x0, bed, hd), vec3(x0, bed, -hd), vec3(x0, a->foot, -hd), vec3(x0, a->foot, hd));
    mesh_quad(ctx.m, vec3(x1, bed, -hd), vec3(x1, bed, hd), vec3(x1, a->foot, hd), vec3(x1, a->foot, -hd));
}

// Thin stones stand on their edges around the arch, not all of them have the same length.
static void arch_stones(const arch_t* a) {
    const float hd = 0.5f * ctx.b->d, y = a->foot + a->rise - a->radius;
    const float open = asinf(vm_clamp(a->half / a->radius, 0.0f, 1.0f));
    for (int side = -1; side <= 1; side += 2) {
        for (float angle = -open; angle < open - 0.01f;) {
            const float next = fminf(angle + rnd(0.13f, 0.24f) / a->radius, open), gap = 0.010f / a->radius;
            const float in = a->radius - 0.02f, out = a->radius + RING * rnd(0.72f, 1.0f);
            const float z = (float)side * (hd + rnd(0.02f, 0.06f)), back = (float)side * (hd - 0.05f);
            // left and right for somebody in front of it
            const float a0 = side > 0 ? angle : next - gap, a1 = side > 0 ? next - gap : angle;
            const vec2_t d0 = vec2(sinf(a0), cosf(a0)), d1 = vec2(sinf(a1), cosf(a1));
            const vec2_t p[4] = {
                vec2(a->x + in * d0.x, y + in * d0.y), vec2(a->x + in * d1.x, y + in * d1.y),
                vec2(a->x + out * d1.x, y + out * d1.y), vec2(a->x + out * d0.x, y + out * d0.y),
            };
            use(MATERIAL_GNEISS, shade(0x716E68, 0.22f));
            const float u = rnd(0.0f, 2.0f), w = vm_distance(p[0], p[1]), h = out - in;
            mesh_quad_uv(
                ctx.m, (vec3_t[4]){
                    vec3(p[0].x, p[0].y, z), vec3(p[1].x, p[1].y, z), vec3(p[2].x, p[2].y, z), vec3(p[3].x, p[3].y, z)
                }, (vec2_t[4]){ { u, u }, { u + w, u }, { u + w, u + h }, { u, u + h } }
            );
            for (int i = 0; i < 4; i++) {
                const vec2_t e = p[i], f = p[(i + 1) & 3];
                mesh_quad(ctx.m, vec3(e.x, e.y, back), vec3(f.x, f.y, back), vec3(f.x, f.y, z), vec3(e.x, e.y, z));
            }
            angle = next;
        }
    }
}

// The pier in the river has a sharp edge against the current, for ice and logs.
static void cutwater(uint32_t stone) {
    const building_t* b = ctx.b;
    const float side = b->mirrored ? -1.0f : 1.0f, bed = -b->drop - 1.8f, hp = 0.5f * STONE_PIER;
    const float top = 1.3f - b->drop, z0 = side * (0.5f * b->d - 0.05f), z1 = z0 + side * STONE_CUTWATER;
    const float cap = top + 0.75f;
    // from the left to the right for somebody in front of it
    const float l = -side * hp, r = side * hp;
    use(MATERIAL_MASONRY, stone);
    mesh_wall(ctx.m, vec3(l, bed, z0), vec3(0, bed, z1), vec3(0, top, z1), vec3(l, top, z0), 0.75f);
    mesh_wall(ctx.m, vec3(0, bed, z1), vec3(r, bed, z0), vec3(r, top, z0), vec3(0, top, z1), 0.75f);
    use(MATERIAL_GNEISS, 0x7E7A72);
    mesh_tri(ctx.m, vec3(l, top, z0), vec3(0, top, z1), vec3(0, cap, z0));
    mesh_tri(ctx.m, vec3(0, top, z1), vec3(r, top, z0), vec3(0, cap, z0));
}

// On the other side, the pier is as high as the walls beside the road, and also has cap stones.
static void buttress(uint32_t stone) {
    const building_t* b = ctx.b;
    const float side = b->mirrored ? 1.0f : -1.0f, bed = -b->drop - 1.8f, top = parapet_top(0.0f) + 0.02f;
    const float wall = 0.5f * b->d, depth = STONE_BUTTRESS + 0.05f;
    use(MATERIAL_MASONRY, stone);
    block(0.0f, bed, side * (wall - 0.05f + 0.5f * depth), STONE_PIER, top - bed, depth);
    for (int i = 0; ctx.detail && i < 3; i++) {
        const float w = (STONE_PIER + 0.1f) / 3.0f, d = STONE_BUTTRESS + rnd(0.0f, 0.04f);
        use(MATERIAL_GNEISS, shade(0x7C7973, 0.16f));
        block(((float)i - 1.0f) * w, top - 0.01f, side * (wall + 0.05f + 0.5f * d), w - 0.012f, rnd(0.07f, 0.10f), d);
    }
}

// flat stones on the walls beside the road
static void cap_stones(void) {
    const building_t* b = ctx.b;
    const float hw = 0.5f * b->w, z = 0.5f * (b->d - STONE_PARAPET);
    for (int side = -1; side <= 1; side += 2) {
        for (float x = -hw - 0.03f; x < hw - 0.05f;) {
            const float next = fminf(x + rnd(0.60f, 1.30f), hw + 0.03f), h = rnd(0.07f, 0.11f);
            const float y = 0.4f * h + rnd(-0.01f, 0.01f), dz = rnd(-0.02f, 0.02f);
            use(MATERIAL_GNEISS, shade(0x7C7973, 0.16f));
            mesh_beam(
                ctx.m, vec3(x, parapet_top(x) + y, (float)side * z + dz),
                vec3(next - 0.012f, parapet_top(next) + y, (float)side * z + dz), STONE_PARAPET + 0.09f, h
            );
            x = next;
        }
    }
}

static void stone_bridge(void) {
    const uint32_t stone = 0x74706A;
    const arch_t arches[2] = { make_arch(-1), make_arch(1) };
    spandrels(arches, stone);
    cutwater(stone);
    buttress(stone);
    for (int i = 0; i < 2; i++) {
        below_arch(&arches[i], 0x625F59);
        if (ctx.detail) {
            arch_stones(&arches[i]);
        }
    }
    if (ctx.detail) {
        cap_stones();
    }
}

void bridge_mesh(void) {
    if (ctx.b->style == STYLE_STONE) {
        stone_bridge();
    } else {
        wooden_bridge();
    }
}
