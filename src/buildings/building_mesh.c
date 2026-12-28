// LLM maintained
#include "buildings/building_mesh.h"
#include "procgen/materials.h"
#include "base/noise.h"
#include "base/rng.h"
#include "world/ground.h"

#define WINDOW_COLOR (0x3A3A34)

// what is currently built
static struct {
    mesh_t* m;
    const building_t* b;
    rng_t rng, detail_rng;
    bool detail;
} ctx;

static float rnd(float lo, float hi) {
    return rng_range(&ctx.rng, lo, hi);
}

static bool chance(float p) {
    return rng_float(&ctx.rng) < p;
}

// Before and after random numbers for details: the simple mesh doesn't have them, but the rest must be the same.
static void swap_rng(void) {
    const rng_t tmp = ctx.rng;
    ctx.rng = ctx.detail_rng;
    ctx.detail_rng = tmp;
}

static void use(int material, uint32_t tint) {
    ctx.m->material = (uint8_t)material;
    ctx.m->tint = tint;
}

// a bit brighter or darker, each building is different
static uint32_t shade(uint32_t tint, float range) {
    const float k = 1.0f + rnd(-range, range), warm = rnd(-0.5f, 0.5f) * range;
    const int r = clampi((int)((float)((tint >> 16) & 255) * (k + warm)), 0, 255);
    const int g = clampi((int)((float)((tint >> 8) & 255) * k), 0, 255);
    const int b = clampi((int)((float)(tint & 255) * (k - warm)), 0, 255);
    return (uint32_t)(r << 16 | g << 8 | b);
}

//=== parts ====================================================================
typedef struct { float x0, x1, y0, y1, z0, z1; } box_t;

// four walls without top and bottom
static void walls(box_t b) {
    mesh_t* m = ctx.m;
    const float ao = 0.72f;
    mesh_wall(m, vec3(b.x0, b.y0, b.z1), vec3(b.x1, b.y0, b.z1), vec3(b.x1, b.y1, b.z1), vec3(b.x0, b.y1, b.z1), ao);
    mesh_wall(m, vec3(b.x1, b.y0, b.z0), vec3(b.x0, b.y0, b.z0), vec3(b.x0, b.y1, b.z0), vec3(b.x1, b.y1, b.z0), ao);
    mesh_wall(m, vec3(b.x1, b.y0, b.z1), vec3(b.x1, b.y0, b.z0), vec3(b.x1, b.y1, b.z0), vec3(b.x1, b.y1, b.z1), ao);
    mesh_wall(m, vec3(b.x0, b.y0, b.z0), vec3(b.x0, b.y0, b.z1), vec3(b.x0, b.y1, b.z1), vec3(b.x0, b.y1, b.z0), ao);
}

static void block(float x, float y, float z, float w, float h, float d) {
    mesh_box(ctx.m, vec3(x, y + 0.5f * h, z), vec3(w, h, d));
}

// goes into the ground, because the terrain isn't flat everywhere
static void plinth(box_t b, float height) {
    use(MATERIAL_MASONRY, 0x7A7874);
    walls((box_t){ b.x0 - 0.08f, b.x1 + 0.08f, -2.5f, height, b.z0 - 0.08f, b.z1 + 0.08f });
}

typedef struct {
    float x0, x1, z0, z1;       // walls
    float y, rise;              // top of the walls, height of the roof above
    float eave, verge;          // how much it extends over the walls: at the sides, and at the gables
    float hip;                  // 0: gable, 1: the roof is also sloped at the ends
    float thick;
    int material;
    uint32_t tint;
} roof_t;

// the ridge is along x
static void roof(const roof_t* r) {
    mesh_t* m = ctx.m;
    use(r->material, r->tint);
    const float zc = 0.5f * (r->z0 + r->z1), half = 0.5f * (r->z1 - r->z0);
    const float slope = r->rise / half, t = r->thick * sqrtf(1.0f + slope * slope);
    const float x0 = r->x0 - r->verge, x1 = r->x1 + r->verge;
    const float ze = half + r->eave, ye = r->y - r->eave * slope;
    const float top = r->y + r->rise;
    // the hip starts at this height
    const float yh = mix(top, ye, r->hip), zh = ze * r->hip, inset = (top - yh) * 0.75f;
    const float rx0 = x0 + inset, rx1 = x1 - inset;
    for (int side = -1; side <= 1; side += 2) {
        const float s = (float)side;
        const float a = side > 0 ? x0 : x1, b = side > 0 ? x1 : x0, ra = side > 0 ? rx0 : rx1,
                    rb = side > 0 ? rx1 : rx0;
        const vec3_t e0 = vec3(a, ye + t, zc + s * ze), e1 = vec3(b, ye + t, zc + s * ze);
        const vec3_t h0 = vec3(a, yh + t, zc + s * zh), h1 = vec3(b, yh + t, zc + s * zh);
        const vec3_t r0 = vec3(ra, top + t, zc), r1 = vec3(rb, top + t, zc);
        if (r->hip < 1.0f) {
            mesh_wall(m, e0, e1, h1, h0, 0.85f);
        }
        if (r->hip > 0.0f) {
            mesh_quad(m, h0, h1, r1, r0);
        }
        if (ctx.detail) {
            // edge and lower side
            const vec3_t d = vec3(0, -t, 0);
            const vec3_t l0 = vm_add(e0, d), l1 = vm_add(e1, d), g0 = vm_add(h0, d), g1 = vm_add(h1, d);
            mesh_quad(m, l0, l1, e1, e0);
            if (r->hip < 1.0f) {
                mesh_quad(m, g0, l0, e0, h0);
                mesh_quad(m, l1, g1, h1, e1);
                m->tint = 0x40382E;
                mesh_quad(m, l1, l0, g0, g1);
                m->tint = r->tint;
            }
        }
    }
    if (r->hip > 0.0f) {
        mesh_tri(m, vec3(x0, yh + t, zc - zh), vec3(x0, yh + t, zc + zh), vec3(rx0, top + t, zc));
        mesh_tri(m, vec3(x1, yh + t, zc + zh), vec3(x1, yh + t, zc - zh), vec3(rx1, top + t, zc));
    }
}

// the wall below the roof at both ends
static void gables(const roof_t* r, int material, uint32_t tint, float ext) {
    mesh_t* m = ctx.m;
    use(material, tint);
    const float zc = 0.5f * (r->z0 + r->z1), half = 0.5f * (r->z1 - r->z0);
    const float k = sat(1.0f - r->hip * 1.05f), y1 = r->y + r->rise * k, z = half * (1.0f - k);
    const float x0 = r->x0 - ext, x1 = r->x1 + ext;
    mesh_quad(m, vec3(x0, r->y, zc - half), vec3(x0, r->y, zc + half), vec3(x0, y1, zc + z), vec3(x0, y1, zc - z));
    mesh_quad(m, vec3(x1, r->y, zc + half), vec3(x1, r->y, zc - half), vec3(x1, y1, zc - z), vec3(x1, y1, zc + z));
}

// four sided, the ridge is a point
static void pyramid(float x, float z, float w, float d, float y, float rise, float over, int material, uint32_t tint) {
    use(material, tint);
    mesh_t* m = ctx.m;
    const float hx = 0.5f * w + over, hz = 0.5f * d + over, y0 = y - over * 0.8f;
    const vec3_t p[4] = { vec3(x - hx, y0, z + hz), vec3(x + hx, y0, z + hz), vec3(x + hx, y0, z - hz),
                          vec3(x - hx, y0, z - hz) };
    const vec3_t top = vec3(x, y + rise, z);
    for (int i = 0; i < 4; i++) {
        mesh_tri(m, p[i], p[(i + 1) & 3], top);
    }
    m->tint = 0x40382E;
    mesh_quad(m, p[3], p[2], p[1], p[0]);
}

// Windows and doors are this far in front of the wall, but behind the front of their frame. With less, the depth buffer
// can't separate them from the wall in the distance.
#define WINDOW_OFFSET (0.045f)

// A rectangle on a wall, 'side': 0 is +z, 1 is +x, 2 is -z, 3 is -x. 'u' is the position along the wall.
typedef struct { int side; float wall; float u, y, w, h; } opening_t;

static vec3_t on_wall(const opening_t* o, float u, float y, float out) {
    switch (o->side) {
        case 0: return vec3(u, y, o->wall + out);
        case 1: return vec3(o->wall + out, y, -u);
        case 2: return vec3(-u, y, o->wall - out);
        default: return vec3(o->wall - out, y, u);
    }
}

