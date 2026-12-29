// LLM maintained
// Gravestones for ordinary people only came later. Wood was gone after a few years, just like the graves.
#include "procgen/impl/graveyard_mesh.h"
#include "procgen/impl/building_parts.h"

// low in the middle of a frame of grass, 'h' is the height
static void mound(float hw, float hd, float h, material_t material, uint32_t tint) {
    enum { SEGS = 10, RINGS = 3 };
    static const vec2_t rings[RINGS] = { { 1.0f, -0.06f }, { 0.78f, 0.62f }, { 0.40f, 1.0f } };
    use(material, tint);
    vec3_t prev[RINGS] = { 0 }, first[RINGS] = { 0 };
    const vec3_t top = vec3(0.0f, ground_at(0.0f, 0.0f) + 0.98f * h, 0.0f);
    for (int i = 0; i <= SEGS; i++) {
        const float a = step_angle(i, SEGS), c = cosf(a), s = sinf(a);
        // nearly a rectangle
        const float k = 1.0f / powf(powf(fabsf(c), 4.0f) + powf(fabsf(s), 4.0f), 0.25f);
        vec3_t p[RINGS];
        for (int j = 0; j < RINGS; j++) {
            const float x = hw * rings[j].x * k * c, z = hd * rings[j].x * k * s;
            const float y = rings[j].y < 0.0f ? rings[j].y : rings[j].y * h * rnd(0.85f, 1.15f);
            p[j] = i < SEGS ? vec3(x, ground_at(x, z) + y, z) : first[j];
            first[j] = i == 0 ? p[j] : first[j];
        }
        for (int j = 0; j < RINGS && i > 0; j++) {
            if (j + 1 < RINGS) {
                mesh_quad(ctx.m, p[j], prev[j], prev[j + 1], p[j + 1]);
            } else {
                mesh_tri(ctx.m, p[j], prev[j], top);
            }
        }
        for (int j = 0; j < RINGS; j++) {
            prev[j] = p[j];
        }
    }
}

// 'foot' is on the ground, it stands across the grave
static void wooden_cross(vec3_t foot, float h, float size, uint32_t tint) {
    const vec3_t top = vec3(foot.x + rnd(-0.07f, 0.05f) * h, foot.y + h, foot.z + rnd(-0.08f, 0.08f) * h);
    const float y = rnd(0.66f, 0.74f), arm = rnd(0.24f, 0.31f) * h, slant = rnd(-0.03f, 0.03f) * h;
    const vec3_t mid = vm_lerp(foot, top, y);
    use(MATERIAL_PLANKS, tint);
    mesh_beam(ctx.m, vec3(foot.x, foot.y - 0.2f, foot.z), top, size, size);
    mesh_beam(ctx.m, vec3(mid.x + 0.1f * size, mid.y - slant, mid.z - arm),
        vec3(mid.x + 0.1f * size, mid.y + slant, mid.z + arm), 0.8f * size, 0.9f * size);
}

void grave_mesh(void) {
    const building_t* b = ctx.b;
    const bool fresh = b->style == STYLE_ROUGH;
    const float hw = 0.5f * b->w, hd = 0.5f * b->d, h = fresh ? rnd(0.30f, 0.38f) : rnd(0.10f, 0.22f);
    mound(hw, hd, h, fresh ? MATERIAL_SOIL : MATERIAL_GRASS, shade(fresh ? 0x7A6A58 : 0x86867A, 0.12f));
    const float x = -hw + 0.06f, y = ground_at(x, 0.0f);
    const vec3_t foot = vec3(x, y, rnd(-0.06f, 0.06f));
    const uint32_t wood = fresh ? 0x8A7050 : old_wood();
    if (b->style == STYLE_TIMBER || fresh) {
        wooden_cross(foot, b->h, 0.07f, wood);
    } else if (b->style == STYLE_PLAIN) {
        const bool board = chance(0.5f);
        const float top = b->h * (board ? 0.85f : 0.65f), lean = rnd(-0.08f, 0.08f);
        use(board ? MATERIAL_PLANKS : MATERIAL_OAK, board ? wood : 0x6E6A60);
        const vec3_t from = vec3(foot.x, foot.y - 0.2f, foot.z), to = vec3(foot.x + lean, foot.y + top, foot.z + lean);
        if (board) {
            mesh_beam(ctx.m, from, to, 0.05f, 0.26f);
        } else {
            mesh_tube(ctx.m, from, to, 0.05f, 0.04f, 6, true);
        }
    }
    if (chance(0.10f)) {
        // field stones as a border
        for (int i = 0; i < 9; i++) {
            const float a = step_angle(i, 9) + rnd(-0.1f, 0.1f), r = rnd(0.07f, 0.12f);
            const float px = 1.02f * hw * cosf(a), pz = 1.05f * hd * sinf(a), py = ground_at(px, pz);
            use(MATERIAL_GNEISS, shade(0x767268, 0.2f));
            mesh_tube(ctx.m, vec3(px, py - 0.08f, pz), vec3(px, py + 0.10f, pz), 1.2f * r, 0.7f * r, 6, true);
        }
    }
}

