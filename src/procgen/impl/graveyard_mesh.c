// LLM maintained
// Gravestones for ordinary people only came later. Wood was gone after a few years, just like the graves.
#include "procgen/impl/graveyard_mesh.h"
#include "procgen/impl/building_parts.h"

// parallel to the ground
static void mound(float hw, float hd, float h, bool is_new) {
    const vec3_t along = vec3(2.0f * hw, ground_at(hw, 0.0f) - ground_at(-hw, 0.0f), 0.0f);
    const vec3_t across = vec3(0.0f, ground_at(0.0f, hd) - ground_at(0.0f, -hd), 2.0f * hd);
    const mat44_t frame = frame_yz44(vm_cross(across, along), across, vec3(0.0f, ground_at(0.0f, 0.0f), 0.0f));
    add_detail(is_new ? DETAIL_NEW_GRAVE : DETAIL_GRAVE, frame, vec3(hw, h, hd), shade(0x808080, 0.12f));
}

void grave_mesh(void) {
    const building_t* b = ctx.b;
    const bool is_new = b->style == STYLE_ROUGH;
    const float hw = 0.5f * b->w, hd = 0.5f * b->d;
    mound(hw, hd, is_new ? rnd(0.30f, 0.38f) : rnd(0.10f, 0.22f), is_new);
    // what stands on it is across the grave
    const float x = -hw + 0.06f;
    const vec3_t foot = vec3(x, ground_at(x, 0.0f), rnd(-0.06f, 0.06f));
    const uint32_t wood = is_new ? 0x8A7050 : old_wood();
    if (b->style == STYLE_TIMBER || is_new) {
        const vec3_t up = vec3(rnd(-0.07f, 0.05f), 1.0f, rnd(-0.08f, 0.08f));
        add_detail(DETAIL_CROSS, frame_yz44(up, vec3(0, 0, 1), foot), vec3(1, b->h, b->h * rnd(0.88f, 1.12f)), wood);
    } else if (b->style == STYLE_PLAIN) {
        const bool board = chance(0.5f);
        const float top = b->h * (board ? 0.85f : 0.65f), lean = rnd(-0.08f, 0.08f);
        const vec3_t bottom = vec3(foot.x, foot.y - 0.2f, foot.z), up = vec3(lean, top + 0.2f, lean);
        if (board) {
            add_detail(DETAIL_PALE, frame_yz44(up, vec3(1, 0, 0), bottom), vec3(2.4f, vm_length(up), 1.7f), wood);
        } else {
            use(MATERIAL_OAK, 0x6E6A60);
            mesh_tube(ctx.m, bottom, vm_add(bottom, up), 0.05f, 0.04f, 6, true);
        }
    }
    if (chance(0.10f)) {
        // field stones as a border
        for (int i = 0; i < 9; i++) {
            const float a = step_angle(i, 9) + rnd(-0.1f, 0.1f), size = rnd(0.12f, 0.20f);
            const float px = 1.02f * hw * cosf(a), pz = 1.05f * hd * sinf(a);
            const detail_type_t type = DETAIL_STONE + (detail_type_t)rng_int(&ctx.rng, DETAIL_NUM_STONES);
            const mat44_t frame = frame_yz44(vec3(0, 1, 0), vec3(cosf(a), 0, sinf(a)), vec3(px, ground_at(px, pz), pz));
            add_detail(type, frame, vec3(size, 0.16f, size), shade(0x767268, 0.2f));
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