static void panel(const opening_t* o, float out) {
    const float a = o->u - 0.5f * o->w, b = o->u + 0.5f * o->w;
    mesh_quad(
        ctx.m, on_wall(o, a, o->y, out), on_wall(o, b, o->y, out), on_wall(o, b, o->y + o->h, out),
        on_wall(o, a, o->y + o->h, out)
    );
}

// a frame of beams around an opening
static void frame(const opening_t* o, float size, int material, uint32_t tint) {
    use(material, tint);
    const float a = o->u - 0.5f * o->w, b = o->u + 0.5f * o->w, y0 = o->y, y1 = o->y + o->h, e = 0.5f * size,
                out = 0.03f;
    mesh_beam(ctx.m, on_wall(o, a - e, y0, out), on_wall(o, a - e, y1, out), size, 0.12f);
    mesh_beam(ctx.m, on_wall(o, b + e, y0, out), on_wall(o, b + e, y1, out), size, 0.12f);
    mesh_beam(ctx.m, on_wall(o, a - size, y1 + e, out), on_wall(o, b + size, y1 + e, out), 0.12f, size);
    if (y0 > 0.4f) {
        mesh_beam(
            ctx.m, on_wall(o, a - size, y0 - e, out + 0.02f), on_wall(o, b + size, y0 - e, out + 0.02f), 0.16f, size
        );
    }
}

static void window(opening_t o, uint32_t timber) {
    if (!ctx.detail) {
        return;
    }
    use(MESH_WINDOW, WINDOW_COLOR);
    panel(&o, WINDOW_OFFSET);
    frame(&o, 0.10f, MATERIAL_PLANKS, timber);
    // shutter
    swap_rng();
    if (chance(0.45f)) {
        use(MATERIAL_PLANKS, timber);
        opening_t s = o;
        s.u += (chance(0.5f) ? 1.0f : -1.0f) * (o.w + 0.12f);
        panel(&s, 0.07f);
    }
    swap_rng();
}

static void door(opening_t o, uint32_t timber) {
    if (!ctx.detail) {
        return;
    }
    swap_rng();
    use(MATERIAL_PLANKS, shade(0x6E5E4C, 0.15f));
    swap_rng();
    panel(&o, WINDOW_OFFSET);
    frame(&o, 0.16f, MATERIAL_PLANKS, timber);
}

// with a pointed arch
static void church_window(opening_t o) {
    if (!ctx.detail) {
        return;
    }
    mesh_t* m = ctx.m;
    const float a = o.u - 0.5f * o.w, b = o.u + 0.5f * o.w, y = o.y + o.h - o.w * 0.9f;
    for (int pass = 0; pass < 2; pass++) {
        const float g = pass == 0 ? 0.16f : 0.0f, out = (pass == 0 ? 1.0f : 2.0f) * WINDOW_OFFSET;
        use(pass == 0 ? MATERIAL_MASONRY : MESH_WINDOW, pass == 0 ? 0x9A948A : 0x30343C);
        const vec3_t p0 = on_wall(&o, a - g, o.y - g, out), p1 = on_wall(&o, b + g, o.y - g, out);
        const vec3_t p2 = on_wall(&o, b + g, y, out), p3 = on_wall(&o, a - g, y, out);
        mesh_quad(m, p0, p1, p2, p3);
        // two curved sides, approximated
        const vec3_t q2 = on_wall(&o, mix(o.u, b + g, 0.68f), y + o.w * 0.55f, out),
                     q3 = on_wall(&o, mix(o.u, a - g, 0.68f), y + o.w * 0.55f, out);
        mesh_quad(m, p3, p2, q2, q3);
        mesh_tri(m, q3, q2, on_wall(&o, o.u, o.y + o.h + g, out));
    }
}

static void chimney(float x, float z, float y0, float y1) {
    use(MATERIAL_MASONRY, 0x6E6660);
    block(x, y0, z, 0.8f, y1 - y0, 0.8f);
}

//=== farms ====================================================================
static uint32_t old_wood(void) {
    return shade(0x746A5E, 0.18f);
}

static void add_thatch(const roof_t* base, box_t b, float rise, float hip) {
    roof_t r = *base;
    const bool shingles = chance(0.35f);
    r.x0 = b.x0;
    r.x1 = b.x1;
    r.z0 = b.z0;
    r.z1 = b.z1;
    r.y = b.y1;
    r.rise = rise;
    r.hip = hip;
    r.material = shingles ? MATERIAL_SHINGLES : MATERIAL_THATCH;
    r.tint = shade(shingles ? 0x7C776E : 0x7E7A72, 0.14f);
    r.thick = shingles ? 0.10f : 0.28f;
    r.eave = shingles ? 0.55f : 0.65f;
    r.verge = 0.45f;
    roof(&r);
    gables(&r, MATERIAL_PLANKS, old_wood(), 0.02f);
}

// house and stable below the same roof, made of logs
static void farmhouse(void) {
    const building_t* b = ctx.b;
    const box_t w = { -0.5f * b->w, 0.5f * b->w, 0.0f, b->h, -0.5f * b->d, 0.5f * b->d };
    plinth(w, 0.35f);
    const uint32_t wood = old_wood();
    const float split = rnd(0.02f, 0.14f) * b->w;
    // the living room is made of logs, the kitchen and stable have clay or stone walls
    use(MATERIAL_LOGS, wood);
    walls((box_t){ w.x0, split, 0.35f, w.y1, w.z0, w.z1 });
    const bool clay = chance(0.6f);
    use(clay ? MATERIAL_PLASTER : MATERIAL_MASONRY, shade(clay ? 0x8A8272 : 0x807C76, 0.08f));
    walls((box_t){ split, w.x1, 0.35f, w.y1, w.z0, w.z1 });
    add_thatch(&(roof_t){ 0 }, w, b->d * rnd(0.52f, 0.60f), chance(0.7f) ? rnd(0.25f, 0.42f) : 0.0f);
    if (!ctx.detail) {
        return;
    }
    // beam ends below the roof
    use(MATERIAL_PLANKS, wood);
    for (float x = w.x0 + 0.5f; x < w.x1; x += 1.4f) {
        block(x, w.y1 - 0.22f, 0.0f, 0.18f, 0.2f, b->d + 0.7f);
    }
    door((opening_t){ 0, w.z1, split + 0.9f, 0.0f, 1.1f, 1.95f }, wood);
    door((opening_t){ 0, w.z1, 0.5f * (split + w.x1) + 1.6f, 0.0f, 1.5f, 2.1f }, wood);
    const int num = (int)((split - w.x0) / 1.9f);
    for (int i = 0; i < num; i++) {
        const float x = mix(w.x0 + 1.0f, split - 0.8f, num > 1 ? step01(i, num) : 0.5f);
        window((opening_t){ 0, w.z1, x, 1.15f, 0.62f, 0.62f }, wood);
        window((opening_t){ 2, w.z0, -x, 1.15f, 0.55f, 0.55f }, wood);
    }
    window((opening_t){ 3, w.x0, -0.25f * b->d, 1.15f, 0.62f, 0.62f }, wood);
    window((opening_t){ 3, w.x0, 0.2f * b->d, 1.15f, 0.62f, 0.62f }, wood);
    window((opening_t){ 3, w.x0 - 0.02f, 0.0f, w.y1 + 0.7f, 0.6f, 0.6f }, wood);
    // a bench next to the door
    use(MATERIAL_PLANKS, wood);
    block(split - 1.3f, 0.42f, w.z1 + 0.35f, 1.7f, 0.07f, 0.4f);
    block(split - 1.9f, 0.0f, w.z1 + 0.35f, 0.12f, 0.42f, 0.35f);
    block(split - 0.7f, 0.0f, w.z1 + 0.35f, 0.12f, 0.42f, 0.35f);
    if (chance(0.5f)) {
        chimney(split + 0.8f, -0.4f, w.y1, w.y1 + b->d * 0.56f + 0.8f);
    }
}

