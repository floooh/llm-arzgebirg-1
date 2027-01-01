// LLM maintained
// Nothing of these buildings is left in Grünhain, see "Grünhain monastery" in docs/spec/places.md for the models.
#include "procgen/impl/monastery_mesh.h"
#include "procgen/impl/building_parts.h"

#define STONE (0x8E877A)

// The front is where 'n' points to.
static void face(vec3_t a, vec3_t b, vec3_t c, vec3_t d, vec3_t n) {
    if (vm_dot(vm_cross(vm_sub(b, a), vm_sub(d, a)), n) < 0.0f) {
        mesh_quad(ctx.m, b, a, d, c);
    } else {
        mesh_quad(ctx.m, a, b, c, d);
    }
}

//=== cloister =================================================================
#define SILL (0.72f)
#define SPRING (1.75f)          // here the arches start
#define ARCH (0.95f)            // height of the pointed part

typedef struct {
    vec2_t a, dir, out;
    int bays;
    float width;                // of one bay
    float height, high;         // of the wall: at the garth, and on the other side, because the roof isn't level
    bool door;
} arcade_t;

static vec3_t arcade_pos(const arcade_t* c, float u, float y, int side) {
    const float across = 0.5f * CLOISTER_WALL * (float)side;
    const vec2_t p = vec2(c->a.x + c->dir.x * u + c->out.x * across, c->a.y + c->dir.y * u + c->out.y * across);
    return vec3(p.x, y, p.y);
}

static void arcade_face(const arcade_t* c, int side, float u0, float u1, float lo0, float lo1, float hi) {
    const vec3_t n = vec3(c->out.x * (float)side, 0.0f, c->out.y * (float)side);
    face(arcade_pos(c, u0, lo0, side), arcade_pos(c, u1, lo1, side), arcade_pos(c, u1, hi, side),
        arcade_pos(c, u0, hi, side), n);
}

// a part of the wall which is visible from both sides, up to the roof
static void arcade_faces(const arcade_t* c, float u0, float u1, float lo0, float lo1) {
    arcade_face(c, -1, u0, u1, lo0, lo1, c->height);
    arcade_face(c, 1, u0, u1, lo0, lo1, c->high);
}

// the inner side of an opening
static void arcade_reveal(const arcade_t* c, float u0, float y0, float u1, float y1, vec3_t n) {
    face(arcade_pos(c, u0, y0, -1), arcade_pos(c, u1, y1, -1), arcade_pos(c, u1, y1, 1), arcade_pos(c, u0, y0, 1), n);
}

static float arch_height(float s) {
    return SPRING + ARCH * powf(1.0f - fminf(fabsf(s), 1.0f), 0.62f);
}