void churchyard_cross_mesh(void) {
    const float h = ctx.b->h, y = ground_at(0.0f, 0.0f), size = 0.20f;
    use(MATERIAL_GNEISS, 0x8A857A);
    block(0.0f, y - 0.4f, 0.0f, 1.15f, 0.62f, 1.15f);
    block(0.0f, y + 0.22f, 0.0f, 0.75f, 0.20f, 0.75f);
    use(MATERIAL_PLANKS, 0x6A5C4C);
    // visible from the west, like the altar in the church
    mesh_beam(ctx.m, vec3(0, y + 0.3f, 0), vec3(0, y + h, 0), size, size);
    mesh_beam(ctx.m, vec3(0, y + 0.72f * h, -0.24f * h), vec3(0, y + 0.72f * h, 0.24f * h), 0.95f * size, 0.95f * size);
    // a small roof against the rain
    use(MATERIAL_SHINGLES, 0x6E6860);
    const vec3_t ridge = vec3(0, y + h + 0.22f, 0);
    for (int side = -1; side <= 1; side += 2) {
        const float s = (float)side;
        mesh_beam(ctx.m, ridge, vec3(0, y + 0.76f * h + 0.15f, s * 0.31f * h), 0.32f, 0.04f);
    }
}

void charnel_mesh(void) {
    const building_t* b = ctx.b;
    const float hw = 0.5f * b->w, hd = 0.5f * b->d, rise = 0.95f * b->d;
    const uint32_t wall = shade(0x928C7E, 0.06f);
    // a dark opening in the front, the bones aren't visible
    const float x0 = -0.62f, x1 = 1.12f, y0 = 0.75f, y1 = 1.70f, in = hd - 0.62f;
    const roof_t r = {
        .x0 = -hw, .x1 = hw, .z0 = -hd, .z1 = hd, .y = b->h, .rise = rise, .eave = 0.28f, .verge = 0.12f,
        .thick = 0.08f, .material = MATERIAL_SHINGLES, .tint = shade(0x6E6860, 0.12f),
    };
    roof(&r);
    gables(&r, MATERIAL_PLASTER, wall, 0.0f);
    use(MATERIAL_PLASTER, wall);
    if (!ctx.detail) {
        walls((box_t){ -hw, hw, -1.0f, b->h, -hd, hd });
        return;
    }
    mesh_t* m = ctx.m;
    const float bottom = -1.0f, top = b->h;
    mesh_wall(m, vec3(hw, bottom, hd), vec3(hw, bottom, -hd), vec3(hw, top, -hd), vec3(hw, top, hd), 0.6f);
    mesh_wall(m, vec3(-hw, bottom, -hd), vec3(-hw, bottom, hd), vec3(-hw, top, hd), vec3(-hw, top, -hd), 0.6f);
    mesh_wall(m, vec3(hw, bottom, -hd), vec3(-hw, bottom, -hd), vec3(-hw, top, -hd), vec3(hw, top, -hd), 0.6f);
    mesh_quad(m, vec3(-hw, bottom, hd), vec3(x0, bottom, hd), vec3(x0, top, hd), vec3(-hw, top, hd));
    mesh_quad(m, vec3(x1, bottom, hd), vec3(hw, bottom, hd), vec3(hw, top, hd), vec3(x1, top, hd));
    mesh_quad(m, vec3(x0, bottom, hd), vec3(x1, bottom, hd), vec3(x1, y0, hd), vec3(x0, y0, hd));
    mesh_quad(m, vec3(x0, y1, hd), vec3(x1, y1, hd), vec3(x1, top, hd), vec3(x0, top, hd));
    // the inside of the opening
    use(MATERIAL_PLASTER, 0x4A463E);
    mesh_quad(m, vec3(x0, y0, hd), vec3(x1, y0, hd), vec3(x1, y0, in), vec3(x0, y0, in));
    mesh_quad(m, vec3(x0, y0, hd), vec3(x0, y0, in), vec3(x0, y1, in), vec3(x0, y1, hd));
    mesh_quad(m, vec3(x1, y0, in), vec3(x1, y0, hd), vec3(x1, y1, hd), vec3(x1, y1, in));
    mesh_quad(m, vec3(x0, y1, in), vec3(x1, y1, in), vec3(x1, y1, hd), vec3(x0, y1, hd));
    use(MESH_PLAIN, 0x0C0B0A);
    mesh_quad(m, vec3(x0, y0, in), vec3(x1, y0, in), vec3(x1, y1, in), vec3(x0, y1, in));
    // a lattice, against dogs
    use(MATERIAL_PLANKS, 0x4E4438);
    for (int i = 1; i < 6; i++) {
        const float x = mix(x0, x1, (float)i / 6.0f);
        mesh_beam(m, vec3(x, y0, hd - 0.10f), vec3(x, y1, hd - 0.10f), 0.035f, 0.035f);
    }
    mesh_beam(m, vec3(x0, 0.5f * (y0 + y1) + 0.12f, hd - 0.10f), vec3(x1, 0.5f * (y0 + y1) + 0.12f, hd - 0.10f), 0.04f,
        0.03f);
    quoins((box_t){ -hw, hw, 0.0f, b->h, -hd, hd });
    door((opening_t){ SIDE_POS_Z, hd, -1.35f, 0.0f, 0.85f, 1.75f }, 0x5E4C3C);
}