static void barn(void) {
    const building_t* b = ctx.b;
    const box_t w = { -0.5f * b->w, 0.5f * b->w, 0.0f, b->h, -0.5f * b->d, 0.5f * b->d };
    plinth(w, 0.4f);
    const uint32_t wood = old_wood();
    use(chance(0.35f) ? MATERIAL_LOGS : MATERIAL_PLANKS, wood);
    walls((box_t){ w.x0, w.x1, 0.4f, w.y1, w.z0, w.z1 });
    add_thatch(&(roof_t){ 0 }, w, b->d * rnd(0.52f, 0.62f), chance(0.5f) ? 0.3f : 0.0f);
    if (!ctx.detail) {
        return;
    }
    const float x = rnd(-0.15f, 0.15f) * b->w;
    for (int side = 0; side <= 2; side += 2) {
        const float wall = side == 0 ? w.z1 : w.z0, u = side == 0 ? x : -x;
        door((opening_t){ side, wall, u - 0.8f, 0.0f, 1.55f, b->h - 0.5f }, wood);
        door((opening_t){ side, wall, u + 0.8f, 0.0f, 1.55f, b->h - 0.5f }, wood);
    }
    use(MATERIAL_PLANKS, wood);
    for (int i = 0; i < 4; i++) {
        const float px = (i & 1) ? w.x1 : w.x0, pz = (i & 2) ? w.z1 : w.z0;
        block(px, 0.0f, pz, 0.26f, w.y1, 0.26f);
    }
}

static void shed(void) {
    const building_t* b = ctx.b;
    const box_t w = { -0.5f * b->w, 0.5f * b->w, 0.0f, b->h, -0.5f * b->d, 0.5f * b->d };
    const uint32_t wood = old_wood();
    plinth(w, 0.25f);
    use(chance(0.4f) ? MATERIAL_LOGS : MATERIAL_PLANKS, wood);
    walls((box_t){ w.x0, w.x1, 0.25f, w.y1, w.z0, w.z1 });
    add_thatch(&(roof_t){ 0 }, w, b->d * 0.5f, 0.0f);
    door((opening_t){ 0, w.z1, rnd(-0.25f, 0.25f) * b->w, 0.0f, 1.5f, 1.9f }, wood);
}

//=== towns ====================================================================
// the street is at -x
static void townhouse(void) {
    const building_t* b = ctx.b;
    const int storeys = townhouse_storeys(b);
    const float d = b->d - 0.06f;
    const uint32_t wood = shade(0x6A5848, 0.2f), wall = shade(0x8E8878, 0.12f);
    box_t w = { -0.5f * b->w, 0.5f * b->w, 0.0f, STOREY_HEIGHT + 0.2f, -0.5f * d, 0.5f * d };
    plinth(w, 0.4f);
    const bool stone = chance(0.55f);
    use(stone ? MATERIAL_PLASTER : MATERIAL_FRAMEWORK, stone ? wall : shade(0x848078, 0.1f));
    walls((box_t){ w.x0, w.x1, 0.4f, w.y1, w.z0, w.z1 });
    door((opening_t){ 3, w.x0, -0.22f * d, 0.0f, 1.7f, 2.15f }, wood);
    window((opening_t){ 3, w.x0, 0.12f * d, 1.0f, 0.75f, 0.9f }, wood);
    window((opening_t){ 3, w.x0, 0.32f * d, 1.0f, 0.75f, 0.9f }, wood);
    door((opening_t){ 1, w.x1, 0.1f * d, 0.0f, 1.1f, 2.0f }, wood);
    const uint32_t upper = shade(0x88847A, 0.1f);
    for (int i = 1; i < storeys; i++) {
        // each storey extends a bit over the street
        w.y0 = w.y1;
        w.y1 += STOREY_HEIGHT;
        w.x0 -= 0.32f;
        use(MATERIAL_PLANKS, wood);
        if (ctx.detail) {
            for (float z = w.z0 + 0.2f; z < w.z1; z += 0.75f) {
                block(w.x0 + 0.35f, w.y0 - 0.2f, z, 0.75f, 0.2f, 0.18f);
            }
            block(w.x0 + 0.1f, w.y0, 0.0f, 0.24f, 0.24f, d + 0.04f);
            mesh_quad(
                ctx.m, vec3(w.x0, w.y0, w.z0), vec3(w.x0 + 0.4f, w.y0, w.z0), vec3(w.x0 + 0.4f, w.y0, w.z1),
                vec3(w.x0, w.y0, w.z1)
            );
        }
        use(MATERIAL_FRAMEWORK, upper);
        walls(w);
        const int num = d > 8.0f ? 4 : 3;
        for (int k = 0; k < num; k++) {
            window((opening_t){ 3, w.x0, mix(-0.36f, 0.36f, step01(k, num)) * d, w.y0 + 0.95f, 0.7f, 0.95f }, wood);
            window((opening_t){ 1, w.x1, mix(-0.30f, 0.30f, step01(k, num)) * d, w.y0 + 0.95f, 0.6f, 0.8f }, wood);
        }
    }
    roof_t r = {
        .x0 = w.x0,
        .x1 = w.x1,
        .z0 = w.z0,
        .z1 = w.z1,
        .y = w.y1,
        .rise = d * rnd(0.72f, 0.86f),
        .eave = 0.12f,
        .verge = 0.35f,
        .hip = chance(0.25f) ? 0.25f : 0.0f,
        .thick = 0.10f,
        .material = MATERIAL_SHINGLES,
        .tint = shade(0x7A7268, 0.18f),
    };
    roof(&r);
    gables(&r, chance(0.6f) ? MATERIAL_FRAMEWORK : MATERIAL_PLANKS, chance(0.6f) ? upper : wood, 0.02f);
    window((opening_t){ 3, w.x0 - 0.03f, -0.13f * d, w.y1 + 0.6f, 0.6f, 0.75f }, wood);
    window((opening_t){ 3, w.x0 - 0.03f, 0.13f * d, w.y1 + 0.6f, 0.6f, 0.75f }, wood);
    window((opening_t){ 3, w.x0 - 0.03f, 0.0f, w.y1 + 0.36f * r.rise + 0.8f, 0.5f, 0.6f }, wood);
    chimney(rnd(-0.2f, 0.3f) * b->w, rnd(-0.12f, 0.12f) * d, w.y1 + 0.6f * r.rise, w.y1 + r.rise + 0.9f);
}

//=== churches =================================================================
static void buttress(float x, float z, float dir_x, float dir_z, float h) {
    if (!ctx.detail) {
        return;
    }
    use(MATERIAL_MASONRY, 0x8A867E);
    const float w = 0.75f, l = 1.1f;
    const float sx = dir_x != 0.0f ? l : w, sz = dir_x != 0.0f ? w : l;
    block(x + dir_x * 0.5f * l, -1.0f, z + dir_z * 0.5f * l, sx, h * 0.55f + 1.0f, sz);
    block(
        x + dir_x * 0.28f * l, h * 0.55f, z + dir_z * 0.28f * l, dir_x != 0.0f ? 0.6f * l : w, h * 0.32f,
        dir_x != 0.0f ? w : 0.6f * l
    );
}

// half of an octagon at the east end
static void apse(float x, float r, float h, float rise, uint32_t wall, uint32_t tint) {
    mesh_t* m = ctx.m;
    const float k = 0.41421f * r;
    const vec2_t p[6] = { vec2(x, r), vec2(x + k, r), vec2(x + r, k), vec2(x + r, -k), vec2(x + k, -r), vec2(x, -r) };
    for (int i = 0; i < 5; i++) {
        const vec2_t a = p[i], b = p[i + 1];
        use(MATERIAL_PLASTER, wall);
        mesh_wall(m, vec3(a.x, -1.0f, a.y), vec3(b.x, -1.0f, b.y), vec3(b.x, h, b.y), vec3(a.x, h, a.y), 0.75f);
        use(MATERIAL_SHINGLES, tint);
        const float o = 1.06f;
        mesh_tri(
            m, vec3(x + (a.x - x) * o, h - 0.1f, a.y * o), vec3(x + (b.x - x) * o, h - 0.1f, b.y * o),
            vec3(x, h + rise, 0.0f)
        );
    }
    church_window((opening_t){ 1, x + r, 0.0f, h * 0.30f, 0.9f, h * 0.52f });
}