static void arcade(const arcade_t* c) {
    const int segs = ctx.detail ? 10 : 4;
    const float half = 0.5f * (c->width - CLOISTER_PIER);
    const vec3_t along = vec3(c->dir.x, 0.0f, c->dir.y);
    // 'a' is in the middle of the wall, so the outer sides of two walls would not meet at the corner
    const float len = (float)c->bays * c->width, thick = 0.5f * CLOISTER_WALL;
    use(MATERIAL_PLASTER, 0x928C80);
    arcade_face(c, 1, -thick, 0.0f, -0.3f, -0.3f, c->high);
    arcade_face(c, 1, len, len + thick, -0.3f, -0.3f, c->high);
    for (int i = 0; i < c->bays; i++) {
        const float mid = ((float)i + 0.5f) * c->width, u0 = mid - half, u1 = mid + half;
        const bool door = c->door && i == c->bays / 2;
        use(MATERIAL_PLASTER, 0x928C80);
        arcade_faces(c, u0 - 0.5f * CLOISTER_PIER, u0, -0.3f, -0.3f);
        arcade_faces(c, u1, u1 + 0.5f * CLOISTER_PIER, -0.3f, -0.3f);
        if (!door) {
            arcade_face(c, -1, u0, u1, -0.3f, -0.3f, SILL);
            arcade_face(c, 1, u0, u1, -0.3f, -0.3f, SILL);
        }
        for (int k = 0; k < segs; k++) {
            const float s0 = 2.0f * step01(k, segs + 1) - 1.0f, s1 = 2.0f * step01(k + 1, segs + 1) - 1.0f;
            const float y0 = arch_height(s0), y1 = arch_height(s1);
            use(MATERIAL_PLASTER, 0x928C80);
            arcade_faces(c, mid + half * s0, mid + half * s1, y0, y1);
            use(MATERIAL_GNEISS, 0x5C574E);
            arcade_reveal(c, mid + half * s0, y0, mid + half * s1, y1, vec3(0.0f, -1.0f, 0.0f));
        }
        use(MATERIAL_GNEISS, STONE);
        arcade_reveal(c, u0, door ? 0.0f : SILL, u0, SPRING, along);
        arcade_reveal(c, u1, door ? 0.0f : SILL, u1, SPRING, vm_mul(along, -1.0f));
        if (door || !ctx.detail) {
            continue;
        }
        arcade_reveal(c, u0, SILL, u1, SILL, vec3(0.0f, 1.0f, 0.0f));
        // a thin column divides the window
        const vec3_t foot = arcade_pos(c, mid, SILL, 0), top = arcade_pos(c, mid, SPRING + ARCH, 0);
        mesh_tube(ctx.m, foot, top, 0.075f, 0.075f, 8, false);
        mesh_tube(ctx.m, foot, vm_add(foot, vec3(0, 0.14f, 0)), 0.13f, 0.08f, 8, false);
        const vec3_t cap = arcade_pos(c, mid, SPRING - 0.18f, 0);
        mesh_tube(ctx.m, cap, vm_add(cap, vec3(0, 0.18f, 0)), 0.08f, 0.15f, 8, true);
        // and two smaller arches
        for (int k = 0; k < 8; k++) {
            const float t0 = 0.25f * (float)(k & 3), t1 = t0 + 0.25f, from = k < 4 ? u0 : mid;
            const float y0 = SPRING + 0.52f * sinf(VECMATH_PI * t0), y1 = SPRING + 0.52f * sinf(VECMATH_PI * t1);
            mesh_beam(ctx.m, arcade_pos(c, from + half * t0, y0, 0), arcade_pos(c, from + half * t1, y1, 0), 0.09f,
                0.11f);
        }
    }
}

// Where the monks washed their hands before they went to the dining hall.
static void fountain(float z, float size) {
    mesh_t* m = ctx.m;
    const float half = 0.5f * size, h = 3.3f, r = CLOISTER_BASIN;
    const vec2_t p[4] = { { -half, z + half }, { -half, z - half }, { half, z - half }, { half, z + half } };
    for (int i = 0; i < 3; i++) {
        const vec2_t dir = vm_mul(vm_sub(p[i + 1], p[i]), 1.0f / size);
        arcade(&(arcade_t){
            .a = p[i], .dir = dir, .out = vec2(dir.y, -dir.x), .bays = CLOISTER_FOUNTAIN_BAYS,
            .width = size / CLOISTER_FOUNTAIN_BAYS, .height = h, .high = h,
        });
    }
    // it covers the top of the walls, and ends at the walk
    const float eave = 0.6f;
    pyramid(0.0f, z - 0.5f * eave, size + 2.0f * eave, size + eave, h - 0.03f, 0.72f * size, 0.0f, MATERIAL_SHINGLES,
        0x6C675F);
    if (!ctx.detail) {
        return;
    }
    use(MATERIAL_COBBLE, 0x7A746A);
    face(vec3(-half, 0.12f, z + half), vec3(half, 0.12f, z + half), vec3(half, 0.12f, z - half),
        vec3(-half, 0.12f, z - half), vec3(0, 1, 0));
    use(MATERIAL_GNEISS, STONE);
    mesh_tube(m, vec3(0, 0, z), vec3(0, 0.75f, z), 0.86f * r, r, 16, true);
    mesh_tube(m, vec3(0, 0.75f, z), vec3(0, 0.86f, z), r, r, 16, false);
    for (int i = 0; i < 16; i++) {
        // the rim, and the inner side of the basin
        const float a0 = step_angle(i, 16), a1 = step_angle(i + 1, 16), q = 0.86f * r;
        const vec3_t o0 = vec3(r * cosf(a0), 0.86f, z + r * sinf(a0)), o1 = vec3(r * cosf(a1), 0.86f, z + r * sinf(a1));
        const vec3_t i0 = vec3(q * cosf(a0), 0.86f, z + q * sinf(a0)), i1 = vec3(q * cosf(a1), 0.86f, z + q * sinf(a1));
        face(o0, o1, i1, i0, vec3(0, 1, 0));
        const vec3_t down = vec3(0, -0.12f, 0);
        face(vm_add(i0, down), vm_add(i1, down), i1, i0, vec3(-cosf(a0), 0, -sinf(a0)));
    }
    mesh_tube(m, vec3(0, 0.7f, z), vec3(0, 1.35f, z), 0.13f, 0.10f, 8, false);
    mesh_tube(m, vec3(0, 1.32f, z), vec3(0, 1.52f, z), 0.12f, 0.46f, 12, true);
    mesh_tube(m, vec3(0, 1.5f, z), vec3(0, 1.8f, z), 0.07f, 0.05f, 6, true);
    use(MESH_PLAIN, 0x1A2428);
    mesh_tube(m, vec3(0, 0.76f, z), vec3(0, 0.79f, z), 0.87f * r, 0.87f * r, 16, true);
    mesh_tube(m, vec3(0, 1.52f, z), vec3(0, 1.53f, z), 0.40f, 0.40f, 12, true);
}

