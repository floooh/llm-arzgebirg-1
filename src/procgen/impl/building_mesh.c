// LLM maintained
#include "procgen/building.h"
#include "procgen/impl/bridge_mesh.h"
#include "procgen/impl/garden_mesh.h"
#include "procgen/impl/gallows_mesh.h"
#include "procgen/impl/graveyard_mesh.h"
#include "procgen/impl/house_mesh.h"
#include "procgen/impl/monastery_mesh.h"
#include "procgen/impl/building_parts.h"
#include "procgen/materials.h"
#include "base/noise.h"
#include "base/rng.h"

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
static void apse(float x, const roof_t* roof, uint32_t wall) {
    mesh_t* m = ctx.m;
    const float r = roof->z1, h = roof->y, k = 0.41421f * r;
    const vec2_t p[6] = { vec2(x, r), vec2(x + k, r), vec2(x + r, k), vec2(x + r, -k), vec2(x + k, -r), vec2(x, -r) };
    // the roof has the same eaves and the same slope as the one of the choir
    const float o = (r + roof->eave) / r, y = roof_height(roof, r + roof->eave);
    const float t = y - h + roof->eave * roof->rise / r;
    const vec3_t top = vec3(x, roof_height(roof, 0.0f), 0.0f), down = vec3(0.0f, -t, 0.0f);
    for (int i = 0; i < 5; i++) {
        const vec2_t a = p[i], b = p[i + 1];
        use(MATERIAL_PLASTER, wall);
        mesh_wall(m, vec3(a.x, -1.0f, a.y), vec3(b.x, -1.0f, b.y), vec3(b.x, h, b.y), vec3(a.x, h, a.y), 0.75f);
        const vec3_t c = vec3(x + (a.x - x) * o, y, a.y * o), d = vec3(x + (b.x - x) * o, y, b.y * o);
        use(roof->material, roof->tint);
        mesh_tri(m, c, d, top);
        mesh_quad(m, vm_add(c, down), vm_add(d, down), d, c);
        use(MATERIAL_PLANKS, 0x4A4238);
        mesh_tri(m, vm_add(d, down), vm_add(c, down), vm_add(top, down));
    }
    church_window((opening_t){ SIDE_POS_X, x + r, 0.0f, h * 0.30f, 0.9f, h * 0.52f });
}

// A ball of copper and a plain cross of iron. The old views of the churches here show a pole with a small ball, the
// cross is from descriptions of other medieval towers. 'y' is the end of the roof, 'size' the height of the cross.
static void spire_top(float x, float y, float z, float size) {
    mesh_t* m = ctx.m;
    const float r = 0.13f * size, mid = y + 0.8f * r;
    use(MESH_PLAIN, 0x6A5236);
    const int num = 6;
    for (int i = 0; i < num; i++) {
        const float a = VECMATH_PI * step01(i, num + 1), b = VECMATH_PI * step01(i + 1, num + 1);
        mesh_tube(
            m, vec3(x, mid - r * cosf(a), z), vec3(x, mid - r * cosf(b), z), r * sinf(a), r * sinf(b), 8, false
        );
    }
    use(MESH_PLAIN, 0x2C2A28);
    const float top = mid + r + size, bar = mid + r + 0.66f * size;
    mesh_tube(m, vec3(x, y - 0.3f, z), vec3(x, top, z), 0.035f * size, 0.028f * size, 5, true);
    mesh_tube(m, vec3(x, bar, z - 0.29f * size), vec3(x, bar, z), 0.026f * size, 0.026f * size, 5, false);
    mesh_tube(m, vec3(x, bar, z), vec3(x, bar, z + 0.29f * size), 0.026f * size, 0.026f * size, 5, true);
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
        mesh_tri(m, a, b, c[k]);
        mesh_quad(m, c[(k + 1) & 3], c[k], b, e);
    }
    // it's wider than the tower, so the lower side is visible
    use(MATERIAL_PLANKS, 0x40382E);
    mesh_quad(m, c[2], c[3], c[0], c[1]);
    // larger on a tower than on a turret
    spire_top(x, y + rise, z, vm_clamp(0.38f * w, 1.3f, 2.1f));
}

// A storey of logs on top of the walls, for the defence of the village. It hangs over on all sides, and the braces
// below it stand on the wall. The people have kept their grain there, too.
static void log_storey(const box_t* w, float over, uint32_t wood) {
    use(MATERIAL_LOGS, wood);
    const box_t b = { w->x0 - over, w->x1 + over, w->y0, w->y1, w->z0 - over, w->z1 + over };
    walls(b);
    use(MATERIAL_PLANKS, wood);
    mesh_quad(ctx.m, vec3(b.x0, b.y0, b.z0), vec3(b.x1, b.y0, b.z0), vec3(b.x1, b.y0, b.z1), vec3(b.x0, b.y0, b.z1));
    if (!ctx.detail) {
        return;
    }
    const int num = (int)((b.x1 - b.x0) / 1.5f);
    for (int i = 0; i < num; i++) {
        const float x = mix(b.x0 + 0.3f, b.x1 - 0.3f, step01(i, num)), y = b.y0;
        for (int k = -1; k <= 1; k += 2) {
            const float s = (float)k, in = s > 0.0f ? w->z1 : w->z0;
            use(MATERIAL_PLANKS, wood);
            const vec3_t end = vec3(x, y - 0.12f, in + s * (over + 0.08f));
            mesh_beam(ctx.m, vec3(x, y - 0.12f, in - s * 0.2f), end, 0.2f, 0.24f);
            mesh_beam(ctx.m, vec3(x, y - 0.85f, in), vec3(x, y - 0.2f, in + s * (over - 0.05f)), 0.14f, 0.14f);
            if (i % 2 == 1) {
                use(MESH_PLAIN, 0x100E0C);
                const wall_side_t side = k > 0 ? SIDE_POS_Z : SIDE_NEG_Z;
                panel(&(opening_t){ side, k > 0 ? b.z1 : b.z0, s * x, y + 0.95f, 0.34f, 0.26f }, 0.03f);
            }
        }
    }
}

static void church(void) {
    const building_t* b = ctx.b;
    const uint32_t wall = shade(0x9A9486, 0.06f), tint = shade(0x6E6860, 0.12f);
    const bool has_tower = b->style == STYLE_TOWER;
    const float tw = has_tower ? CHURCH_TOWER * b->d : 0.0f, hd = 0.5f * b->d, x0 = -0.5f * b->w;
    const float nave0 = has_tower ? x0 + tw - 0.4f : x0, nave1 = x0 + 0.68f * b->w, choir1 = 0.5f * b->w - 0.33f * b->d;
    const float rise = 0.86f * b->d;
    use(MATERIAL_PLASTER, wall);
    walls((box_t){ nave0, nave1, -1.0f, b->h, -hd, hd });
    const bool fortified = b->style == STYLE_TIMBER;
    const float over = fortified ? 0.65f : 0.0f, hip = fortified ? 0.75f : 0.0f;
    const float nave_h = fortified ? b->h + 2.3f : b->h;
    if (fortified) {
        log_storey(&(box_t){ nave0, nave1, b->h, nave_h, -hd, hd }, over, shade(0x7A746C, 0.05f));
    }
    roof_t r = {
        .x0 = nave0 - over, .x1 = nave1 + over, .z0 = -hd - over, .z1 = hd + over, .y = nave_h, .rise = rise,
        .eave = 0.35f, .verge = 0.15f, .hip0 = hip, .hip1 = hip, .thick = 0.10f, .material = MATERIAL_SHINGLES,
        .tint = tint,
    };
    roof(&r);
    gables(&r, fortified ? MATERIAL_PLANKS : MATERIAL_PLASTER, fortified ? 0x7A746C : wall, 0.0f);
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
    r.hip0 = r.hip1 = 0.0f;
    roof(&r);
    apse(choir1, &r, wall);
    // tower
    const float th = b->h + rise * 1.02f + 2.5f, tx = x0 + 0.5f * tw;
    if (has_tower) {
        const box_t w = { x0, x0 + tw, -1.2f, th, -0.5f * tw, 0.5f * tw };
        use(MATERIAL_PLASTER, wall);
        walls(w);
        quoins((box_t){ w.x0, w.x1, 0.0f, th, w.z0, w.z1 });
        spire(tx, 0.0f, tw, th, 1.9f * tw, tint);
    } else {
        // a wooden turret for the bell, in the west
        const float w = 0.17f * b->d, x = nave0 + 0.30f * (nave1 - nave0), top = nave_h + rise + 1.7f;
        use(MATERIAL_SHINGLES, tint);
        walls((box_t){ x - w, x + w, top - 3.6f, top, -w, w });
        spire(x, 0.0f, 2.0f * w, top, 4.6f * w, tint);
    }
    if (!ctx.detail) {
        return;
    }
    const int num = (int)((nave1 - nave0) / 4.0f);
    for (int i = 0; i < num; i++) {
        const float x = mix(nave0 + 2.0f, nave1 - 2.0f, step01(i, num));
        // without a tower, the door is in the place of the first window in the south
        if (has_tower || i > 0) {
            church_window((opening_t){ SIDE_POS_Z, hd, x, b->h * 0.34f, 1.0f, b->h * 0.5f });
        }
        church_window((opening_t){ SIDE_NEG_Z, -hd, -x, b->h * 0.34f, 1.0f, b->h * 0.5f });
        buttress(x + 0.5f * (nave1 - nave0) / (float)num, hd, 0.0f, 1.0f, b->h);
        buttress(x + 0.5f * (nave1 - nave0) / (float)num, -hd, 0.0f, -1.0f, b->h);
    }
    for (wall_side_t side = 0; side < NUM_SIDES && has_tower; side++) {
        const float walls_at[NUM_SIDES] = {
            [SIDE_POS_Z] = 0.5f * tw, [SIDE_POS_X] = x0 + tw, [SIDE_NEG_Z] = -0.5f * tw, [SIDE_NEG_X] = x0,
        };
        const float u = side == SIDE_POS_Z ? tx : (side == SIDE_NEG_Z ? -tx : 0.0f);
        church_window((opening_t){ side, walls_at[side], u - 0.55f, th - 2.7f, 0.75f, 1.9f });
        church_window((opening_t){ side, walls_at[side], u + 0.55f, th - 2.7f, 0.75f, 1.9f });
    }
    // entrance in the west, and one in the south
    const uint32_t wood = 0x5E4C3C;
    door((opening_t){ SIDE_NEG_X, x0, 0.0f, 0.0f, 1.7f, 2.7f }, wood);
    const vec2_t south = church_door(b);
    door((opening_t){ SIDE_POS_Z, south.y, south.x, 0.0f, 1.3f, 2.3f }, wood);
}