static void spire(float x, float z, float w, float y, float rise, uint32_t tint) {
    // from a square to an octagon
    use(MATERIAL_SHINGLES, tint);
    mesh_t* m = ctx.m;
    const float h = 0.5f * w + 0.3f, y1 = y + 0.22f * rise, r = 0.36f * w;
    const vec3_t top = vec3(x, y + rise, z);
    vec3_t oct[8];
    for (int i = 0; i < 8; i++) {
        const float a = step_angle(i, 8) + VECMATH_PI / 8.0f;
        oct[i] = vec3(x + r * cosf(a), y1, z + r * sinf(a));
    }
    for (int i = 0; i < 8; i++) {
        mesh_tri(m, oct[(i + 1) & 7], oct[i], top);
    }
    // corner k is between the sides 2k and 2k+1
    const vec3_t c[4] = { vec3(x + h, y, z + h), vec3(x - h, y, z + h), vec3(x - h, y, z - h), vec3(x + h, y, z - h) };
    for (int k = 0; k < 4; k++) {
        const vec3_t a = oct[2 * k], b = oct[2 * k + 1], e = oct[(2 * k + 2) & 7];
        mesh_tri(m, b, a, c[k]);
        mesh_quad(m, c[(k + 1) & 3], c[k], b, e);
    }
    use(MESH_PLAIN, 0xB08A30);
    mesh_tube(m, vec3(x, y + rise - 0.3f, z), vec3(x, y + rise + 1.5f, z), 0.06f, 0.04f, 5, true);
    block(x, y + rise + 0.95f, z, 0.08f, 0.1f, 0.8f);
}

static void church(void) {
    const building_t* b = ctx.b;
    const uint32_t wall = shade(0x9A9486, 0.06f), tint = shade(0x6E6860, 0.12f);
    const bool has_tower = b->style == STYLE_TOWER;
    const float tw = has_tower ? 0.52f * b->d : 0.0f, hd = 0.5f * b->d, x0 = -0.5f * b->w;
    const float nave0 = has_tower ? x0 + tw - 0.4f : x0, nave1 = x0 + 0.68f * b->w, choir1 = 0.5f * b->w - 0.33f * b->d;
    const float rise = 0.86f * b->d;
    use(MATERIAL_PLASTER, wall);
    walls((box_t){ nave0, nave1, -1.0f, b->h, -hd, hd });
    roof_t r = {
        .x0 = nave0, .x1 = nave1, .z0 = -hd, .z1 = hd, .y = b->h, .rise = rise, .eave = 0.35f, .verge = 0.15f,
        .thick = 0.10f, .material = MATERIAL_SHINGLES, .tint = tint,
    };
    roof(&r);
    gables(&r, MATERIAL_PLASTER, wall, 0.0f);
    // the choir is narrower
    const float cd = 0.33f * b->d, ch = b->h * 0.95f;
    use(MATERIAL_PLASTER, wall);
    walls((box_t){ nave1 - 0.1f, choir1, -1.0f, ch, -cd, cd });
    r.x0 = nave1 - 0.1f;
    r.x1 = choir1;
    r.z0 = -cd;
    r.z1 = cd;
    r.y = ch;
    r.rise = rise * 0.7f;
    r.verge = 0.0f;
    roof(&r);
    apse(choir1, cd, ch, r.rise, wall, tint);
    // tower
    const float th = b->h + rise * 1.02f + 2.5f, tx = x0 + 0.5f * tw;
    if (has_tower) {
        use(MATERIAL_MASONRY, 0x86827A);
        walls((box_t){ x0, x0 + tw, -1.2f, th, -0.5f * tw, 0.5f * tw });
        spire(tx, 0.0f, tw, th, 1.9f * tw, tint);
    } else {
        // a wooden turret for the bell, in the west
        const float w = 0.17f * b->d, x = nave0 + 0.30f * (nave1 - nave0), top = b->h + rise + 1.7f;
        use(MATERIAL_SHINGLES, tint);
        walls((box_t){ x - w, x + w, top - 3.6f, top, -w, w });
        spire(x, 0.0f, 2.0f * w, top, 4.6f * w, tint);
    }
    if (!ctx.detail) {
        return;
    }
    const int num = (int)((nave1 - nave0) / 4.0f);
    for (int i = 0; i < num; i++) {
        const float x = mix(nave0 + 2.0f, nave1 - 2.0f, num > 1 ? step01(i, num) : 0.5f);
        church_window((opening_t){ 0, hd, x, b->h * 0.34f, 1.0f, b->h * 0.5f });
        church_window((opening_t){ 2, -hd, -x, b->h * 0.34f, 1.0f, b->h * 0.5f });
        buttress(x + 0.5f * (nave1 - nave0) / (float)num, hd, 0.0f, 1.0f, b->h);
        buttress(x + 0.5f * (nave1 - nave0) / (float)num, -hd, 0.0f, -1.0f, b->h);
    }
    for (int side = 0; side < 4 && has_tower; side++) {
        const float at = side == 0 || side == 2 ? (side == 0 ? 0.5f * tw : -0.5f * tw) : (side == 1 ? x0 + tw : x0);
        const float u = side == 0 ? tx : (side == 2 ? -tx : 0.0f);
        church_window((opening_t){ side, at, u - 0.55f, th - 2.7f, 0.75f, 1.9f });
        church_window((opening_t){ side, at, u + 0.55f, th - 2.7f, 0.75f, 1.9f });
    }
    // entrance in the west, and one in the south
    const uint32_t wood = 0x5E4C3C;
    door((opening_t){ 3, x0, 0.0f, 0.0f, 1.7f, 2.7f }, wood);
    door((opening_t){ 0, hd, nave0 + 0.6f * (nave1 - nave0) / (float)num, 0.0f, 1.3f, 2.3f }, wood);
}

// The church of the monks has no tower, only a small one on the roof.
static void abbey(void) {
    const building_t* b = ctx.b;
    const uint32_t wall = 0x96907F, tint = 0x6C675F;
    const float hd = 0.27f * b->d, x0 = -0.5f * b->w, x1 = 0.5f * b->w - hd, rise = 0.62f * b->d;
    use(MATERIAL_MASONRY, wall);
    walls((box_t){ x0, x1, -1.0f, b->h, -hd, hd });
    roof_t r = {
        .x0 = x0, .x1 = x1, .z0 = -hd, .z1 = hd, .y = b->h, .rise = rise, .eave = 0.3f, .verge = 0.1f,
        .thick = 0.1f, .material = MATERIAL_SHINGLES, .tint = tint,
    };
    roof(&r);
    gables(&r, MATERIAL_MASONRY, wall, 0.0f);
    apse(x1, hd, b->h, rise, wall, tint);
    // aisles with a flat roof on both sides
    const float ax1 = 0.18f * b->w, ah = 0.5f * b->h, az = 0.5f * b->d;
    for (int side = -1; side <= 1; side += 2) {
        const float s = (float)side;
        use(MATERIAL_MASONRY, wall);
        walls((box_t){ x0, ax1, -1.0f, ah, side > 0 ? hd - 0.2f : -az, side > 0 ? az : -hd + 0.2f });
        use(MATERIAL_SHINGLES, tint);
        const vec3_t e0 = vec3(x0 - 0.1f, ah - 0.1f, s * (az + 0.35f)), e1 = vec3(ax1, ah - 0.1f, s * (az + 0.35f));
        const vec3_t t0 = vec3(x0 - 0.1f, ah + 2.6f, s * hd), t1 = vec3(ax1, ah + 2.6f, s * hd);
        mesh_quad(ctx.m, side > 0 ? e0 : e1, side > 0 ? e1 : e0, side > 0 ? t1 : t0, side > 0 ? t0 : t1);
        use(MATERIAL_MASONRY, wall);
        if (side > 0) {
            mesh_tri(ctx.m, vec3(x0, ah, hd), vec3(x0, ah, az), vec3(x0, ah + 2.5f, hd));
        } else {
            mesh_tri(ctx.m, vec3(x0, ah, -az), vec3(x0, ah, -hd), vec3(x0, ah + 2.5f, -hd));
        }
    }
    // transept: the ridge is along z, so it's a second roof with exchanged axes
    const float tx = 0.18f * b->w + hd, tz = 0.75f * b->d;
    use(MATERIAL_MASONRY, wall);
    walls((box_t){ tx - hd, tx + hd, -1.0f, b->h, -tz, tz });
    const mat44_t keep = ctx.m->transform;
    const mat44_t turn = frame44(vec3(0, 0, -1), vec3(0, 1, 0), vec3(1, 0, 0), vec3(tx, 0, 0));
    ctx.m->transform = vm_mul(turn, keep);
    r.x0 = -tz;
    r.x1 = tz;
    roof(&r);
    gables(&r, MATERIAL_MASONRY, wall, 0.0f);
    ctx.m->transform = keep;
    use(MATERIAL_SHINGLES, tint);
    walls((box_t){ tx - 1.0f, tx + 1.0f, b->h + rise - 1.5f, b->h + rise + 2.2f, -1.0f, 1.0f });
    spire(tx, 0.0f, 2.0f, b->h + rise + 2.2f, 6.0f, tint);
    if (!ctx.detail) {
        return;
    }
    for (int i = 0; i < 7; i++) {
        const float x = mix(x0 + 2.6f, ax1 - 2.4f, step01(i, 7));
        for (int side = 0; side <= 2; side += 2) {
            const float s = side == 0 ? 1.0f : -1.0f;
            church_window((opening_t){ side, s * hd, s * x, ah + 3.1f, 0.95f, 2.6f });
            church_window((opening_t){ side, s * az, s * x, 1.7f, 0.95f, 3.0f });
            buttress(x + 2.6f, s * az, 0.0f, s, ah);
        }
    }
    for (int i = 0; i < 2; i++) {
        const float x = mix(tx + hd + 2.0f, x1 - 1.0f, (float)i);
        church_window((opening_t){ 0, hd, x, b->h * 0.35f, 1.1f, b->h * 0.5f });
        church_window((opening_t){ 2, -hd, -x, b->h * 0.35f, 1.1f, b->h * 0.5f });
    }
    church_window((opening_t){ 0, tz, tx, b->h * 0.3f, 1.8f, b->h * 0.62f });
    church_window((opening_t){ 2, -tz, -tx, b->h * 0.3f, 1.8f, b->h * 0.62f });
    church_window((opening_t){ 3, x0, 0.0f, b->h * 0.42f, 2.4f, b->h * 0.55f });
    door((opening_t){ 3, x0, 0.0f, 0.0f, 2.2f, 3.4f }, 0x5E4C3C);
}