void cloister_mesh(void) {
    const building_t* b = ctx.b;
    const float hw = 0.5f * b->w, hd = 0.5f * b->d, x = hw - CLOISTER_WALK, z = hd - CLOISTER_WALK;
    const float eave = 0.35f, y0 = b->h - 0.12f, y1 = b->h + 1.35f;
    // corners of the walk: at the halls, and at the garth
    const vec2_t out[4] = { { -hw, hd }, { hw, hd }, { hw, -hd }, { -hw, -hd } };
    const vec2_t in[4] = { { -x, z }, { x, z }, { x, -z }, { -x, -z } };
    // the roof goes into the walls of the halls, otherwise light comes through below its upper edge
    const float into = 0.3f, y2 = y1 + into * (y1 - y0) / (CLOISTER_WALK + eave);
    for (int i = 0; i < 4; i++) {
        const int k = (i + 1) & 3;
        const float len = vm_distance(in[i], in[k]);
        const vec2_t dir = vm_mul(vm_sub(in[k], in[i]), 1.0f / len), side = vec2(-dir.y, dir.x);
        arcade(&(arcade_t){
            .a = in[i], .dir = dir, .out = side, .bays = CLOISTER_BAYS, .width = len / CLOISTER_BAYS,
            .height = b->h - 0.11f, .high = b->h + 0.06f, .door = true,
        });
        // The roof leans against the halls, and is lower at the garth. Boards on the lower side.
        const vec2_t e0 = vm_mul(in[i], vec2((x - eave) / x, (z - eave) / z));
        const vec2_t e1 = vm_mul(in[k], vec2((x - eave) / x, (z - eave) / z));
        const vec3_t a = vec3(e0.x, y0, e0.y), c = vec3(e1.x, y0, e1.y);
        const vec2_t o0 = vm_mul(out[i], vec2((hw + into) / hw, (hd + into) / hd));
        const vec2_t o1 = vm_mul(out[k], vec2((hw + into) / hw, (hd + into) / hd));
        const vec3_t d = vec3(o1.x, y2, o1.y), e = vec3(o0.x, y2, o0.y);
        // The boards are lower at the halls. So close to a thin roof, a shadow would be missing.
        const vec3_t drop = vec3(0.0f, -0.09f, 0.0f), low = vec3(0.0f, -0.36f, 0.0f);
        use(MATERIAL_SHINGLES, 0x6C675F);
        face(a, c, d, e, vec3(0, 1, 0));
        use(MATERIAL_PLANKS, 0x5A4E42);
        face(vm_add(a, drop), vm_add(c, drop), vm_add(d, low), vm_add(e, low), vec3(0, -1, 0));
        face(vm_add(a, drop), vm_add(c, drop), c, a, vec3(-side.x, 0, -side.y));
        if (ctx.detail) {
            use(MATERIAL_COBBLE, 0x7A746A);
            face(vec3(in[i].x, 0.12f, in[i].y), vec3(in[k].x, 0.12f, in[k].y), vec3(out[k].x, 0.12f, out[k].y),
                vec3(out[i].x, 0.12f, out[i].y), vec3(0, 1, 0));
            use(MATERIAL_PLANKS, 0x5A4E42);
            const int num = CLOISTER_BAYS * 2;
            for (int j = 0; j <= num; j++) {
                const float t = (float)j / (float)num;
                const vec2_t p = vm_lerp(in[i], in[k], t), q = vm_add(p, vm_mul(side, CLOISTER_WALK));
                mesh_beam(ctx.m, vec3(p.x, b->h - 0.02f, p.y), vec3(q.x, y1 - 0.39f, q.y), 0.12f, 0.16f);
            }
        }
    }
    const float size = cloister_fountain(b);
    fountain(z - 0.5f * size, size);
    if (!ctx.detail) {
        return;
    }
    // The paths meet in the middle of the garth. The one from the dining hall ends at the fountain.
    const float hp = 0.7f, y = 0.10f, up = z - size;
    use(MATERIAL_PEBBLES, 0x7E766A);
    const vec3_t n = vec3(0, 1, 0);
    face(vec3(-x, y, hp), vec3(x, y, hp), vec3(x, y, -hp), vec3(-x, y, -hp), n);
    face(vec3(-hp, y, -hp), vec3(hp, y, -hp), vec3(hp, y, -z), vec3(-hp, y, -z), n);
    face(vec3(-hp, y, up), vec3(hp, y, up), vec3(hp, y, hp), vec3(-hp, y, hp), n);
}