// A roof which leans against a higher wall: from the eaves a-b up to c-d. Seen from outside, a is on the left.
static void lean_to(vec3_t a, vec3_t b, vec3_t c, vec3_t d, uint32_t tint) {
    const vec3_t down = vec3(0.0f, -0.12f, 0.0f);
    use(MATERIAL_SHINGLES, tint);
    mesh_quad(ctx.m, a, b, c, d);
    mesh_quad(ctx.m, vm_add(a, down), vm_add(b, down), b, a);
    mesh_quad(ctx.m, vm_add(b, down), vm_add(c, down), c, b);
    mesh_quad(ctx.m, vm_add(d, down), vm_add(a, down), a, d);
    use(MATERIAL_PLANKS, 0x4A4238);
    mesh_quad(ctx.m, vm_add(d, down), vm_add(c, down), vm_add(b, down), vm_add(a, down));
}

// The church of the monks: three aisles, a transept in the middle, and a rectangular choir. The aisles go around the
// choir, with a row of chapels behind it. There's no tower, only a small one on the roof.
static void abbey(void) {
    const building_t* b = ctx.b;
    const uint32_t wall = 0x96907F, tint = 0x6C675F;
    const float hd = ABBEY_NAVE * b->d, az = 0.5f * b->d, aisle = az - hd, rise = 0.62f * b->d;
    const float x0 = -0.5f * b->w, x1 = 0.5f * b->w, back = x1 - ABBEY_CHAPELS, choir = back - aisle;
    use(MATERIAL_PLASTER, wall);
    walls((box_t){ x0, choir, -1.0f, b->h, -hd, hd });
    roof_t r = {
        .x0 = x0, .x1 = choir, .z0 = -hd, .z1 = hd, .y = b->h, .rise = rise, .eave = 0.3f, .verge = 0.1f,
        .thick = 0.1f, .material = MATERIAL_SHINGLES, .tint = tint,
    };
    roof(&r);
    gables(&r, MATERIAL_PLASTER, wall, 0.0f);
    // The aisles are half as high. Their walls also go below the high part, so there's no gap between both. Not in the
    // west, where both walls are in the same plane.
    const float ah = 0.5f * b->h, top = ah + 2.6f, over = 0.35f, low = ah - 0.1f, in = hd - 0.05f;
    use(MATERIAL_PLASTER, wall);
    mesh_wall(ctx.m, vec3(back, -1.0f, az), vec3(back, -1.0f, -az), vec3(back, ah, -az), vec3(back, ah, az), WALL_AO);
    for (int side = -1; side <= 1; side += 2) {
        const float s = (float)side;
        const float from = side > 0 ? x0 : back, to = side > 0 ? back : x0, z = s * az;
        const float z0 = side > 0 ? hd : -az, z1 = side > 0 ? az : -hd;
        use(MATERIAL_PLASTER, wall);
        mesh_wall(ctx.m, vec3(from, -1.0f, z), vec3(to, -1.0f, z), vec3(to, ah, z), vec3(from, ah, z), WALL_AO);
        mesh_wall(ctx.m, vec3(x0, -1.0f, z0), vec3(x0, -1.0f, z1), vec3(x0, ah, z1), vec3(x0, ah, z0), WALL_AO);
        // the part at the nave, and the one at the choir, which continues around the corner
        const vec3_t w0 = vec3(x0 - 0.1f, low, s * (az + over)), w1 = vec3(-hd, low, s * (az + over));
        const vec3_t w2 = vec3(-hd, top, s * in), w3 = vec3(x0 - 0.1f, top, s * in);
        const vec3_t c0 = vec3(hd, low, s * (az + over)), c1 = vec3(back + over, low, s * (az + over));
        const vec3_t c2 = vec3(choir - 0.05f, top, s * in), c3 = vec3(hd, top, s * in);
        if (side > 0) {
            lean_to(w0, w1, w2, w3, tint);
            lean_to(c0, c1, c2, c3, tint);
        } else {
            lean_to(w1, w0, w3, w2, tint);
            lean_to(c1, c0, c3, c2, tint);
        }
        use(MATERIAL_PLASTER, wall);
        const vec3_t a = vec3(x0, ah, s * hd), c = vec3(x0, ah, s * az), d = vec3(x0, top - 0.1f, s * hd);
        mesh_tri(ctx.m, side > 0 ? a : c, side > 0 ? c : a, d);
    }
    lean_to(vec3(back + over, low, az + over), vec3(back + over, low, -az - over), vec3(choir - 0.05f, top, -in),
        vec3(choir - 0.05f, top, in), tint);
    // the chapels
    const float ch = 0.55f * ah, cz = az - 0.6f, ct = ah - 0.5f;
    use(MATERIAL_PLASTER, wall);
    walls((box_t){ back - 0.5f, x1, -1.0f, ch, -cz, cz });
    mesh_tri(ctx.m, vec3(back, ch, cz), vec3(x1, ch, cz), vec3(back, ct - 0.1f, cz));
    mesh_tri(ctx.m, vec3(x1, ch, -cz), vec3(back, ch, -cz), vec3(back, ct - 0.1f, -cz));
    lean_to(vec3(x1 + 0.3f, ch - 0.1f, cz + 0.2f), vec3(x1 + 0.3f, ch - 0.1f, -cz - 0.2f),
        vec3(back - 0.05f, ct, -cz - 0.2f), vec3(back - 0.05f, ct, cz + 0.2f), tint);
    // transept: the ridge is along z, so it's a second roof with exchanged axes
    const float tz = ABBEY_TRANSEPT * b->d;
    use(MATERIAL_PLASTER, wall);
    walls((box_t){ -hd, hd, -1.0f, b->h, -tz, tz });
    const mat44_t keep = ctx.m->transform;
    const mat44_t turn = frame44(vec3(0, 0, -1), vec3(0, 1, 0), vec3(1, 0, 0), vec3(0, 0, 0));
    ctx.m->transform = vm_mul(turn, keep);
    r.x0 = -tz;
    r.x1 = tz;
    roof(&r);
    gables(&r, MATERIAL_PLASTER, wall, 0.0f);
    ctx.m->transform = keep;
    use(MATERIAL_SHINGLES, tint);
    walls((box_t){ -1.0f, 1.0f, b->h + rise - 1.5f, b->h + rise + 2.2f, -1.0f, 1.0f });
    spire(0.0f, 0.0f, 2.0f, b->h + rise + 2.2f, 6.0f, tint);
    if (!ctx.detail) {
        return;
    }
    quoins((box_t){ x0, x0 + 4.0f, 0.0f, b->h, -hd, hd });
    quoins((box_t){ -hd, hd, 0.0f, b->h, -tz, tz });
    enum { BAYS = 7 };
    for (int part = 0; part < 2; part++) {
        // the nave, and the choir
        const float from = part == 0 ? x0 + 2.4f : hd + 2.2f, to = part == 0 ? -hd - 2.4f : choir - 1.6f;
        const int num = part == 0 ? BAYS : BAYS - 1;
        for (int i = 0; i < num; i++) {
            const float x = mix(from, to, step01(i, num)), half = 0.5f * (to - from) / (float)(num - 1);
            for (wall_side_t side = SIDE_POS_Z; side <= SIDE_NEG_Z; side += 2) {
                const float s = side == SIDE_POS_Z ? 1.0f : -1.0f;
                church_window((opening_t){ side, s * hd, s * x, top + 0.5f, 0.95f, b->h - top - 1.1f });
                if (side == SIDE_POS_Z && part == 0) {
                    // above the roof of the cloister
                    church_window((opening_t){ side, s * az, s * x, 4.95f, 0.8f, 1.2f });
                } else {
                    church_window((opening_t){ side, s * az, s * x, 1.7f, 0.95f, 3.0f });
                    if (i < num - 1) {
                        buttress(x + half, s * az, 0.0f, s, ah);
                    }
                }
            }
        }
    }
    for (int i = 0; i < 4; i++) {
        const float z = mix(-cz + 1.7f, cz - 1.7f, step01(i, 4));
        church_window((opening_t){ SIDE_POS_X, x1, -z, 1.1f, 0.7f, 1.9f });
    }
    church_window((opening_t){ SIDE_POS_X, choir, 0.0f, top + 0.5f, 2.2f, b->h + 0.35f * rise - top });
    church_window((opening_t){ SIDE_POS_Z, tz, 0.0f, b->h * 0.3f, 1.8f, b->h * 0.62f });
    church_window((opening_t){ SIDE_NEG_Z, -tz, 0.0f, b->h * 0.3f, 1.8f, b->h * 0.62f });
    church_window((opening_t){ SIDE_NEG_X, x0, 0.0f, b->h * 0.42f, 2.4f, b->h * 0.55f });
    arch_door((opening_t){ SIDE_NEG_X, x0, 0.0f, 0.0f, 2.4f, 3.9f }, 0x8E887C);
}

// An open passage along z
typedef struct {
    float x, half;              // the middle, and half of the width
    float spring, crown;        // where the arch starts, and its highest point
    float bottom, top;          // of the walls beside it, the one above the arch gets the same shading
    float hd;                   // the walls are at -hd and hd
    material_t material;
    uint32_t tint;
} passage_t;

// The arch with the wall above it, on both sides, and the ceiling.
static void passage_arch(const passage_t* p) {
    const float hd = p->hd, top = p->top;
    enum { SEGS = 8 };
    for (int i = 0; i < SEGS; i++) {
        const float a0 = VECMATH_PI * (float)i / SEGS, a1 = VECMATH_PI * (float)(i + 1) / SEGS;
        const float xa = p->x - p->half * cosf(a0), xb = p->x - p->half * cosf(a1);
        const float ya = p->spring + (p->crown - p->spring) * sinf(a0);
        const float yb = p->spring + (p->crown - p->spring) * sinf(a1);
        const float ao = mix(WALL_AO, 1.0f, (0.5f * (ya + yb) - p->bottom) / (top - p->bottom));
        use(p->material, p->tint);
        mesh_wall(ctx.m, vec3(xa, ya, hd), vec3(xb, yb, hd), vec3(xb, top, hd), vec3(xa, top, hd), ao);
        mesh_wall(ctx.m, vec3(xb, yb, -hd), vec3(xa, ya, -hd), vec3(xa, top, -hd), vec3(xb, top, -hd), ao);
        use(MATERIAL_MASONRY, 0x5A564F);
        mesh_quad(ctx.m, vec3(xa, ya, -hd), vec3(xb, yb, -hd), vec3(xb, yb, hd), vec3(xa, ya, hd));
    }
}