//=== castle and town wall =====================================================
static void hall(void) {
    const building_t* b = ctx.b;
    const uint32_t wood = 0x64523F, wall = shade(0x8C877C, 0.06f);
    const box_t w = { -0.5f * b->w, 0.5f * b->w, -2.5f, b->h, -0.5f * b->d, 0.5f * b->d };
    const bool plaster = chance(0.5f), timber = b->style == STYLE_TIMBER;
    const int gable = timber ? MATERIAL_FRAMEWORK : (plaster ? MATERIAL_PLASTER : MATERIAL_MASONRY);
    const float split = timber ? 3.0f : b->h;
    use(plaster ? MATERIAL_PLASTER : MATERIAL_MASONRY, wall);
    walls((box_t){ w.x0, w.x1, w.y0, split, w.z0, w.z1 });
    if (timber) {
        use(MATERIAL_FRAMEWORK, 0x88847A);
        walls((box_t){ w.x0 - 0.02f, w.x1 + 0.02f, split, w.y1, w.z0 - 0.02f, w.z1 + 0.02f });
    }
    const roof_t r = {
        .x0 = w.x0, .x1 = w.x1, .z0 = w.z0, .z1 = w.z1, .y = b->h, .rise = 0.75f * b->d, .eave = 0.35f, .verge = 0.1f,
        .hip = chance(0.5f) ? 0.4f : 0.0f, .thick = 0.1f, .material = MATERIAL_SHINGLES, .tint = shade(0x70695F, 0.1f),
    };
    roof(&r);
    gables(&r, gable, timber ? 0x88847A : wall, 0.0f);
    chimney(0.28f * b->w, 0.8f, b->h + 0.5f * r.rise, b->h + r.rise + 1.2f);
    const int storeys = (int)(b->h / 3.2f), num = (int)(b->w / 3.4f);
    door((opening_t){ 0, w.z1, 0.12f * b->w, 0.0f, 1.5f, 2.4f }, wood);
    for (int k = 0; k < storeys; k++) {
        for (int i = 0; i < num; i++) {
            const float x = mix(w.x0 + 1.8f, w.x1 - 1.8f, step01(i, num)), y = (float)k * 3.2f + 1.3f;
            if (k > 0 || fabsf(x - 0.12f * b->w) > 1.6f) {
                window((opening_t){ 0, w.z1, x, y, 0.8f, 1.2f }, wood);
            }
            window((opening_t){ 2, w.z0, -x, y, 0.6f, 1.0f }, wood);
        }
    }
}

// round, with a wooden storey on top. The entrance is high above the ground.
static void keep(void) {
    const building_t* b = ctx.b;
    mesh_t* m = ctx.m;
    const float r = 0.5f * b->w, o = 0.7f, y0 = b->h - 2.4f;
    const int segs = ctx.detail ? 24 : 10;
    use(MATERIAL_MASONRY, 0x807B72);
    mesh_tube(m, vec3(0, -4.0f, 0), vec3(0, y0 + 0.2f, 0), r * 1.06f, r, segs, false);
    use(MATERIAL_PLANKS, 0x5E5042);
    mesh_tube(m, vec3(0, b->h, 0), vec3(0, y0, 0), r + o, r + o, segs, true);
    use(MATERIAL_SHINGLES, 0x6A635A);
    mesh_tube(m, vec3(0, b->h - 0.35f, 0), vec3(0, b->h + 0.95f * b->w, 0), r + o + 0.6f, 0.02f, segs, false);
    if (!ctx.detail) {
        return;
    }
    for (int i = 0; i < 12; i++) {
        const float a = step_angle(i, 12), c = cosf(a), s = sinf(a);
        use(MATERIAL_PLANKS, 0x5E5042);
        mesh_beam(
            m, vec3(c * r, y0 - 1.7f, s * r), vec3(c * (r + o), y0, s * (r + o)), 0.2f, 0.2f
        );
        if (i & 1) {
            use(MESH_WINDOW, 0x282622);
            mesh_beam(
                m, vec3(c * (r + o - 0.2f), y0 + 1.0f, s * (r + o - 0.2f)),
                vec3(c * (r + o + 0.03f), y0 + 1.0f, s * (r + o + 0.03f)), 0.6f, 0.7f
            );
        }
    }
    door((opening_t){ 0, r + 0.02f, 0.0f, 6.2f, 1.0f, 1.9f }, 0x5E5042);
    use(MATERIAL_PLANKS, 0x5E5042);
    block(0.0f, 6.0f, r + 0.6f, 2.2f, 0.2f, 1.4f);
}

static void tower(void) {
    const building_t* b = ctx.b;
    const float hw = 0.5f * b->w;
    const uint32_t tint = shade(0x6A635A, 0.1f);
    const bool round = (b->seed & 3) == 0;
    use(MATERIAL_MASONRY, shade(0x827D74, 0.06f));
    if (round) {
        mesh_tube(ctx.m, vec3(0, -4.0f, 0), vec3(0, b->h, 0), hw * 1.08f, hw, ctx.detail ? 16 : 8, false);
        use(MATERIAL_SHINGLES, tint);
        mesh_tube(
            ctx.m, vec3(0, b->h - 0.3f, 0), vec3(0, b->h + 1.15f * b->w, 0), hw + 0.45f, 0.02f, ctx.detail ? 16 : 8,
            false
        );
    } else {
        walls((box_t){ -hw, hw, -4.0f, b->h, -hw, hw });
        pyramid(0.0f, 0.0f, b->w, b->w, b->h, 0.95f * b->w, 0.4f, MATERIAL_SHINGLES, tint);
    }
    if (ctx.detail) {
        for (int side = 0; side < 4; side++) {
            const float wall = (side == 0 || side == 1) ? hw : -hw;
            use(MESH_WINDOW, 0x282622);
            panel(&(opening_t){ side, wall, 0.0f, b->h - 1.9f, 0.35f, 1.1f }, 0.05f);
            panel(&(opening_t){ side, wall, 0.0f, b->h - 5.2f, 0.25f, 1.0f }, 0.12f);
        }
    }
}