//=== brewery ==================================================================
// Below are the kettle and the vats, above the floor where the barley germinates, and the kiln with its vent.
void brewhouse_mesh(void) {
    const building_t* b = ctx.b;
    const uint32_t wood = 0x5E4C3C, wall = shade(0x87806F, 0.05f);
    const box_t w = { -0.5f * b->w, 0.5f * b->w, -2.5f, b->h, -0.5f * b->d, 0.5f * b->d };
    const roof_t r = {
        .x0 = w.x0, .x1 = w.x1, .z0 = w.z0, .z1 = w.z1, .y = b->h, .rise = 0.82f * b->d, .eave = 0.4f, .verge = 0.15f,
        .thick = 0.1f, .material = MATERIAL_SHINGLES, .tint = shade(0x70695F, 0.1f),
    };
    use(MATERIAL_MASONRY, wall);
    walls(w);
    quoins((box_t){ w.x0, w.x1, 0.0f, b->h, w.z0, w.z1 });
    roof(&r);
    gables(&r, MATERIAL_MASONRY, wall, 0.0f);
    const float top = b->h + r.rise, kx = -0.26f * b->w, cx = w.x1 - 1.0f;
    // the large chimney above the kettle, at the gable like in Chorin
    use(MATERIAL_MASONRY, 0x6A625A);
    block(cx, b->h + 0.3f * r.rise, 0.0f, 1.5f, 0.7f * r.rise + 1.9f, 1.9f);
    block(cx, top + 1.7f, 0.0f, 1.75f, 0.25f, 2.15f);
    // the warm air of the kiln goes out below a small roof
    use(MATERIAL_PLANKS, wood);
    walls((box_t){ kx - 1.3f, kx + 1.3f, top - 1.6f, top + 0.5f, -0.9f, 0.9f });
    use(MESH_PLAIN, 0x14110E);
    walls((box_t){ kx - 1.15f, kx + 1.15f, top + 0.5f, top + 1.2f, -0.75f, 0.75f });
    use(MATERIAL_PLANKS, wood);
    for (int i = 0; i < 4; i++) {
        block(kx + ((i & 1) ? 1.2f : -1.2f), top + 0.4f, (i & 2) ? 0.8f : -0.8f, 0.16f, 0.9f, 0.16f);
    }
    const roof_t vent = {
        .x0 = kx - 1.3f, .x1 = kx + 1.3f, .z0 = -0.9f, .z1 = 0.9f, .y = top + 1.25f, .rise = 1.1f, .eave = 0.3f,
        .verge = 0.3f, .thick = 0.07f, .material = MATERIAL_SHINGLES, .tint = r.tint,
    };
    roof(&vent);
    gables(&vent, MATERIAL_PLANKS, wood, 0.0f);
    if (!ctx.detail) {
        return;
    }
    use(MESH_PLAIN, 0x0C0A09);
    face(vec3(cx - 0.5f, top + 1.96f, 0.7f), vec3(cx + 0.5f, top + 1.96f, 0.7f), vec3(cx + 0.5f, top + 1.96f, -0.7f),
        vec3(cx - 0.5f, top + 1.96f, -0.7f), vec3(0, 1, 0));
    smoke_hole(&r, 0.20f * b->w, SIDE_POS_Z, 0.45f, 1.6f);
    smoke_hole(&r, 0.02f * b->w, SIDE_POS_Z, 0.45f, 1.6f);
    // wide enough for the barrels
    arch_door((opening_t){ SIDE_POS_Z, w.z1, 0.10f * b->w, 0.0f, 2.4f, 2.8f }, STONE);
    door((opening_t){ SIDE_POS_Z, w.z1, -0.32f * b->w, 0.0f, 1.2f, 2.1f }, wood);
    door((opening_t){ SIDE_NEG_Z, w.z0, -0.2f * b->w, 0.0f, 1.3f, 2.1f }, wood);
    const int num = (int)(b->w / 2.6f);
    for (wall_side_t side = SIDE_POS_Z; side <= SIDE_NEG_Z; side += 2) {
        const float at = side == SIDE_POS_Z ? w.z1 : w.z0;
        for (int i = 0; i < num; i++) {
            const float u = mix(w.x0 + 1.4f, w.x1 - 1.4f, step01(i, num));
            // many small openings, because the malt needs fresh air
            window((opening_t){ side, at, u, b->h - 1.35f, 0.45f, 0.6f }, wood, false);
            const bool is_free = side == SIDE_POS_Z ? fabsf(u - 0.10f * b->w) > 2.0f && fabsf(u + 0.32f * b->w) > 1.4f
                                           : fabsf(u + 0.2f * b->w) > 1.5f;
            if ((i & 1) && is_free) {
                window((opening_t){ side, at, u, 1.2f, 0.7f, 0.9f }, wood, true);
            }
        }
    }
    // the hatch for the sacks, with a beam for the rope
    door((opening_t){ SIDE_NEG_X, w.x0, 0.0f, b->h + 0.3f, 1.3f, 1.8f }, wood);
    use(MATERIAL_PLANKS, wood);
    mesh_beam(ctx.m, vec3(w.x0 + 0.5f, b->h + 2.6f, 0.0f), vec3(w.x0 - 1.3f, b->h + 2.6f, 0.0f), 0.2f, 0.24f);
}