//=== castle and town wall =====================================================
static void hall(void) {
    const building_t* b = ctx.b;
    const uint32_t wood = 0x64523F, wall = shade(0x8C877C, 0.06f);
    const box_t w = { -0.5f * b->w, 0.5f * b->w, -2.5f, b->h, -0.5f * b->d, 0.5f * b->d };
    const bool range = b->style == STYLE_RANGE || b->style == STYLE_PASSAGE, passage = b->style == STYLE_PASSAGE;
    const bool plaster = chance(0.5f) || range, timber = b->style == STYLE_TIMBER;
    const material_t gable = timber ? MATERIAL_FRAMEWORK : (plaster ? MATERIAL_PLASTER : MATERIAL_MASONRY);
    const float split = timber ? 3.0f : b->h;
    const material_t stone = plaster ? MATERIAL_PLASTER : MATERIAL_MASONRY;
    const float door_x = (passage ? HALL_PASSAGE : 0.12f) * b->w;
    use(stone, wall);
    if (passage) {
        const float reach = 0.5f * HALL_PASSAGE_WIDTH;
        walls((box_t){ w.x0, door_x - reach, w.y0, w.y1, w.z0, w.z1 });
        walls((box_t){ door_x + reach, w.x1, w.y0, w.y1, w.z0, w.z1 });
        passage_arch(&(passage_t){
            .x = door_x, .half = reach, .spring = 1.6f, .crown = 2.8f, .bottom = w.y0, .top = w.y1, .hd = w.z1,
            .material = stone, .tint = wall,
        });
    } else {
        walls((box_t){ w.x0, w.x1, w.y0, split, w.z0, w.z1 });
    }
    quoins((box_t){ w.x0, w.x1, 0.0f, split, w.z0, w.z1 });
    if (timber) {
        use(ctx.detail ? MATERIAL_PLASTER : MATERIAL_FRAMEWORK, 0x88847A);
        walls((box_t){ w.x0 - 0.02f, w.x1 + 0.02f, split, w.y1, w.z0 - 0.02f, w.z1 + 0.02f });
        for (wall_side_t side = 0; side < NUM_SIDES && ctx.detail; side++) {
            const bool x_side = side == SIDE_POS_X || side == SIDE_NEG_X;
            const float half = 0.5f * (x_side ? b->d : b->w), at = 0.5f * (x_side ? b->w : b->d) + 0.02f;
            const int fields = clampi((int)(2.0f * half / 1.4f), 1, 30), rows = (int)((b->h - split) / 2.8f) + 1;
            for (int k = 0; k < rows; k++) {
                const float t0 = (float)k / (float)rows, t1 = (float)(k + 1) / (float)rows;
                framework(&(framework_t){
                    .side = side, .wall = side == SIDE_POS_Z || side == SIDE_POS_X ? at : -at, .u0 = -half, .u1 = half,
                    .y0 = mix(split, b->h, t0), .y1 = mix(split, b->h, t1), .fields = fields, .rail = 1.0f,
                    .window_h = 1.0f, .pattern = (int)(b->seed % 3), .tint = 0x5E4C3C,
                });
            }
        }
    }
    const float hip = chance(0.5f) && !range ? 0.4f : 0.0f;
    const roof_t r = {
        .x0 = w.x0, .x1 = w.x1, .z0 = w.z0, .z1 = w.z1, .y = b->h, .rise = 0.75f * b->d, .eave = 0.35f, .verge = 0.1f,
        .hip0 = hip, .hip1 = hip, .thick = 0.1f, .material = MATERIAL_SHINGLES, .tint = shade(0x70695F, 0.1f),
    };
    roof(&r);
    gables(&r, gable, timber ? 0x88847A : wall, 0.0f);
    chimney(0.28f * b->w, 0.8f, b->h + 0.5f * r.rise, b->h + r.rise + 1.2f);
    const int storeys = (int)(b->h / 3.2f), num = (int)(b->w / 3.4f);
    for (wall_side_t side = SIDE_POS_Z; side <= SIDE_NEG_Z; side += 2) {
        // the back only has a door if there's something to go to
        const bool front = side == SIDE_POS_Z, has_door = front || range;
        const float s = front ? 1.0f : -1.0f;
        if (has_door && !passage) {
            door((opening_t){ side, s * w.z1, s * door_x, 0.0f, 1.5f, 2.4f }, wood);
        }
        for (int k = 0; k < storeys; k++) {
            for (int i = 0; i < num; i++) {
                const float x = mix(w.x0 + 1.8f, w.x1 - 1.8f, step01(i, num)), y = (float)k * 3.2f + 1.3f;
                if (k > 0 || !has_door || fabsf(x - door_x) > (passage ? 2.1f : 1.6f)) {
                    const vec2_t size = front || range ? vec2(0.8f, 1.2f) : vec2(0.6f, 1.0f);
                    window((opening_t){ side, s * w.z1, s * x, y, size.x, size.y }, wood, true);
                }
            }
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
    door((opening_t){ SIDE_POS_Z, r + 0.02f, 0.0f, 6.2f, 1.0f, 1.9f }, 0x5E5042);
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
        quoins((box_t){ -hw, hw, 0.0f, b->h - 0.3f, -hw, hw });
        pyramid(0.0f, 0.0f, b->w, b->w, b->h, 0.95f * b->w, 0.4f, MATERIAL_SHINGLES, tint);
    }
    if (ctx.detail) {
        for (wall_side_t side = 0; side < NUM_SIDES; side++) {
            const float wall = (side == SIDE_POS_Z || side == SIDE_POS_X) ? hw : -hw;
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
    const uint32_t stone = 0x827D74;
    use(MATERIAL_MASONRY, stone);
    // deep enough for the steep slope at the northern gate of the castle
    walls((box_t){ -hw, -g, -9.0f, b->h, -hd, hd });
    walls((box_t){ g, hw, -9.0f, b->h, -hd, hd });
    quoins((box_t){ -hw, hw, 0.0f, b->h - 0.3f, -hd, hd });
    passage_arch(&(passage_t){
        .half = g, .spring = spring, .crown = crown, .bottom = -9.0f, .top = b->h, .hd = hd,
        .material = MATERIAL_MASONRY, .tint = stone,
    });
    const roof_t r = {
        .x0 = -hw, .x1 = hw, .z0 = -hd, .z1 = hd, .y = b->h, .rise = 0.8f * b->d, .eave = 0.4f, .verge = 0.4f,
        .hip0 = 1.0f, .hip1 = 1.0f, .thick = 0.1f, .material = MATERIAL_SHINGLES, .tint = 0x6A635A,
    };
    roof(&r);
    if (ctx.detail) {
        // the gate of a churchyard has no room above the arch
        for (wall_side_t side = SIDE_POS_Z; side <= SIDE_NEG_Z && b->h > 7.0f; side += 2) {
            const float wall = side == SIDE_POS_Z ? hd : -hd;
            window((opening_t){ side, wall, -1.6f, b->h - 2.6f, 0.6f, 1.0f }, 0x64523F, false);
            window((opening_t){ side, wall, 1.6f, b->h - 2.6f, 0.6f, 1.0f }, 0x64523F, false);
        }
        // open doors
        use(MATERIAL_PLANKS, 0x5E4C3C);
        block(-g + 0.12f, 0.0f, hd - 1.2f, 0.14f, spring + 0.6f, 1.8f);
        block(g - 0.12f, 0.0f, hd - 1.2f, 0.14f, spring + 0.6f, 1.8f);
    }
}

// 'size.y' is its height
static void field_stone(vec3_t pos, vec3_t size, float yaw) {
    const detail_type_t type = DETAIL_STONE + (detail_type_t)rng_int(&ctx.rng, DETAIL_NUM_STONES);
    const uint32_t tint = shade(chance(0.2f) ? 0x847A68 : (chance(0.3f) ? 0x767864 : 0x86837C), 0.14f);
    add_detail(type, frame_yz44(vec3(0, 1, 0), vec3(sinf(yaw), 0, cosf(yaw)), pos), size, tint);
}

// The bumps depend on the position in the whole mesh, so that they continue in the next part of the wall.
static vec2_t dry_wall_noise_pos(float x, float z) {
    const vec3_t p = vec3_transform_coord(vec3(x, 0.0f, z), ctx.m->transform);
    return vec2(p.x, p.z);
}

// height without the ground
static float dry_wall_height(float x) {
    const vec2_t p = dry_wall_noise_pos(x, 0.0f);
    const float n = 0.16f * noise2(0.35f * p.x, 0.35f * p.y, 720) + 0.07f * noise2(1.3f * p.x, 1.3f * p.y, 721);
    // a few stones are missing in some places
    const float gone = smooth(0.30f, 0.55f, noise2(0.13f * p.x, 0.13f * p.y, 722));
    return ctx.b->h * (1.0f - 0.40f * gone) + n - 0.10f;
}

// 't' is from the bottom to the top. The wall gets narrower, and it isn't flat.
static vec3_t dry_wall_point(float x, float t, float side) {
    const building_t* b = ctx.b;
    const vec2_t p = dry_wall_noise_pos(x, side * 0.5f * b->d);
    const float bulge = 0.09f * noise2(0.8f * p.x + 3.1f * t, 0.8f * p.y, side > 0.0f ? 723 : 724);
    const float z = 0.5f * b->d * (1.05f - 0.30f * t) + bulge;
    return vec3(x, b->drop * x / b->w + mix(-0.5f, dry_wall_height(x), t), side * z);
}

// Stones from the fields, put on top of each other without mortar.
static void dry_wall(void) {
    enum { ROWS = 3 };
    const building_t* b = ctx.b;
    mesh_t* m = ctx.m;
    const float hw = 0.5f * b->w;
    const int num = ctx.detail ? clampi((int)(b->w / 0.45f), 1, 40) : clampi((int)(b->w / 2.0f), 1, 8);
    use(MATERIAL_DRYSTONE, 0x7E7B74);
    for (int i = 0; i < num; i++) {
        const float x0 = mix(-hw, hw, (float)i / (float)num), x1 = mix(-hw, hw, (float)(i + 1) / (float)num);
        for (int k = -1; k <= 1; k += 2) {
            const float side = (float)k, xs[2] = { k > 0 ? x0 : x1, k > 0 ? x1 : x0 };
            int idx[ROWS + 1][2];
            for (int row = 0; row <= ROWS; row++) {
                for (int j = 0; j < 2; j++) {
                    const float x = xs[j], t = (float)row / ROWS, e = 0.25f;
                    const vec3_t p = dry_wall_point(x, t, side);
                    const vec3_t du = vm_sub(dry_wall_point(x + e, t, side), dry_wall_point(x - e, t, side));
                    const vec3_t dv = vm_sub(dry_wall_point(x, t + 0.2f, side), dry_wall_point(x, t - 0.2f, side));
                    idx[row][j] = mesh_vertex(m, &(mesh_vertex_t){
                        .pos = p, .normal = vm_normalize(vm_mul(vm_cross(du, dv), side)),
                        .uv = vec2(side * x + 0.7f * side, p.y - b->drop * x / b->w), .ao = row == 0 ? 0.55f : 1.0f,
                    });
                }
                if (row > 0) {
                    mesh_triangle(m, idx[row - 1][0], idx[row - 1][1], idx[row][1]);
                    mesh_triangle(m, idx[row - 1][0], idx[row][1], idx[row][0]);
                }
            }
        }
        mesh_quad(m, dry_wall_point(x0, 1, 1), dry_wall_point(x1, 1, 1), dry_wall_point(x1, 1, -1),
            dry_wall_point(x0, 1, -1));
    }
    for (int k = -1; k <= 1; k += 2) {
        const float side = (float)k, x = side * hw;
        mesh_quad(m, dry_wall_point(x, 0, side), dry_wall_point(x, 0, -side), dry_wall_point(x, 1, -side),
            dry_wall_point(x, 1, side));
    }
    if (!ctx.detail) {
        return;
    }
    // the stones on top, large ones lie across the wall, and some have fallen down
    for (float x = -hw + 0.1f; x < hw;) {
        const float w = rnd(0.28f, 0.58f), h = rnd(0.10f, 0.22f), y = b->drop * x / b->w + dry_wall_height(x);
        const bool across = chance(0.55f);
        for (int k = across ? 0 : -1; k <= 1; k += 2) {
            const float z = across ? rnd(-0.05f, 0.05f) : (float)k * 0.21f * b->d;
            const vec3_t size = vec3(1.15f * w, k > 0 ? 0.8f * h : h, across ? rnd(0.75f, 1.0f) * b->d : 0.55f * b->d);
            field_stone(vec3(x + 0.5f * w, y + 0.22f * h, z), size, rnd(-0.35f, 0.35f));
            if (across) {
                break;
            }
        }
        if (chance(0.10f)) {
            const float side = chance(0.5f) ? 1.0f : -1.0f, z = side * (0.55f * b->d + rnd(0.05f, 0.45f));
            const float size = rnd(0.18f, 0.40f);
            const vec3_t pos = vec3(x, ground_at(x, z) + 0.15f * size, z);
            field_stone(pos, vec3(size, 0.6f * size, 0.8f * size), rnd(0.0f, 6.0f));
        }
        x += w;
    }
}

// two rows of shingles on top of a wall, so that the rain doesn't get into it
static void wall_roof(float hw, float hd, float y0, float y1) {
    const float over = hd + 0.18f, rise = 0.75f * hd;
    use(MATERIAL_SHINGLES, 0x6A645C);
    for (int side = -1; side <= 1; side += 2) {
        const float s = (float)side, a = -s * hw, b = s * hw, ya = side > 0 ? y0 : y1, yb = side > 0 ? y1 : y0;
        mesh_quad(
            ctx.m, vec3(a, ya - 0.08f, s * over), vec3(b, yb - 0.08f, s * over), vec3(b, yb + rise, 0.0f),
            vec3(a, ya + rise, 0.0f)
        );
        use(MATERIAL_PLANKS, 0x4A4238);
        mesh_quad(
            ctx.m, vec3(b, yb - 0.08f, s * over), vec3(a, ya - 0.08f, s * over), vec3(a, ya + 0.02f, 0.0f),
            vec3(b, yb + 0.02f, 0.0f)
        );
        use(MATERIAL_SHINGLES, 0x6A645C);
    }
    // the two ends
    use(MATERIAL_PLANKS, 0x5A5046);
    mesh_tri(ctx.m, vec3(hw, y1 - 0.08f, over), vec3(hw, y1 - 0.08f, -over), vec3(hw, y1 + rise, 0.0f));
    mesh_tri(ctx.m, vec3(-hw, y0 - 0.08f, -over), vec3(-hw, y0 - 0.08f, over), vec3(-hw, y0 + rise, 0.0f));
}

// follows the slope between its two ends
static void town_wall(void) {
    const building_t* b = ctx.b;
    mesh_t* m = ctx.m;
    const float hw = 0.5f * b->w, hd = 0.5f * b->d, y0 = -0.5f * b->drop, y1 = 0.5f * b->drop, h = b->h;
    const bool low = b->style == STYLE_PLAIN && h < 2.5f;
    // around a church it's plastered like the church itself
    use(low ? MATERIAL_PLASTER : MATERIAL_MASONRY, low ? 0x7C7668 : shade(0x807B72, 0.04f));
    mesh_wall(m, vec3(-hw, y0 - 3.5f, hd), vec3(hw, y1 - 3.5f, hd), vec3(hw, y1 + h, hd), vec3(-hw, y0 + h, hd), 0.8f);
    mesh_wall(
        m, vec3(hw, y1 - 3.5f, -hd), vec3(-hw, y0 - 3.5f, -hd), vec3(-hw, y0 + h, -hd), vec3(hw, y1 + h, -hd), 0.8f
    );
    mesh_quad(m, vec3(hw, y1 - 3.5f, hd), vec3(hw, y1 - 3.5f, -hd), vec3(hw, y1 + h, -hd), vec3(hw, y1 + h, hd));
    mesh_quad(m, vec3(-hw, y0 - 3.5f, -hd), vec3(-hw, y0 - 3.5f, hd), vec3(-hw, y0 + h, hd), vec3(-hw, y0 + h, -hd));
    mesh_quad(m, vec3(-hw, y0 + h, hd), vec3(hw, y1 + h, hd), vec3(hw, y1 + h, -hd), vec3(-hw, y0 + h, -hd));
    if (b->style == STYLE_PLAIN) {
        wall_roof(hw, hd, y0 + h, y1 + h);
        return;
    }
    const int num = (int)(b->w / 1.7f);
    for (int i = 0; i < num; i++) {
        // battlements on the outer side, a bit in front of the wall because they overlap with it
        const float t = ((float)i + 0.5f) / (float)num;
        block(mix(-hw, hw, t), mix(y0, y1, t) + h - 0.15f, hd - 0.235f, 0.95f, 1.15f, 0.5f);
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

// Logs across the river, and a slope of poles behind them, so that the water doesn't dig a hole. y = 0 is the level of
// the water above the weir.
static void weir(void) {
    const building_t* b = ctx.b;
    mesh_t* m = ctx.m;
    const float hw = 0.5f * b->w, foot = -b->h - 0.35f;
    use(MATERIAL_OAK, 0x54524C);
    for (int i = 0; i < 3; i++) {
        const float y = -0.10f - 0.30f * (float)i, z = -0.05f * (float)i;
        mesh_tube(m, vec3(-hw, y + rnd(-0.03f, 0.03f), z), vec3(hw, y + rnd(-0.03f, 0.03f), z), 0.17f, 0.15f, 8, true);
    }
    const int num = (int)(b->w / 0.34f);
    for (int i = 0; i < num; i++) {
        const float x = mix(-hw + 0.2f, hw - 0.2f, step01(i, num)) + rnd(-0.05f, 0.05f), r = rnd(0.10f, 0.15f);
        use(MATERIAL_OAK, shade(0x504E48, 0.25f));
        // the closed end is the upper one
        mesh_tube(m, vec3(x + rnd(-0.1f, 0.1f), foot, rnd(2.5f, 3.0f)), vec3(x, 0.02f, 0.10f), 0.8f * r, r, 5, true);
    }
    // stakes hold everything
    for (int i = 0; i < 7; i++) {
        const float x = mix(-hw + 0.3f, hw - 0.3f, step01(i, 7));
        use(MATERIAL_OAK, shade(0x5C5A54, 0.2f));
        const vec3_t top = vec3(x + rnd(-0.06f, 0.06f), rnd(0.25f, 0.5f), -0.30f);
        mesh_tube(m, vec3(x, -2.0f, -0.32f), top, 0.10f, 0.08f, 6, true);
        mesh_tube(m, vec3(x, -2.5f, 2.9f), vec3(x, -b->h + rnd(0.1f, 0.35f), 2.9f), 0.09f, 0.07f, 6, true);
    }
    // the ends are protected by boxes of logs, filled with stones
    for (int k = -1; k <= 1; k += 2) {
        const float x = (float)k * hw;
        use(MATERIAL_LOGS, old_wood());
        walls((box_t){ x - 0.8f, x + 0.8f, -2.5f, 0.45f, -1.0f, 2.6f });
        use(MATERIAL_DRYSTONE, 0x7C7870);
        mesh_quad(m, vec3(x - 0.8f, 0.45f, 2.6f), vec3(x + 0.8f, 0.45f, 2.6f), vec3(x + 0.8f, 0.45f, -1.0f),
            vec3(x - 0.8f, 0.45f, -1.0f));
    }
}

static void mill(void) {
    const building_t* b = ctx.b;
    house_mesh();
    const float radius = vm_clamp(0.45f * (b->h + b->drop), 1.3f, 2.3f);
    const vec3_t hub = vec3(MILL_WHEEL_X * b->w, radius * 1.1f - b->drop - 0.25f, -0.5f * b->d - MILL_WHEEL_DIST);
    wheel(hub, radius, 0.9f);
    use(MATERIAL_PLANKS, 0x5A4E42);
    mesh_tube(ctx.m, vec3(hub.x, hub.y, hub.z + 1.1f), vec3(hub.x, hub.y, hub.z - 0.7f), 0.16f, 0.16f, 6, true);
}

// A round shape from the bottom to the top. 'rough': how much it differs from a perfect one, in meters.
typedef struct { float r, y; } ring_t;
static void lathe(const ring_t* rings, int num, float x, float z, float rough) {
    const int segs = ctx.detail ? 24 : 10;
    const float seed = 0.37f * (float)(ctx.b->seed & 255);
    float v = 0.0f;
    for (int i = 0; i < num - 1; i++) {
        const float dr = rings[i].r - rings[i + 1].r, dy = rings[i + 1].y - rings[i].y;
        const float len = fmaxf(sqrtf(dr * dr + dy * dy), 1e-3f);
        int first = 0;
        for (int k = 0; k <= segs; k++) {
            const float a = step_angle(k % segs, segs), c = cosf(a), s = sinf(a);
            // each part has its own vertices, so there are visible edges
            for (int j = 0; j < 2; j++) {
                const ring_t* p = &rings[i + j];
                const float n = noise2(2.2f * c + seed, 2.2f * s + 1.3f * p->y, 700);
                const float r = fmaxf(p->r + rough * n * smooth(0.0f, 1.0f, p->r), 0.0f);
                const int k0 = mesh_vertex(ctx.m, &(mesh_vertex_t){
                    .pos = vec3(x + r * c, p->y + 0.5f * rough * n, z + r * s),
                    .normal = vec3(c * dy / len, dr / len, s * dy / len),
                    .uv = vec2(step01(k, segs + 1) * roundf(6.28f * rings[0].r), v + (float)j * len),
                    .ao = i == 0 && j == 0 ? 0.7f : 1.0f,
                });
                first = k == 0 && j == 0 ? k0 : first;
            }
        }
        for (int k = 0; k < segs; k++) {
            const int q = first + 2 * k;
            mesh_triangle(ctx.m, q, q + 1, q + 2);
            mesh_triangle(ctx.m, q + 1, q + 3, q + 2);
        }
        v += len;
    }
}

static vec3_t polar(float angle, float r, float y) {
    return vec3(r * cosf(angle), y, r * sinf(angle));
}

// billets which stand around the center and lean against it, the sides have 60 degrees
static void billets(float r0, float r1, float y0, float y1, int num) {
    for (int i = 0; i < num; i++) {
        const float a = step_angle(i, num) + rnd(-0.04f, 0.04f), size = rnd(0.10f, 0.17f);
        const vec3_t p0 = polar(a, r0 + rnd(-0.12f, 0.08f), y0), p1 = polar(a, r1, y1 + rnd(-0.15f, 0.12f));
        use(MATERIAL_SPRUCE, shade(0x8A8278, 0.2f));
        mesh_tube(ctx.m, p0, p1, size, 0.85f * size, 5, false);
        use(MESH_PLAIN, shade(0xA88C62, 0.15f));
        mesh_tube(ctx.m, vm_lerp(p0, p1, 0.99f), p1, 0.86f * size, 0.86f * size, 5, true);
    }
}

// A standing kiln: two or three layers of billets around a shaft, covered with twigs, turf and black earth. The shape
// is a rounded cone, see "Charcoal" in docs/spec/places.md.
static void kiln(void) {
    const building_t* b = ctx.b;
    const float r = 0.47f * b->w, h = b->h, steep = 1.0f / 1.73f;
    const float y1 = 0.36f * h, y2 = 0.68f * h, r1 = r - steep * y1, r2 = r - steep * y2;
    if (b->style == STYLE_TIMBER) {
        // still open, the wood is visible
        use(MATERIAL_SPRUCE, 0x4C463E);
        lathe((ring_t[]){
            { r - 0.25f, -0.4f }, { r1 - 0.2f, y1 }, { 0.62f * r1, y1 + 0.05f }, { 0.4f, y2 }, { 0, y2 },
        }, 5, 0.0f, 0.0f, 0.1f);
        if (ctx.detail) {
            billets(r, r1, -0.1f, y1 + 0.1f, 74);
            billets(0.70f * r1, 0.46f, y1, y2 + 0.1f, 38);
            // the poles of the shaft in the middle
            use(MATERIAL_SPRUCE, 0x807868);
            for (int i = 0; i < 3; i++) {
                mesh_tube(ctx.m, polar(2.1f * (float)i, 0.3f, y1), polar(2.1f * (float)i, 0.22f, 1.05f * h),
                    0.06f, 0.05f, 5, true);
            }
        }
        return;
    }
    use(MATERIAL_SOIL, 0x3E3934);
    lathe((ring_t[]){
        { r + 0.05f, -0.5f }, { r - 0.10f, 0.35f }, { r1, y1 }, { r2, y2 }, { 0.62f * r2, 0.86f * h },
        { 0.30f * r2, 0.965f * h }, { 0.0f, h },
    }, 7, 0.0f, 0.0f, 0.16f);
    if (!ctx.detail) {
        return;
    }
    // Sods of turf and twigs below the earth, they stick out at the foot. Planks and forked poles hold them.
    use(MATERIAL_SPRUCE, 0x5C5448);
    const int num = 16;
    for (int i = 0; i < num; i++) {
        const float a = step_angle(i, num), a1 = step_angle(i + 1, num), r3 = r + 0.10f;
        mesh_tube(ctx.m, polar(a, r3 + 0.32f, -0.2f), polar(a, r3 - 0.22f, 0.85f), 0.06f, 0.05f, 5, true);
        mesh_beam(ctx.m, polar(a, r3 - 0.05f, 0.55f), polar(a1, r3 - 0.05f, 0.55f + rnd(-0.05f, 0.05f)), 0.08f, 0.16f);
    }
    // the shaft in the middle is closed with a lid of turf
    use(MATERIAL_SOIL, 0x2A2624);
    mesh_tube(ctx.m, vec3(0, h - 0.12f, 0), vec3(0, h + 0.10f, 0), 0.48f, 0.36f, 9, true);
    // holes for the smoke
    use(MESH_PLAIN, 0x0C0A09);
    for (int i = 0; i < 14; i++) {
        const float a = step_angle(i, 14) + 0.2f, y = 0.60f * h;
        const vec3_t p = polar(a, r - steep * y + 0.02f, y);
        mesh_tube(ctx.m, p, vm_add(p, polar(a, 0.10f, 0.06f)), 0.07f, 0.07f, 6, true);
    }
    // a trunk with steps
    const float al = 0.5f;
    const vec3_t foot = polar(al, r + 0.45f, -0.1f), top = polar(al, r2 - 0.15f, y2 + 0.45f);
    use(MATERIAL_SPRUCE, 0x8A8070);
    mesh_tube(ctx.m, foot, top, 0.12f, 0.09f, 6, true);
    for (int i = 1; i < 8; i++) {
        const vec3_t p = vm_add(vm_lerp(foot, top, (float)i / 8.0f), polar(al, 0.10f, 0.05f));
        const vec3_t side = polar(al + 0.5f * VECMATH_PI, 0.24f, 0.0f);
        mesh_beam(ctx.m, vm_sub(p, side), vm_add(p, side), 0.06f, 0.06f);
    }
}

// A hut like a tent: poles which lean against each other. The entrance is at +z.
static void cone_hut(uint32_t tint, material_t material) {
    const building_t* b = ctx.b;
    const float r = 0.5f * b->w, h = b->h;
    const uint32_t wood = old_wood();
    use(material, tint);
    lathe((ring_t[]){ { r, -0.5f }, { 0.52f * r, 0.45f * h }, { 0.06f, 0.95f * h } }, 3, 0.0f, 0.0f,
        material == MATERIAL_PLANKS ? 0.03f : 0.12f);
    if (!ctx.detail) {
        return;
    }
    use(MATERIAL_SPRUCE, wood);
    for (int i = 0; i < 9; i++) {
        const float a = step_angle(i, 9) + 0.17f, out = 1.03f * r;
        mesh_tube(ctx.m, polar(a, out, -0.3f), polar(a + VECMATH_PI, 0.12f * r, 1.12f * h), 0.07f, 0.045f, 5, true);
    }
    // the entrance is a low gable in front of the cone
    const float zw = 0.96f * r, w = 0.62f, y = 1.65f;
    use(MATERIAL_PLANKS, wood);
    const vec3_t l0 = vec3(-w, -0.3f, zw), l1 = vec3(-w, y, zw), r0 = vec3(w, -0.3f, zw), r1 = vec3(w, y, zw);
    mesh_beam(ctx.m, l0, l1, 0.13f, 0.13f);
    mesh_beam(ctx.m, r0, r1, 0.13f, 0.13f);
    mesh_beam(ctx.m, vec3(-w - 0.15f, y, zw), vec3(w + 0.15f, y, zw), 0.13f, 0.13f);
    // roof and sides of it, up to the cone
    const float back = 0.25f * r;
    use(material, tint);
    mesh_quad(ctx.m, vec3(-w - 0.1f, y, zw + 0.1f), vec3(w + 0.1f, y, zw + 0.1f), vec3(w, y + 0.3f, back),
        vec3(-w, y + 0.3f, back));
    mesh_quad(ctx.m, vec3(-w, -0.3f, back), vec3(-w, -0.3f, zw), vec3(-w, y, zw), vec3(-w, y + 0.3f, back));
    mesh_quad(ctx.m, vec3(w, -0.3f, zw), vec3(w, -0.3f, back), vec3(w, y + 0.3f, back), vec3(w, y, zw));
    use(MESH_PLAIN, 0x0E0C0A);
    mesh_quad(ctx.m, vec3(-w, -0.3f, zw - 0.12f), vec3(w, -0.3f, zw - 0.12f), vec3(w, y, zw - 0.12f),
        vec3(-w, y, zw - 0.12f));
}

// two men turn the handles of a wooden roller, and lift the ore in a bucket
static void windlass(float x, float z) {
    mesh_t* m = ctx.m;
    use(MATERIAL_LOGS, old_wood());
    walls((box_t){ x - 0.95f, x + 0.95f, -0.6f, 0.55f, z - 0.8f, z + 0.8f });
    walls((box_t){ x + 0.75f, x - 0.75f, -0.1f, 0.55f, z - 0.6f, z + 0.6f });
    use(MESH_PLAIN, 0x0A0908);
    mesh_quad(m, vec3(x - 0.8f, 0.3f, z + 0.65f), vec3(x + 0.8f, 0.3f, z + 0.65f), vec3(x + 0.8f, 0.3f, z - 0.65f),
        vec3(x - 0.8f, 0.3f, z - 0.65f));
    use(MATERIAL_SPRUCE, 0x8A8070);
    mesh_tube(m, vec3(x - 1.35f, 1.15f, z), vec3(x + 1.35f, 1.15f, z), 0.15f, 0.15f, 8, true);
    for (int k = -1; k <= 1; k += 2) {
        const float s = (float)k;
        mesh_beam(m, vec3(x + s * 1.12f, -0.2f, z - 0.35f), vec3(x + s * 1.12f, 1.3f, z), 0.13f, 0.13f);
        mesh_beam(m, vec3(x + s * 1.12f, -0.2f, z + 0.35f), vec3(x + s * 1.12f, 1.3f, z), 0.13f, 0.13f);
        // handles
        mesh_beam(m, vec3(x + s * 1.38f, 1.15f, z), vec3(x + s * 1.38f, 1.15f + s * 0.38f, z), 0.06f, 0.06f);
        mesh_beam(
            m, vec3(x + s * 1.38f, 1.15f + s * 0.38f, z), vec3(x + s * 1.72f, 1.15f + s * 0.38f, z), 0.06f, 0.06f
        );
    }
    use(MATERIAL_PLANKS, 0x9A8C70);
    mesh_tube(m, vec3(x - 0.25f, 1.15f, z), vec3(x + 0.25f, 1.15f, z), 0.21f, 0.21f, 8, true);
    mesh_beam(m, vec3(x, 1.0f, z + 0.17f), vec3(x, 0.3f, z + 0.17f), 0.03f, 0.03f);
}

// what is above a shaft, the heap of stones around it is a part of the ground
static void mine(void) {
    const building_t* b = ctx.b;
    const uint32_t wood = old_wood();
    if (b->style == STYLE_TOWER) {
        cone_hut(wood, MATERIAL_PLANKS);
        return;
    }
    const float hw = 0.5f * b->w - 0.2f, hd = 0.5f * b->d - 0.2f;
    const bool boards = b->style == STYLE_TIMBER;
    use(MATERIAL_PLANKS, wood);
    if (boards) {
        // the front is half open, for light and for the ore
        const float x = -0.15f * b->w;
        walls((box_t){ -hw, hw, -1.0f, b->h, -hd, hd });
        use(MESH_PLAIN, 0x12100E);
        panel(&(opening_t){ SIDE_POS_Z, hd, x + 0.9f, 0.0f, 1.9f, 1.85f }, 0.04f);
        door((opening_t){ SIDE_POS_Z, hd, x - 0.75f, 0.0f, 1.0f, 1.8f }, wood);
    } else {
        for (int i = 0; i < 4; i++) {
            block((i & 1) ? hw : -hw, -1.0f, (i & 2) ? hd : -hd, 0.2f, b->h + 1.0f, 0.2f);
        }
        windlass(0.0f, 0.0f);
    }
    const roof_t r = {
        .x0 = -hw, .x1 = hw, .z0 = -hd, .z1 = hd, .y = b->h, .rise = 0.72f * hd + 0.2f, .eave = 0.45f, .verge = 0.35f,
        .thick = 0.07f, .material = boards ? MATERIAL_PLANKS : MATERIAL_SHINGLES, .tint = boards ? wood : 0x787068,
    };
    roof(&r);
    gables(&r, MATERIAL_PLANKS, wood, 0.0f);
    if (!boards) {
        gables_inside(&r, MATERIAL_PLANKS, wood);
    }
}

// broken ore, the rain has to wash the clay away before it goes to the hammer
static void ore(void) {
    const building_t* b = ctx.b;
    const float r = 0.5f * b->d, h = b->h;
    const bool is_iron = b->style != STYLE_PLAIN;
    use(MATERIAL_ROCK, is_iron ? 0xE05440 : 0xA8A298);
    lathe((ring_t[]){
        { 1.1f * r, -0.4f }, { 0.75f * r, 0.45f * h }, { 0.25f * r, 0.92f * h }, { 0, h },
    }, 4, 0.0f, 0.0f, 0.22f);
    for (int i = 0; i < 46; i++) {
        const float t = sqrtf(rnd(0.0f, 1.0f)), a = rnd(0.0f, 6.28f), size = rnd(0.10f, 0.24f);
        const vec3_t p = polar(a, 1.15f * r * t, h * (1.0f - t) - 0.05f);
        const uint32_t light = is_iron ? 0xD09858 : 0xD8D2C4, dark = is_iron ? 0xD85040 : 0x989288;
        use(MATERIAL_ROCK, shade(i % 5 == 0 ? light : dark, 0.15f));
        mesh_tube(ctx.m, vm_sub(p, vec3(0, size, 0)), vm_add(p, vec3(0, 0.8f * size, 0)), size, 0.5f * size, 5, true);
    }
}

//=== ruins and landmarks ======================================================
#define RUIN_STEP (0.4f)

// how high the wall still is at this position, 't' is from 0 to 1
static float ruin_height(const ruin_wall_t* w, float t, float len, float seed) {
    if (w->door >= 0.0f && fabsf(t - w->door) * len < 0.5f * RUIN_DOOR) {
        return 0.12f;
    }
    // the corners hold longer than the middle
    const float corner = fabsf(2.0f * t - 1.0f), x = t * len;
    const float n = noise2(0.22f * x + seed, seed, 710) + 0.16f * noise2(1.1f * x + seed, seed, 711);
    float h = w->height * (0.55f + 0.35f * corner * corner + 0.70f * n);
    if (w->gable) {
        const float full = w->height * (1.0f + 0.75f * (1.0f - corner));
        h = fminf(full, w->height * (1.15f + 0.6f * n) + 0.8f * (1.0f - corner));
    }
    for (int i = 0; i < w->windows; i++) {
        const float u = ((float)i + 0.5f) / (float)w->windows;
        if (fabsf(t - u) * len < 0.5f) {
            h = fminf(h, 0.36f * w->height + (w->gable ? 0.4f : 0.0f));
        }
    }
    // whole layers of stones
    h = 0.17f * roundf(h / 0.17f) + 0.05f * noise2(2.3f * x, seed, 713);
    return vm_clamp(h, 0.12f * w->height, (w->gable ? 1.8f : 1.0f) * w->height);
}

static void ruin_wall(const ruin_wall_t* w, float seed) {
    mesh_t* m = ctx.m;
    const float len = vm_distance(w->a, w->b), hd = 0.5f * RUIN_THICKNESS;
    const vec2_t dir = vm_mul(vm_sub(w->b, w->a), 1.0f / len), out = vec2(-dir.y, dir.x);
    const int num = clampi((int)(len / (ctx.detail ? RUIN_STEP : 2.0f * RUIN_STEP)), 2, 100);
    const uint32_t stone = shade(0x4A4B42, 0.10f), moss = shade(0x4A5430, 0.15f);
    // the corners are closed, and the top of the wall is narrower
    vec3_t p[4], q[4];
    for (int i = 0; i <= num; i++) {
        const float t = (float)i / (float)num, x = mix(-hd, len + hd, t), h = ruin_height(w, t, len, seed);
        const vec2_t c = mad2(w->a, dir, x);
        const float th = hd * (h > 1.0f ? 0.82f : 0.95f);
        q[0] = vec3(c.x + hd * out.x, -1.2f, c.y + hd * out.y);
        q[1] = vec3(c.x + th * out.x, h, c.y + th * out.y);
        q[2] = vec3(c.x - th * out.x, h + 0.12f * noise2(2.0f * x, seed, 712), c.y - th * out.y);
        q[3] = vec3(c.x - hd * out.x, -1.2f, c.y - hd * out.y);
        if (i > 0) {
            const float u0 = mix(-hd, len + hd, (float)(i - 1) / (float)num);
            for (int k = 0; k < 2; k++) {
                // the same texture coordinates for the whole wall
                const vec3_t c4[4] = {
                    k == 0 ? p[0] : q[3], k == 0 ? q[0] : p[3], k == 0 ? q[1] : p[2], k == 0 ? p[1] : q[2],
                };
                const float us[4] = { k == 0 ? u0 : x, k == 0 ? x : u0, k == 0 ? x : u0, k == 0 ? u0 : x };
                const float s = k == 0 ? 1.0f : -1.0f;
                int v[4];
                use(MATERIAL_DRYSTONE, stone);
                for (int j = 0; j < 4; j++) {
                    v[j] = mesh_vertex(m, &(mesh_vertex_t){
                        .pos = c4[j], .normal = vec3(s * out.x, 0.0f, s * out.y), .uv = vec2(us[j], c4[j].y),
                        .ao = j < 2 ? 0.55f : 1.0f,
                    });
                }
                mesh_triangle(m, v[0], v[1], v[2]);
                mesh_triangle(m, v[0], v[2], v[3]);
            }
            use(MATERIAL_ROCK, moss);
            mesh_quad(m, p[1], q[1], q[2], p[2]);
        }
        if (i == 0 || i == num) {
            use(MATERIAL_DRYSTONE, stone);
            if (i == 0) {
                mesh_quad(m, q[3], q[0], q[1], q[2]);
            } else {
                mesh_quad(m, q[0], q[3], q[2], q[1]);
            }
        }
        for (int k = 0; k < 4; k++) {
            p[k] = q[k];
        }
    }
}

static void loose_stone(float x, float y, float z, float size) {
    const uint32_t grey = (uint32_t)rng_int(&ctx.rng, 40) * 0x010101;
    use(MATERIAL_ROCK, (chance(0.4f) ? 0x565C3C : 0x6A665E) + grey);
    const vec3_t p = vec3(x, y - 0.5f * size, z);
    const vec3_t mid = vm_add(p, vec3(rnd(-0.2f, 0.2f) * size, size, rnd(-0.2f, 0.2f) * size));
    mesh_tube(ctx.m, p, mid, size, 0.8f * size, 5, false);
    mesh_tube(ctx.m, mid, vm_add(mid, vec3(0, 0.35f * size, 0)), 0.8f * size, 0.35f * size, 5, true);
}

// The roof is gone since a long time. What was made of wood is only a few rotten beams.
static void ruin(void) {
    const building_t* b = ctx.b;
    ruin_wall_t list[RUIN_MAX_WALLS];
    const int num = ruin_walls(b, list);
    for (int i = 0; i < num; i++) {
        ruin_wall(&list[i], 7.3f * (float)i + (float)(b->seed & 1023));
    }
    if (!ctx.detail) {
        return;
    }
    // stones which fell down, most of them are next to a wall
    for (int i = 0; i < num; i++) {
        const ruin_wall_t* w = &list[i];
        const float len = vm_distance(w->a, w->b);
        const vec2_t dir = vm_mul(vm_sub(w->b, w->a), 1.0f / len);
        for (int k = 0; k < (int)(len * (w->height > 1.0f ? 2.4f : 0.8f)); k++) {
            const float t = rnd(0.0f, len);
            const float d = RUIN_THICKNESS * 0.5f + fabsf(rnd(-1.0f, 1.0f) * rnd(0.0f, 1.0f)) * 1.9f;
            const float side = chance(0.5f) ? d : -d, near = smooth(1.6f, 0.3f, d);
            const float size = rnd(0.10f, 0.28f);
            const vec2_t p = vec2(w->a.x + dir.x * t - dir.y * side, w->a.y + dir.y * t + dir.x * side);
            loose_stone(p.x, near * rnd(0.0f, 0.3f), p.y, size);
        }
    }
    if (b->style == STYLE_TOWER) {
        return;
    }
    const float hw = 0.42f * b->w, hd = 0.38f * b->d;
    use(MATERIAL_SPRUCE, shade(0x6E6A60, 0.1f));
    for (int i = 0; i < (b->style == STYLE_PLAIN ? 3 : 5); i++) {
        const float x = rnd(-hw, hw), z = rnd(-hd, hd), a = rnd(0.0f, 6.28f), len = rnd(1.2f, 2.9f);
        const float rise = i == 0 && b->style != STYLE_PLAIN ? 1.3f : rnd(0.02f, 0.25f);
        mesh_tube(ctx.m, vec3(x - len * cosf(a) * 0.5f, 0.05f, z - len * sinf(a) * 0.5f),
            vec3(x + len * cosf(a) * 0.5f, rise, z + len * sinf(a) * 0.5f), 0.12f, 0.09f, 6, true);
    }
    // the rest of an oven
    if (b->style == STYLE_DEFAULT) {
        for (int i = 0; i < 16; i++) {
            const float r = 0.9f * sqrtf(rnd(0.0f, 1.0f)), a = rnd(0.0f, 6.28f);
            loose_stone(-0.32f * b->w + r * cosf(a), 0.7f * (1.0f - r) + 0.1f, r * sinf(a) - 0.5f, rnd(0.18f, 0.3f));
        }
    }
}

// The column which was set up after the survey of the forests in 1794, made of white marble. The photo is at
// https://de.wikipedia.org/wiki/Weiße_Frau_(Erzgebirge)
static void monument(void) {
    const uint32_t marble = 0xB8B4AA;
    use(MATERIAL_PLASTER, 0x9A958A);
    block(0.0f, -0.6f, 0.0f, 1.25f, 0.78f, 1.25f);
    use(MATERIAL_PLASTER, marble);
    block(0.0f, 0.18f, 0.0f, 0.78f, 0.80f, 0.78f);
    lathe((ring_t[]){ { 0.27f, 0.98f }, { 0.25f, 2.28f } }, 2, 0.0f, 0.0f, 0.0f);
    block(0.0f, 2.28f, 0.0f, 0.62f, 0.06f, 0.62f);
    if (!ctx.detail) {
        return;
    }
    // an urn on top, and the coat of arms
    lathe((ring_t[]){
        { 0.13f, 2.34f }, { 0.22f, 2.44f }, { 0.25f, 2.60f }, { 0.22f, 2.68f }, { 0.11f, 2.73f },
        { 0.12f, 2.79f }, { 0, 2.80f },
    }, 7, 0.0f, 0.0f, 0.0f);
    mesh_tube(ctx.m, vec3(0.0f, 2.02f, 0.22f), vec3(0.0f, 2.02f, 0.34f), 0.17f, 0.12f, 8, true);
    use(MATERIAL_PLASTER, 0x9E998E);
    for (int i = 0; i < 4; i++) {
        panel(&(opening_t){ i, i == 0 || i == 1 ? 0.39f : -0.39f, 0.0f, 0.27f, 0.54f, 0.60f }, 0.015f);
    }
}

// the heart of a greedy man, it became a stone. It leans against the current
static void heart(void) {
    const building_t* b = ctx.b;
    const int num = 28;
    use(MATERIAL_ROCK, 0x8A7C78);
    vec3_t edge[29], front = vec3(0, 0.52f * b->h, 0.32f * b->d), back = vec3(0, 0.62f * b->h, -0.32f * b->d);
    for (int i = 0; i <= num; i++) {
        const float a = step_angle(i % num, num), s = sinf(a);
        const float x = s * s * s;
        const float y = 0.8125f * cosf(a) - 0.3125f * cosf(2.0f * a) - 0.125f * cosf(3.0f * a) -
                        0.0625f * cosf(4.0f * a);
        edge[i] = vec3(0.5f * b->w * x, 0.55f * b->h + 0.62f * b->h * y, -0.12f * b->d * y);
    }
    for (int k = 0; k < 2; k++) {
        const vec3_t mid = k == 0 ? front : back, bulge = vec3(0, 0, (k == 0 ? 0.22f : -0.22f) * b->d);
        for (int i = 0; i < num; i++) {
            const vec3_t e0 = edge[k == 0 ? i + 1 : i], e1 = edge[k == 0 ? i : i + 1];
            const vec3_t m0 = vm_add(vm_lerp(mid, e0, 0.6f), bulge), m1 = vm_add(vm_lerp(mid, e1, 0.6f), bulge);
            mesh_quad(ctx.m, e0, e1, m1, m0);
            mesh_tri(ctx.m, m0, m1, vm_add(mid, vm_mul(bulge, 1.25f)));
        }
    }
}

static void well(void) {
    const building_t* b = ctx.b;
    mesh_t* m = ctx.m;
    const float r = 0.42f * b->w;
    use(MATERIAL_DRYSTONE, 0x84807A);
    mesh_tube(m, vec3(0, -0.8f, 0), vec3(0, 0.85f, 0), r, r, 12, false);
    // the ring on top is flat, the water is a dark disc
    for (int i = 0; i < 12; i++) {
        const float a0 = step_angle(i, 12), a1 = step_angle(i + 1, 12), q = 0.72f * r;
        mesh_quad(
            m, vec3(r * cosf(a1), 0.85f, r * sinf(a1)), vec3(r * cosf(a0), 0.85f, r * sinf(a0)),
            vec3(q * cosf(a0), 0.85f, q * sinf(a0)), vec3(q * cosf(a1), 0.85f, q * sinf(a1))
        );
    }
    // the inner side
    for (int i = 0; i < 12; i++) {
        const float a0 = step_angle(i, 12), a1 = step_angle(i + 1, 12), q = 0.72f * r;
        const vec2_t p0 = vec2(q * cosf(a0), q * sinf(a0)), p1 = vec2(q * cosf(a1), q * sinf(a1));
        mesh_wall(m, vec3(p0.x, 0.3f, p0.y), vec3(p1.x, 0.3f, p1.y), vec3(p1.x, 0.85f, p1.y),
            vec3(p0.x, 0.85f, p0.y), 0.15f);
    }
    use(MESH_PLAIN, 0x15181A);
    mesh_tube(m, vec3(0, 0.25f, 0), vec3(0, 0.38f, 0), 0.74f * r, 0.74f * r, 12, true);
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

static void pales(void) {
    const building_t* b = ctx.b;
    mesh_t* m = ctx.m;
    const float hw = 0.5f * b->w;
    const uint32_t tint = shade(0x7C7264, 0.12f);
    use(MATERIAL_PLANKS, tint);
    if (!ctx.detail) {
        const float y0 = ground_at(-hw, 0.0f), y1 = ground_at(hw, 0.0f), h = 0.92f * b->h;
        const vec3_t a0 = vec3(-hw, y0 - 0.1f, 0), a1 = vec3(hw, y1 - 0.1f, 0);
        const vec3_t b0 = vec3(-hw, y0 + h, 0), b1 = vec3(hw, y1 + h, 0);
        mesh_wall(m, a0, a1, b1, b0, 0.6f);
        mesh_wall(m, a1, a0, b0, b1, 0.6f);
        return;
    }
    const int num = clampi((int)(b->w / DETAIL_PALES_LENGTH + 0.5f), 1, 1000);
    const float len = b->w / (float)num;
    for (int i = 0; i < num; i++) {
        const float x0 = -hw + (float)i * len, y0 = ground_at(x0, 0.0f), y1 = ground_at(x0 + len, 0.0f);
        // half of them are turned around, so that a fence doesn't look too regular
        const float side = chance(0.5f) ? 1.0f : -1.0f;
        const mat44_t frame = frame_yz44(vec3(0, 1, 0), vec3(0, 0, side), vec3(x0 + 0.5f * len, 0.5f * (y0 + y1), 0));
        const detail_type_t type = DETAIL_PALES + (detail_type_t)rng_int(&ctx.rng, DETAIL_NUM_PALES);
        const vec3_t scale = vec3(len / DETAIL_PALES_LENGTH, b->h, 1);
        add_detail(type, frame, scale, tint)->slope = side * (y1 - y0) / len;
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
    if (b->style == STYLE_TIMBER) {
        wattle(vec2(-0.5f * b->w, 0.0f), vec2(0.5f * b->w, 0.0f), b->h);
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
    static const uint32_t cloth[4] = { 0, 0x7E7868, 0x86806E, 0x746A56 };
    const float hw = 0.5f * b->w, hd = 0.5f * b->d;
    use(MATERIAL_PLANKS, 0x7A6A58);
    for (int i = 0; i < 4; i++) {
        block((i & 1) ? hw : -hw, -0.3f, (i & 2) ? hd : -hd, 0.1f, b->h + ((i & 2) ? 0.0f : 0.5f) + 0.3f, 0.1f);
    }
    block(0.0f, 0.82f, 0.35f * b->d, b->w, 0.07f, 0.8f);
    block(0.0f, 0.0f, 0.42f * b->d, b->w - 0.1f, 0.82f, 0.06f);
    // linen without a color, or just boards
    const bool boards = (b->seed & 3) == 0;
    use(boards ? MATERIAL_PLANKS : MATERIAL_PLASTER, boards ? 0x766A5A : cloth[b->seed & 3]);
    const float over = hw + 0.2f, y0 = b->h - 0.1f, y1 = b->h + 0.5f;
    enum { NUM = 4 };
    for (int i = 0; i < NUM; i++) {
        // it hangs down a bit between the posts
        const float t0 = (float)i / NUM, t1 = (float)(i + 1) / NUM, deep = boards ? 0.0f : 0.5f;
        const float s0 = deep * t0 * (1.0f - t0), s1 = deep * t1 * (1.0f - t1);
        const float x0 = mix(-over, over, t0), x1 = mix(-over, over, t1);
        const vec3_t a = vec3(x0, y0 - s0, hd + 0.35f), c = vec3(x1, y0 - s1, hd + 0.35f);
        const vec3_t d = vec3(x1, y1 - s1, -hd - 0.1f), e = vec3(x0, y1 - s0, -hd - 0.1f);
        mesh_quad(ctx.m, a, c, d, e);
        mesh_quad(ctx.m, e, d, c, a);
    }
    // goods
    static const uint32_t goods[4] = { 0x7E5638, 0x66684A, 0x8E8264, 0x5A4636 };
    for (int i = 0; i < 7; i++) {
        const float x = mix(-hw + 0.3f, hw - 0.3f, step01(i, 7));
        use(MESH_PLAIN, goods[rng_int(&ctx.rng, 4)]);
        const float r = rnd(0.12f, 0.2f);
        mesh_tube(
            ctx.m, vec3(x, 0.88f, 0.32f * b->d), vec3(x, 0.88f + rnd(0.12f, 0.3f), 0.32f * b->d), r, r * 0.8f, 8, true
        );
    }
}

// somebody has already taken some of it
static float woodpile_top(float x) {
    return ctx.b->h * (0.88f + 0.30f * noise2(0.6f * x, (float)(ctx.b->seed & 255), 730));
}

// Split firewood. It would roll away, so there are posts with a brace at both ends, and two poles keep it dry.
static void woodpile(void) {
    const building_t* b = ctx.b;
    mesh_t* m = ctx.m;
    const float hw = 0.5f * b->w - 0.12f, hd = 0.5f * b->d, row = 0.135f, first = 0.12f;
    use(MATERIAL_SPRUCE, 0x6E6660);
    for (int k = -1; k <= 1; k += 2) {
        const float z = 0.6f * hd * (float)k;
        mesh_tube(m, vec3(-hw - 0.1f, 0.03f, z), vec3(hw + 0.1f, 0.03f, z), 0.07f, 0.06f, 5, true);
        for (int i = -1; i <= 1; i += 2) {
            // the load pushes them outwards
            const float s = (float)i, x = s * (hw + 0.07f), h = b->h + rnd(0.10f, 0.35f);
            mesh_tube(m, vec3(x, -0.5f, z), vec3(x + s * rnd(0.03f, 0.10f), h, z), 0.055f, 0.045f, 5, true);
            mesh_tube(m, vec3(x + s * 0.75f, -0.1f, z), vec3(x + s * 0.05f, 0.72f * b->h, z), 0.045f, 0.04f, 4, true);
        }
    }
    // it's dark between the logs
    use(MESH_PLAIN, 0x100E0C);
    block(0.0f, first, 0.0f, 2.0f * hw - 0.3f, 0.68f * b->h - first, 2.0f * hd - 0.3f);
    for (int y = 0; first + row * (float)(y + 1) < b->h + 0.1f; y++) {
        bool down = (y & 1) != 0;
        for (float x = -hw; x < hw - 0.07f; down = !down) {
            const float w = fminf(rnd(0.12f, 0.20f), hw - x), at = x + 0.5f * w, h = rnd(0.14f, 0.17f);
            const float top = woodpile_top(at);
            const float kind = rnd(0.0f, 1.0f), z = rnd(-0.06f, 0.06f), len = hd + rnd(-0.05f, 0.03f);
            if (first + row * ((float)y + 0.5f) < top) {
                const detail_type_t type = DETAIL_BILLET + (kind < 0.22f ? 0 : (kind < 0.55f ? 1 : 2));
                const float side = down ? -1.0f : 1.0f;
                const vec3_t pos = vec3(at, first + row * ((float)y + 0.5f), z);
                add_detail(type, frame44(vec3(side, 0, 0), vec3(0, 0, 1), vec3(0, -side, 0), pos),
                    vec3(1.06f * w, 2.0f * len, h), shade(0x808080, 0.16f));
            }
            x += w;
        }
    }
    // the same from far away
    const int num = (int)ceilf(2.0f * hw / 0.7f);
    for (int i = 0; i < num; i++) {
        const float w = 2.0f * hw / (float)num, x = ((float)i + 0.5f) * w - hw, h = woodpile_top(x) - first;
        add_detail(DETAIL_STACK, trans44(vec3(x, first + 0.5f * h, 0.0f)), vec3(w, h, 2.0f * hd), 0x808080);
    }
}

static void haystack(void) {
    const building_t* b = ctx.b;
    const vec3_t scale = vm_mul(vec3(b->w, b->h, b->w), 1.0f / 3.0f);
    add_detail(DETAIL_HAYSTACK, trans44(vec3(0, 0, 0)), scale, shade(0x808080, 0.1f));
}

// All the bread for some weeks is baked at once. Away from the houses because of the sparks, and with its own roof,
// because rain destroys the clay.
static void oven(void) {
    const building_t* b = ctx.b;
    const float hw = 0.5f * b->w, hd = 0.5f * b->d, dome = 0.40f * b->w, front = 0.42f * b->d;
    const uint32_t wood = old_wood();
    use(MATERIAL_DRYSTONE, 0x767068);
    walls((box_t){ -0.42f * b->w, 0.42f * b->w, -1.0f, 0.75f, -0.42f * b->d, front });
    mesh_quad(ctx.m, vec3(-0.42f * b->w, 0.75f, front), vec3(0.42f * b->w, 0.75f, front),
        vec3(0.42f * b->w, 0.75f, -0.42f * b->d), vec3(-0.42f * b->w, 0.75f, -0.42f * b->d));
    use(MATERIAL_PLASTER, 0x7A6044);
    lathe((ring_t[]){ { dome, 0.70f }, { 0.95f * dome, 1.05f }, { 0.70f * dome, 1.42f }, { 0.35f * dome, 1.60f },
        { 0, 1.64f } }, 5, 0.0f, -0.08f * b->d, 0.06f);
    use(MATERIAL_PLANKS, wood);
    for (int i = 0; i < 4; i++) {
        block((i & 1) ? hw : -hw, -0.6f, (i & 2) ? hd : -hd, 0.16f, b->h + 0.6f, 0.16f);
    }
    const roof_t r = {
        .x0 = -hw, .x1 = hw, .z0 = -hd, .z1 = hd, .y = b->h, .rise = 0.55f * b->d, .eave = 0.35f, .verge = 0.35f,
        .thick = 0.07f, .material = MATERIAL_SHINGLES, .tint = 0x78736A,
    };
    roof(&r);
    if (!ctx.detail) {
        return;
    }
    // the mouth, black from the smoke
    const float z = front - 0.05f;
    use(MATERIAL_DRYSTONE, 0x5A544E);
    block(-0.38f, 0.75f, z - 0.25f, 0.24f, 0.55f, 0.5f);
    block(0.38f, 0.75f, z - 0.25f, 0.24f, 0.55f, 0.5f);
    block(0.0f, 1.24f, z - 0.25f, 1.0f, 0.18f, 0.5f);
    use(MESH_PLAIN, 0x0E0C0A);
    panel(&(opening_t){ SIDE_POS_Z, z - 0.1f, 0.0f, 0.75f, 0.52f, 0.5f }, 0.0f);
}

// Height of the heap at x and z, from -1 to 1. It's piled up with a fork: wide and flat, with an uneven top.
static float dung_height(float x, float z) {
    const float seed = (float)(ctx.b->seed & 255), n = noise2(2.3f * x + seed, 2.3f * z, 740);
    const float d = powf(powf(fabsf(x), 3.5f) + powf(fabsf(z), 3.5f), 1.0f / 3.5f) + 0.14f * n;
    const float side = sat(1.45f * smooth(1.05f, 0.10f, d));
    const float bumps = 0.14f * noise2(5.0f * x + seed, 5.0f * z, 742);
    const float top = 0.80f + 0.26f * noise2(1.7f * x, 1.7f * z + seed, 741) + bumps;
    return 0.85f * ctx.b->h * side * top - 0.10f * smooth(0.90f, 1.05f, d);
}

static void dungheap(void) {
    enum { NUM = 18 };
    const building_t* b = ctx.b;
    mesh_t* m = ctx.m;
    const float r = 0.5f * b->w, e = 0.06f;
    int idx[NUM + 1][NUM + 1];
    for (int j = 0; j <= NUM; j++) {
        for (int i = 0; i <= NUM; i++) {
            const float x = 2.2f * step01(i, NUM + 1) - 1.1f, z = 2.2f * step01(j, NUM + 1) - 1.1f;
            const float dx = dung_height(x + e, z) - dung_height(x - e, z);
            const float dz = dung_height(x, z + e) - dung_height(x, z - e), y = dung_height(x, z);
            // fresh straw on one side, the rest is old, wet and dark
            const float patch = noise2(1.3f * x, 1.3f * z + (float)(b->seed & 127), 743);
            const float fresh = smooth(0.1f, 0.5f, patch + 0.25f * x);
            use(MATERIAL_DUNG, fresh > 0.5f ? 0xA09888 : (y < 0.25f * b->h ? 0x5C5650 : 0x807870));
            idx[j][i] = mesh_vertex(m, &(mesh_vertex_t){
                .pos = vec3(r * x, ground_at(r * x, r * z) + y, r * z),
                .normal = vm_normalize(vec3(-dx, 2.0f * e * r, -dz)),
                .uv = vec2(1.6f * r * x + 0.5f * y, 1.6f * r * z + 0.9f * y), .ao = mix(0.6f, 1.0f, sat(y / b->h)),
            });
        }
    }
    for (int j = 0; j < NUM; j++) {
        for (int i = 0; i < NUM; i++) {
            mesh_triangle(m, idx[j][i], idx[j + 1][i], idx[j + 1][i + 1]);
            mesh_triangle(m, idx[j][i], idx[j + 1][i + 1], idx[j][i + 1]);
        }
    }
    // straw from the stable sticks out everywhere
    for (int i = 0; i < (int)(45.0f * b->w * b->w); i++) {
        const float x = rnd(-0.95f, 0.95f), z = rnd(-0.95f, 0.95f), a = rnd(0.0f, 6.28f), len = rnd(0.06f, 0.20f);
        const float y0 = dung_height(x, z), y1 = dung_height(x + len * cosf(a) / r, z + len * sinf(a) / r);
        if (y0 < 0.02f) {
            continue;
        }
        const float ground = ground_at(r * x, r * z);
        use(MATERIAL_PLASTER, shade(chance(0.25f) ? 0x54462A : (chance(0.5f) ? 0x382D1C : 0x241C13), 0.25f));
        mesh_beam(m, vec3(r * x, ground + y0 - 0.01f, r * z),
            vec3(r * x + len * cosf(a), ground + y1 + rnd(-0.01f, 0.035f), r * z + len * sinf(a)), 0.009f, 0.006f);
    }
    // a board for the wheelbarrow, and the fork
    use(MATERIAL_PLANKS, 0x74695A);
    if (b->w > 2.3f) {
        mesh_beam(m, vec3(1.45f * r, ground_at(1.45f * r, 0.2f * r) + 0.03f, 0.2f * r),
            vec3(0.45f * r, ground_at(0.45f * r, 0.1f * r) + dung_height(0.45f, 0.1f) + 0.05f, 0.1f * r), 0.26f, 0.04f);
    }
    const float y = dung_height(-0.2f, 0.25f);
    mesh_tube(m, vec3(-0.2f * r, y - 0.05f, 0.25f * r), vec3(-0.32f * r, y + 1.25f, 0.42f * r), 0.02f, 0.02f, 5, true);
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

void building_mesh(mesh_t* m, mesh_t* flat, detail_list_t* details, const building_t* b, mesh_ground_t ground) {
    ctx.m = m;
    ctx.solid = m;
    ctx.flat = flat;
    ctx.b = b;
    ctx.ground = ground;
    ctx.rng = rng_init(b->seed);
    ctx.detail_rng = rng_init(hash_u32(b->seed + 1));
    ctx.details = details;
    ctx.detail = details != NULL;
    switch (b->type) {
        case BUILDING_FARMHOUSE: case BUILDING_BARN: case BUILDING_SHED: case BUILDING_GRANARY: case BUILDING_SMITHY:
        case BUILDING_TOWNHOUSE:
            house_mesh();
            break;
        case BUILDING_OVEN: oven(); break;
        case BUILDING_CHURCH: church(); break;
        case BUILDING_ABBEY: abbey(); break;
        case BUILDING_HALL: hall(); break;
        case BUILDING_KEEP: keep(); break;
        case BUILDING_TOWER: tower(); break;
        case BUILDING_GATE: gate(); break;
        case BUILDING_WALL:
            if (b->style == STYLE_ROUGH) {
                dry_wall();
            } else {
                town_wall();
            }
            break;
        case BUILDING_MILL: mill(); break;
        case BUILDING_BRIDGE: bridge_mesh(); break;
        case BUILDING_WEIR: weir(); break;
        case BUILDING_KILN: kiln(); break;
        case BUILDING_MINE: mine(); break;
        case BUILDING_CONE_HUT: cone_hut(shade(0x5E5444, 0.12f), MATERIAL_SOIL); break;
        case BUILDING_RUIN: ruin(); break;
        case BUILDING_MONUMENT: monument(); break;
        case BUILDING_CHARNEL: charnel_mesh(); break;
        case BUILDING_GALLOWS: gallows_mesh(); break;
        case BUILDING_CLOISTER: cloister_mesh(); break;
        case BUILDING_BREWHOUSE: brewhouse_mesh(); break;
        default:
            break;
    }
    if (!ctx.detail) {
        return;
    }
    switch (b->type) {
        case BUILDING_ORE: ore(); break;
        case BUILDING_HEART: heart(); break;
        case BUILDING_WELL: well(); break;
        case BUILDING_CROSS:
            if (b->style == STYLE_TIMBER) {
                churchyard_cross_mesh();
            } else {
                cross();
            }
            break;
        case BUILDING_GRAVE: grave_mesh(); break;
        case BUILDING_FENCE: fence(); break;
        case BUILDING_STALL: stall(); break;
        case BUILDING_WOODPILE: woodpile(); break;
        case BUILDING_HAYSTACK: haystack(); break;
        case BUILDING_CART: cart(); break;
        case BUILDING_DUNGHEAP: dungheap(); break;
        case BUILDING_GARDEN: garden_mesh(); break;
        case BUILDING_BARRELS: barrels_mesh(); break;
        case BUILDING_BEEHIVES: beehives_mesh(); break;
        default: break;
    }
}