// the road goes through along z
static void gate(void) {
    const building_t* b = ctx.b;
    const float hw = 0.5f * b->w, hd = 0.5f * b->d, g = 0.5f * GATE_WIDTH, spring = 2.6f, crown = 4.3f;
    mesh_t* m = ctx.m;
    const uint32_t stone = 0x827D74;
    use(MATERIAL_MASONRY, stone);
    // deep enough for the steep slope at the northern gate of the castle
    walls((box_t){ -hw, -g, -9.0f, crown + 0.5f, -hd, hd });
    walls((box_t){ g, hw, -9.0f, crown + 0.5f, -hd, hd });
    walls((box_t){ -hw, hw, crown + 0.5f, b->h, -hd, hd });
    enum { SEGS = 8 };
    for (int i = 0; i < SEGS; i++) {
        const float a0 = VECMATH_PI * (float)i / SEGS, a1 = VECMATH_PI * (float)(i + 1) / SEGS;
        const float x0 = -g * cosf(a0), x1 = -g * cosf(a1);
        const float y0 = spring + (crown - spring) * sinf(a0), y1 = spring + (crown - spring) * sinf(a1);
        const float top = crown + 0.5f;
        use(MATERIAL_MASONRY, stone);
        mesh_quad(m, vec3(x0, y0, hd), vec3(x1, y1, hd), vec3(x1, top, hd), vec3(x0, top, hd));
        mesh_quad(m, vec3(x1, y1, -hd), vec3(x0, y0, -hd), vec3(x0, top, -hd), vec3(x1, top, -hd));
        m->tint = 0x5A564F;
        mesh_quad(m, vec3(x0, y0, -hd), vec3(x1, y1, -hd), vec3(x1, y1, hd), vec3(x0, y0, hd));
    }
    const roof_t r = {
        .x0 = -hw, .x1 = hw, .z0 = -hd, .z1 = hd, .y = b->h, .rise = 0.8f * b->d, .eave = 0.4f, .verge = 0.4f,
        .hip = 1.0f, .thick = 0.1f, .material = MATERIAL_SHINGLES, .tint = 0x6A635A,
    };
    roof(&r);
    if (ctx.detail) {
        for (int side = 0; side <= 2; side += 2) {
            const float wall = side == 0 ? hd : -hd;
            window((opening_t){ side, wall, -1.6f, b->h - 2.6f, 0.6f, 1.0f }, 0x64523F);
            window((opening_t){ side, wall, 1.6f, b->h - 2.6f, 0.6f, 1.0f }, 0x64523F);
        }
        // open doors
        use(MATERIAL_PLANKS, 0x5E4C3C);
        block(-g + 0.12f, 0.0f, hd - 1.2f, 0.14f, spring + 0.6f, 1.8f);
        block(g - 0.12f, 0.0f, hd - 1.2f, 0.14f, spring + 0.6f, 1.8f);
    }
}

// follows the slope between its two ends
static void town_wall(void) {
    const building_t* b = ctx.b;
    mesh_t* m = ctx.m;
    const float hw = 0.5f * b->w, hd = 0.5f * b->d, y0 = -0.5f * b->drop, y1 = 0.5f * b->drop, h = b->h;
    use(MATERIAL_MASONRY, shade(0x807B72, 0.04f));
    mesh_wall(m, vec3(-hw, y0 - 3.5f, hd), vec3(hw, y1 - 3.5f, hd), vec3(hw, y1 + h, hd), vec3(-hw, y0 + h, hd), 0.8f);
    mesh_wall(
        m, vec3(hw, y1 - 3.5f, -hd), vec3(-hw, y0 - 3.5f, -hd), vec3(-hw, y0 + h, -hd), vec3(hw, y1 + h, -hd), 0.8f
    );
    mesh_quad(m, vec3(hw, y1 - 3.5f, hd), vec3(hw, y1 - 3.5f, -hd), vec3(hw, y1 + h, -hd), vec3(hw, y1 + h, hd));
    mesh_quad(m, vec3(-hw, y0 - 3.5f, -hd), vec3(-hw, y0 - 3.5f, hd), vec3(-hw, y0 + h, hd), vec3(-hw, y0 + h, -hd));
    mesh_quad(m, vec3(-hw, y0 + h, hd), vec3(hw, y1 + h, hd), vec3(hw, y1 + h, -hd), vec3(-hw, y0 + h, -hd));
    if (b->style == STYLE_PLAIN) {
        return;
    }
    const int num = (int)(b->w / 1.7f);
    for (int i = 0; i < num; i++) {
        // battlements on the outer side
        const float t = ((float)i + 0.5f) / (float)num;
        block(mix(-hw, hw, t), mix(y0, y1, t) + h - 0.15f, hd - 0.25f, 0.95f, 1.15f, 0.5f);
    }
}

//=== other ====================================================================
static void wheel(vec3_t pos, float r, float width) {
    mesh_t* m = ctx.m;
    use(MATERIAL_PLANKS, 0x5A4E42);
    const int num = 16;
    for (int i = 0; i < num; i++) {
        const float a0 = step_angle(i, num), a1 = step_angle(i + 1, num);
        for (int k = -1; k <= 1; k += 2) {
            const float z = pos.z + 0.5f * (float)k * width;
            mesh_beam(
                m, vec3(pos.x + r * cosf(a0), pos.y + r * sinf(a0), z),
                vec3(pos.x + r * cosf(a1), pos.y + r * sinf(a1), z), 0.08f, 0.32f
            );
            if (i % 2 == 0) {
                mesh_beam(m, vec3(pos.x, pos.y, z), vec3(pos.x + r * cosf(a0), pos.y + r * sinf(a0), z), 0.1f, 0.1f);
            }
        }
        // paddles
        const vec3_t in = vec3(pos.x + 0.86f * r * cosf(a0), pos.y + 0.86f * r * sinf(a0), pos.z);
        const vec3_t out = vec3(pos.x + 1.12f * r * cosf(a0), pos.y + 1.12f * r * sinf(a0), pos.z);
        mesh_beam(m, in, out, i % 4 == 0 ? width : width * 0.98f, 0.05f);
    }
}

static void mill(void) {
    const building_t* b = ctx.b;
    const box_t w = { -0.5f * b->w, 0.5f * b->w, 0.0f, b->h, -0.5f * b->d, 0.5f * b->d };
    const uint32_t wood = old_wood();
    use(MATERIAL_MASONRY, 0x7E7A74);
    walls((box_t){ w.x0, w.x1, -3.0f, 0.5f * b->h, w.z0, w.z1 });
    use(MATERIAL_LOGS, wood);
    walls((box_t){ w.x0, w.x1, 0.5f * b->h, w.y1, w.z0, w.z1 });
    const roof_t r = {
        .x0 = w.x0, .x1 = w.x1, .z0 = w.z0, .z1 = w.z1, .y = w.y1, .rise = 0.6f * b->d, .eave = 0.4f, .verge = 0.4f,
        .thick = 0.1f, .material = MATERIAL_SHINGLES, .tint = shade(0x7A7268, 0.1f),
    };
    roof(&r);
    gables(&r, MATERIAL_PLANKS, wood, 0.02f);
    chimney(0.3f * b->w, 0.6f, w.y1, w.y1 + r.rise + (b->h > 4.0f ? 2.5f : 0.9f));
    const float radius = vm_clamp(0.45f * (b->h + b->drop), 1.3f, 2.3f);
    wheel(vec3(-0.15f * b->w, radius * 1.1f - b->drop - 0.25f, w.z0 - 1.0f), radius, 0.9f);
    use(MATERIAL_PLANKS, 0x5A4E42);
    mesh_tube(
        ctx.m, vec3(-0.15f * b->w, radius * 1.1f - b->drop - 0.25f, w.z0 + 0.1f),
        vec3(-0.15f * b->w, radius * 1.1f - b->drop - 0.25f, w.z0 - 1.7f), 0.16f, 0.16f, 6, true
    );
    door((opening_t){ 0, w.z1, 0.1f * b->w, 0.0f, 1.5f, 2.1f }, wood);
    for (int i = 0; i < 3; i++) {
        window((opening_t){ 0, w.z1, (-0.35f + 0.65f * step01(i, 3)) * b->w + 1.2f, 0.62f * b->h, 0.6f, 0.6f }, wood);
    }
}