static void barrel(vec3_t a, vec3_t b, float r) {
    mesh_t* m = ctx.m;
    const vec3_t p = vm_lerp(a, b, 0.33f), q = vm_lerp(a, b, 0.67f);
    use(MATERIAL_PLANKS, shade(0x7A6448, 0.14f));
    mesh_tube(m, a, p, 0.84f * r, r, 14, false);
    mesh_tube(m, p, q, r, r, 14, false);
    mesh_tube(m, q, b, r, 0.84f * r, 14, true);
    mesh_tube(m, b, a, 0.80f * r, 0.80f * r, 14, true);
    // the hoops were made of hazel rods
    use(MATERIAL_LOGS, 0x4E4436);
    static const float at[4] = { 0.05f, 0.27f, 0.68f, 0.90f };
    for (int i = 0; i < 4; i++) {
        const float s = r * (i == 0 || i == 3 ? 0.90f : 1.0f) + 0.012f;
        mesh_tube(m, vm_lerp(a, b, at[i]), vm_lerp(a, b, at[i] + 0.05f), s, s, 14, false);
    }
}

// one row lies on beams, with some more on top or in front of it
void barrels_mesh(void) {
    const building_t* b = ctx.b;
    const float r = 0.36f, len = 0.95f, hw = 0.5f * b->w, z = -0.5f * b->d + 0.6f;
    const int num = clampi((int)((b->w - 0.4f) / 0.80f), 1, 12);
    use(MATERIAL_LOGS, 0x6A6054);
    for (int k = -1; k <= 1; k += 2) {
        const float zb = z + 0.28f * (float)k;
        mesh_beam(ctx.m, vec3(-hw, ground_at(0, z) + 0.07f, zb), vec3(hw, ground_at(0, z) + 0.07f, zb), 0.14f, 0.16f);
    }
    for (int i = 0; i < num; i++) {
        const float x = ((float)i - 0.5f * (float)(num - 1)) * 0.80f, y = ground_at(x, z) + 0.15f + r;
        barrel(vec3(x, y, z - 0.5f * len), vec3(x + rnd(-0.03f, 0.03f), y, z + 0.5f * len), r);
        if (i > 0 && chance(0.45f)) {
            const float y1 = y + 1.68f * r;
            barrel(vec3(x - 0.40f, y1, z - 0.5f * len), vec3(x - 0.40f, y1, z + 0.5f * len), r);
        }
        if (b->d > 1.9f && chance(0.4f)) {
            const float zf = 0.5f * b->d - 0.45f, y0 = ground_at(x, zf);
            barrel(vec3(x, y0, zf), vec3(x, y0 + len, zf), r);
        }
    }
}

//=== bees =====================================================================
void beehives_mesh(void) {
    const building_t* b = ctx.b;
    mesh_t* m = ctx.m;
    const float hw = 0.5f * b->w, hd = 0.5f * b->d;
    const uint32_t wood = old_wood();
    use(MATERIAL_PLANKS, wood);
    for (int i = 0; i < 4; i++) {
        const float x = (i & 1) ? hw : -hw, z = (i & 2) ? hd : -hd;
        block(x, -0.6f, z, 0.13f, b->h + 0.6f + ((i & 2) ? 0.0f : 0.05f), 0.13f);
    }
    // closed in the back, against the wind
    block(0.0f, 0.1f, -hd, b->w, b->h - 0.1f, 0.05f);
    const roof_t r = {
        .x0 = -hw, .x1 = hw, .z0 = -hd, .z1 = hd, .y = b->h, .rise = 0.55f * b->d, .eave = 0.3f, .verge = 0.25f,
        .thick = 0.07f, .material = MATERIAL_SHINGLES, .tint = 0x78736A,
    };
    roof(&r);
    gables(&r, MATERIAL_PLANKS, wood, 0.0f);
    const int num = (int)(b->w / 0.62f);
    for (int k = 0; k < 2; k++) {
        const float y = 0.35f + 0.85f * (float)k;
        use(MATERIAL_PLANKS, wood);
        block(0.0f, y - 0.06f, 0.0f, b->w, 0.06f, 1.7f * hd);
        for (int i = 0; i < num; i++) {
            if (chance(0.12f)) {
                continue;
            }
            const float x = ((float)i - 0.5f * (float)(num - 1)) * 0.62f, s = rnd(0.9f, 1.05f), q = 0.23f * s;
            use(MATERIAL_THATCH, shade(0x9A8A62, 0.12f));
            // radius and height
            static const float rings[5][2] = {
                { 1.0f, 0.0f }, { 1.05f, 0.2f }, { 0.9f, 0.36f }, { 0.5f, 0.48f }, { 0.0f, 0.52f },
            };
            for (int j = 0; j < 4; j++) {
                mesh_tube(m, vec3(x, y + s * rings[j][1], 0.1f), vec3(x, y + s * rings[j + 1][1], 0.1f),
                    q * rings[j][0], q * rings[j + 1][0], 10, false);
            }
            use(MESH_PLAIN, 0x120E0A);
            block(x, y + 0.03f, 0.1f + q, 0.09f, 0.05f, 0.03f);
        }
    }
}