static void bridge(void) {
    const building_t* b = ctx.b;
    const float hw = 0.5f * b->w, hd = 0.5f * b->d;
    mesh_t* m = ctx.m;
    // abutments
    use(MATERIAL_MASONRY, 0x7C7870);
    block(-hw + 0.3f, -3.0f, 0.0f, 0.8f, 2.8f, b->d + 0.3f);
    block(hw - 0.3f, -3.0f, 0.0f, 0.8f, 2.8f, b->d + 0.3f);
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
            mesh_beam(m, vec3(x, -4.0f, (float)k * hd * 1.05f), vec3(x, -0.3f, (float)k * (hd - 0.25f)), 0.28f, 0.28f);
        }
        mesh_beam(m, vec3(x, -0.50f, -hd - 0.2f), vec3(x, -0.50f, hd + 0.2f), 0.28f, 0.28f);
        mesh_beam(m, vec3(x, -2.6f, -hd), vec3(x, -0.7f, hd), 0.09f, 0.18f);
    }
    if (b->d > 1.8f) {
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

static void mound(float r, float h, float x, float z, int rings) {
    const int segs = ctx.detail ? 18 : 9;
    for (int i = 0; i < rings; i++) {
        const float a0 = 0.5f * VECMATH_PI * (float)i / (float)rings,
                    a1 = 0.5f * VECMATH_PI * (float)(i + 1) / (float)rings;
        mesh_tube(
            ctx.m, vec3(x, h * sinf(a0) - (i == 0 ? 0.6f : 0.0f), z), vec3(x, h * sinf(a1), z), r * cosf(a0),
            fmaxf(r * cosf(a1), 0.02f), segs, false
        );
    }
}

// a pile of wood, covered with earth
static void kiln(void) {
    const building_t* b = ctx.b;
    use(MATERIAL_SOIL, 0x585450);
    mound(0.42f * b->w, b->h, 0.0f, 0.0f, 5);
    use(MATERIAL_SPRUCE, 0x606060);
    if (ctx.detail) {
        for (int i = 0; i < 14; i++) {
            const float a = step_angle(i, 14), r = 0.44f * b->w;
            mesh_tube(
                ctx.m, vec3(r * cosf(a), -0.1f, r * sinf(a)),
                vec3(0.78f * r * cosf(a + 0.1f), 1.5f, 0.78f * r * sinf(a + 0.1f)), 0.08f, 0.06f, 5, true
            );
        }
    }
}

// a windlass above a shaft, and the pile of stones next to it
static void mine(void) {
    const building_t* b = ctx.b;
    mesh_t* m = ctx.m;
    const float hw = 0.32f * b->w, hd = 0.34f * b->d;
    const uint32_t wood = old_wood();
    use(MATERIAL_PLANKS, wood);
    for (int i = 0; i < 4; i++) {
        block((i & 1) ? hw : -hw, -0.5f, (i & 2) ? hd : -hd, 0.2f, b->h + 0.5f, 0.2f);
    }
    const roof_t r = {
        .x0 = -hw, .x1 = hw, .z0 = -hd, .z1 = hd, .y = b->h, .rise = 1.5f, .eave = 0.5f, .verge = 0.5f,
        .thick = 0.1f, .material = MATERIAL_SHINGLES, .tint = 0x787068,
    };
    roof(&r);
    use(MATERIAL_LOGS, wood);
    walls((box_t){ -1.0f, 1.0f, -0.5f, 0.6f, -0.9f, 0.9f });
    use(MESH_PLAIN, 0x141210);
    mesh_quad(
        m, vec3(-1.0f, 0.45f, 0.9f), vec3(1.0f, 0.45f, 0.9f), vec3(1.0f, 0.45f, -0.9f), vec3(-1.0f, 0.45f, -0.9f)
    );
    use(MATERIAL_SPRUCE, 0x808080);
    mesh_tube(m, vec3(-1.4f, 1.35f, 0), vec3(1.4f, 1.35f, 0), 0.15f, 0.15f, 8, true);
    mesh_tube(m, vec3(-1.25f, -0.2f, 0), vec3(-1.25f, 1.4f, 0), 0.1f, 0.1f, 6, false);
    mesh_tube(m, vec3(1.25f, -0.2f, 0), vec3(1.25f, 1.4f, 0), 0.1f, 0.1f, 6, false);
    use(MATERIAL_ROCK, 0xB8B0A4);
    mound(0.55f * b->w, 1.7f, 1.05f * b->w, 0.2f * b->d, 4);
}

static void well(void) {
    const building_t* b = ctx.b;
    mesh_t* m = ctx.m;
    const float r = 0.42f * b->w;
    use(MATERIAL_MASONRY, 0x84807A);
    mesh_tube(m, vec3(0, -0.8f, 0), vec3(0, 0.85f, 0), r, r, 12, false);
    // the ring on top is flat, the water is a dark disc
    for (int i = 0; i < 12; i++) {
        const float a0 = step_angle(i, 12), a1 = step_angle(i + 1, 12), q = 0.72f * r;
        mesh_quad(
            m, vec3(r * cosf(a1), 0.85f, r * sinf(a1)), vec3(r * cosf(a0), 0.85f, r * sinf(a0)),
            vec3(q * cosf(a0), 0.85f, q * sinf(a0)), vec3(q * cosf(a1), 0.85f, q * sinf(a1))
        );
    }
    use(MESH_PLAIN, 0x15181A);
    mesh_tube(m, vec3(0, 0.4f, 0), vec3(0, 0.55f, 0), 0.74f * r, 0.74f * r, 12, true);
    use(MATERIAL_PLANKS, 0x6A5C4C);
    block(-r - 0.02f, 0.0f, 0.0f, 0.14f, 2.3f, 0.14f);
    block(r + 0.02f, 0.0f, 0.0f, 0.14f, 2.3f, 0.14f);
    mesh_tube(m, vec3(-r, 1.75f, 0), vec3(r, 1.75f, 0), 0.08f, 0.08f, 6, false);
    const roof_t roof_desc = {
        .x0 = -r, .x1 = r, .z0 = -0.6f, .z1 = 0.6f, .y = 2.25f, .rise = 0.6f, .eave = 0.15f, .verge = 0.25f,
        .thick = 0.05f, .material = MATERIAL_SHINGLES, .tint = 0x787068,
    };
    roof(&roof_desc);
}

// a cross made of stone, they were set up to atone for a crime
static void cross(void) {
    const float h = ctx.b->h;
    use(MATERIAL_PLASTER, 0x24262A);
    block(0.0f, -0.4f, 0.0f, 0.42f, h * 0.75f + 0.4f, 0.22f);
    block(0.0f, 0.42f * h, 0.0f, 0.95f, 0.36f, 0.21f);
}

static float ground_at(float x, float z) {
    const vec2_t p = building_to_world(ctx.b, x, z);
    return ground_height(p.x, p.y) - ctx.b->pos.y;
}

static void pales(void) {
    const building_t* b = ctx.b;
    mesh_t* m = ctx.m;
    const float hw = 0.5f * b->w;
    use(MATERIAL_PLANKS, shade(0x7C7264, 0.12f));
    if (!ctx.detail) {
        const float y0 = ground_at(-hw, 0.0f), y1 = ground_at(hw, 0.0f), h = 0.92f * b->h;
        const vec3_t a0 = vec3(-hw, y0 - 0.1f, 0), a1 = vec3(hw, y1 - 0.1f, 0);
        const vec3_t b0 = vec3(-hw, y0 + h, 0), b1 = vec3(hw, y1 + h, 0);
        mesh_wall(m, a0, a1, b1, b0, 0.6f);
        mesh_wall(m, a1, a0, b0, b1, 0.6f);
        return;
    }
    const int num = (int)(b->w / 0.24f);
    for (int i = 0; i < num; i++) {
        const float x = mix(-hw, hw, ((float)i + 0.5f) / (float)num);
        const float y = ground_at(x, 0.0f), h = b->h * rnd(0.86f, 1.06f);
        mesh_beam(m, vec3(x, y - 0.15f, 0), vec3(x + rnd(-0.03f, 0.03f), y + h, rnd(-0.02f, 0.02f)), 0.11f, 0.03f);
    }
    for (int k = 0; k < 2; k++) {
        const float y = (0.3f + 0.45f * (float)k) * b->h;
        const vec3_t a = vec3(-hw, ground_at(-hw, 0.0f) + y, -0.05f), b1 = vec3(hw, ground_at(hw, 0.0f) + y, -0.05f);
        mesh_beam(m, a, b1, 0.06f, 0.08f);
    }
}

static void fence(void) {
    const building_t* b = ctx.b;
    if (b->style == STYLE_PLAIN) {
        pales();
        return;
    }
    const int num = (int)(b->w / 1.9f);
    // old and grey, the texture is red
    use(MATERIAL_SPRUCE, shade(0x7A8A88, 0.15f));
    vec3_t prev = { 0 };
    for (int i = 0; i <= num; i++) {
        const float x = mix(-0.5f, 0.5f, (float)i / (float)num) * b->w;
        const vec3_t p = vec3(x, ground_at(x, 0.0f), 0.0f);
        mesh_tube(
            ctx.m, vec3(x, p.y - 0.3f, 0), vec3(x + rnd(-0.05f, 0.05f), p.y + b->h + 0.1f, rnd(-0.05f, 0.05f)), 0.065f,
            0.05f, 5, true
        );
        if (i > 0) {
            for (int k = 0; k < 2; k++) {
                const float y = (0.45f + 0.45f * (float)k) * b->h;
                mesh_tube(
                    ctx.m, vec3(prev.x - 0.2f, prev.y + y + rnd(-0.05f, 0.05f), 0.08f),
                    vec3(p.x + 0.2f, p.y + y, 0.08f), 0.045f, 0.035f, 4, false
                );
            }
        }
        prev = p;
    }
}

static void stall(void) {
    const building_t* b = ctx.b;
    static const uint32_t cloth[4] = { 0x8A3A28, 0xB09048, 0x5A6A48, 0xA8987C };
    const float hw = 0.5f * b->w, hd = 0.5f * b->d;
    use(MATERIAL_PLANKS, 0x7A6A58);
    for (int i = 0; i < 4; i++) {
        block((i & 1) ? hw : -hw, -0.3f, (i & 2) ? hd : -hd, 0.1f, b->h + ((i & 2) ? 0.0f : 0.5f) + 0.3f, 0.1f);
    }
    block(0.0f, 0.82f, 0.35f * b->d, b->w, 0.07f, 0.8f);
    block(0.0f, 0.0f, 0.42f * b->d, b->w - 0.1f, 0.82f, 0.06f);
    // stripes
    const uint32_t color = cloth[b->seed & 3];
    for (int i = 0; i < 6; i++) {
        const float x0 = mix(-hw - 0.2f, hw + 0.2f, (float)i / 6.0f),
                    x1 = mix(-hw - 0.2f, hw + 0.2f, (float)(i + 1) / 6.0f);
        use(MESH_PLAIN, (i & 1) ? color : 0xB8AC94);
        const vec3_t a = vec3(x0, b->h - 0.1f, hd + 0.35f), c = vec3(x1, b->h - 0.1f, hd + 0.35f);
        const vec3_t d = vec3(x1, b->h + 0.5f, -hd - 0.1f), e = vec3(x0, b->h + 0.5f, -hd - 0.1f);
        mesh_quad(ctx.m, a, c, d, e);
        mesh_quad(ctx.m, e, d, c, a);
        mesh_quad(ctx.m, vec3(x0, b->h - 0.35f, hd + 0.36f), vec3(x1, b->h - 0.35f, hd + 0.36f), c, a);
    }
    // goods
    static const uint32_t goods[4] = { 0xA85A28, 0x7A8A3A, 0xB8A070, 0x6A4A34 };
    for (int i = 0; i < 7; i++) {
        const float x = mix(-hw + 0.3f, hw - 0.3f, step01(i, 7));
        use(MESH_PLAIN, goods[rng_int(&ctx.rng, 4)]);
        const float r = rnd(0.12f, 0.2f);
        mesh_tube(
            ctx.m, vec3(x, 0.88f, 0.32f * b->d), vec3(x, 0.88f + rnd(0.12f, 0.3f), 0.32f * b->d), r, r * 0.8f, 8, true
        );
    }
}

static void woodpile(void) {
    const building_t* b = ctx.b;
    const float r = 0.13f;
    const int rows = (int)(b->h / (1.75f * r)), cols = (int)(b->w / (2.0f * r));
    for (int y = 0; y < rows; y++) {
        for (int x = 0; x < cols; x++) {
            const float px = -0.5f * b->w + ((float)x + ((y & 1) ? 1.0f : 0.5f)) * 2.0f * r,
                        py = r + (float)y * 1.75f * r;
            const float z = 0.5f * b->d + rnd(-0.08f, 0.08f);
            use(MATERIAL_SPRUCE, shade(0x888078, 0.15f));
            mesh_tube(ctx.m, vec3(px, py - 0.05f, -z), vec3(px, py - 0.05f, z), r, r, 5, false);
            use(MESH_PLAIN, shade(0xB09468, 0.15f));
            for (int k = -1; k <= 1; k += 2) {
                const vec3_t c = vec3(px, py - 0.05f, (float)k * (z + 0.002f));
                mesh_tube(ctx.m, vec3(c.x, c.y, c.z - 0.01f * (float)k), c, r, r, 5, true);
            }
        }
    }
}

static void haystack(void) {
    const building_t* b = ctx.b;
    const float r = 0.5f * b->w;
    use(MATERIAL_STRAW, shade(0x807A68, 0.1f));
    mesh_tube(ctx.m, vec3(0, -0.4f, 0), vec3(0, 0.45f * b->h, 0), 0.85f * r, r, 14, false);
    mesh_tube(ctx.m, vec3(0, 0.45f * b->h, 0), vec3(0, 0.8f * b->h, 0), r, 0.55f * r, 14, false);
    mesh_tube(ctx.m, vec3(0, 0.8f * b->h, 0), vec3(0, b->h, 0), 0.55f * r, 0.06f, 14, false);
    use(MATERIAL_SPRUCE, 0x808080);
    mesh_tube(ctx.m, vec3(0, 0.9f * b->h, 0), vec3(0, b->h + 0.6f, 0), 0.05f, 0.04f, 5, true);
}

static void cart(void) {
    const building_t* b = ctx.b;
    const float hw = 0.36f * b->w, hd = 0.5f * b->d - 0.3f, r = 0.52f;
    mesh_t* m = ctx.m;
    for (int i = 0; i < 4; i++) {
        const float x = (i & 1) ? hw * 0.75f : -hw * 0.75f, z = (i & 2) ? hd + 0.16f : -hd - 0.16f;
        use(MATERIAL_PLANKS, 0x6A5A4A);
        for (int k = 0; k < 12; k++) {
            const float a0 = step_angle(k, 12), a1 = step_angle(k + 1, 12);
            const vec3_t p0 = vec3(x + r * cosf(a0), r + r * sinf(a0), z),
                         p1 = vec3(x + r * cosf(a1), r + r * sinf(a1), z);
            mesh_beam(m, p0, p1, 0.07f, 0.09f);
            if (k % 2 == 0) {
                mesh_beam(m, vec3(x, r, z), p0, 0.05f, 0.05f);
            }
        }
    }
    use(MATERIAL_PLANKS, 0x786856);
    block(0.0f, 0.62f, 0.0f, 2.0f * hw, 0.08f, 2.0f * hd);
    mesh_quad(m, vec3(-hw, 0.62f, -hd), vec3(hw, 0.62f, -hd), vec3(hw, 0.62f, hd), vec3(-hw, 0.62f, hd));
    for (int k = -1; k <= 1; k += 2) {
        block(0.0f, 0.68f, (float)k * hd, 2.0f * hw, 0.45f, 0.06f);
        block((float)k * hw, 0.68f, 0.0f, 0.06f, 0.45f, 2.0f * hd);
    }
    mesh_beam(m, vec3(hw, 0.6f, 0), vec3(hw + 1.6f, 0.15f, 0), 0.1f, 0.1f);
    if (chance(0.6f)) {
        use(MATERIAL_STRAW, 0x807A68);
        block(0.0f, 0.7f, 0.0f, 1.8f * hw, 0.6f, 1.8f * hd);
    }
}

void building_mesh(mesh_t* m, const building_t* b, bool detail) {
    ctx.m = m;
    ctx.b = b;
    ctx.rng = rng_init(b->seed);
    ctx.detail_rng = rng_init(hash_u32(b->seed + 1));
    ctx.detail = detail;
    const float c = cosf(b->yaw), s = sinf(b->yaw);
    m->transform = frame44(vec3(c, 0, -s), vec3(0, 1, 0), vec3(s, 0, c), b->pos);
    switch (b->type) {
        case BUILDING_FARMHOUSE: farmhouse(); break;
        case BUILDING_BARN: barn(); break;
        case BUILDING_SHED: shed(); break;
        case BUILDING_TOWNHOUSE: townhouse(); break;
        case BUILDING_CHURCH: church(); break;
        case BUILDING_ABBEY: abbey(); break;
        case BUILDING_HALL: hall(); break;
        case BUILDING_KEEP: keep(); break;
        case BUILDING_TOWER: tower(); break;
        case BUILDING_GATE: gate(); break;
        case BUILDING_WALL: town_wall(); break;
        case BUILDING_MILL: mill(); break;
        case BUILDING_BRIDGE: bridge(); break;
        case BUILDING_KILN: kiln(); break;
        case BUILDING_MINE: mine(); break;
        default:
            break;
    }
    if (!detail) {
        return;
    }
    switch (b->type) {
        case BUILDING_WELL: well(); break;
        case BUILDING_CROSS: cross(); break;
        case BUILDING_FENCE: fence(); break;
        case BUILDING_STALL: stall(); break;
        case BUILDING_WOODPILE: woodpile(); break;
        case BUILDING_HAYSTACK: haystack(); break;
        case BUILDING_CART: cart(); break;
        default: break;
    }
}
