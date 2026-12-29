// LLM maintained
#include "procgen/impl/gallows_mesh.h"
#include "procgen/impl/building_parts.h"

// three posts with beams between them
static void gallows(void) {
    const building_t* b = ctx.b;
    mesh_t* m = ctx.m;
    vec3_t foot[GALLOWS_POSTS], top[GALLOWS_POSTS];
    for (int i = 0; i < GALLOWS_POSTS; i++) {
        const vec2_t p = gallows_post(b, i);
        foot[i] = vec3(p.x, ground_at(p.x, p.y), p.y);
        // the beams are level
        top[i] = vec3(p.x, b->h, p.y);
        use(MATERIAL_OAK, shade(0x6A6257, 0.12f));
        mesh_beam(m, vec3(p.x, foot[i].y - 0.5f, p.y), top[i], 0.30f, 0.30f);
    }
    const vec3_t up = vec3(0.0f, 1.0f, 0.0f);
    for (int i = 0; i < GALLOWS_POSTS; i++) {
        const vec3_t a = top[i], c = top[(i + 1) % GALLOWS_POSTS], dir = vm_normalize(vm_sub(c, a));
        use(MATERIAL_OAK, shade(0x6A6257, 0.12f));
        // on top of the posts and a bit longer, each one at another height
        const float y = 0.13f + 0.015f * (float)i;
        mesh_beam(m, mad3(mad3(a, dir, -0.45f), up, y), mad3(mad3(c, dir, 0.45f), up, y), 0.24f, 0.26f);
        if (!ctx.detail) {
            continue;
        }
        // braces
        for (int k = 0; k < 2; k++) {
            const vec3_t p = k == 0 ? a : c, d = vm_mul(dir, k == 0 ? 1.0f : -1.0f);
            mesh_beam(m, mad3(p, up, -0.85f), mad3(p, d, 0.85f), 0.12f, 0.14f);
        }
        // the rest of a rope
        for (int k = 0; k < 2; k++) {
            const vec3_t p = vm_lerp(a, c, k == 0 ? 0.36f : 0.66f);
            const float len = rnd(0.25f, 0.8f);
            use(MESH_PLAIN, 0x4A4234);
            const vec3_t end = vec3(p.x + rnd(-0.04f, 0.04f), p.y - len, p.z);
            mesh_tube(m, mad3(p, up, y + 0.15f), end, 0.016f, 0.016f, 5, true);
        }
    }
    if (!ctx.detail) {
        return;
    }
    // a ladder at the beam in the front
    const vec3_t mid = vm_lerp(top[0], top[1], 0.5f);
    const float x = mid.x - 0.05f, z = mid.z + 1.5f, y0 = ground_at(x, z) - 0.05f, y1 = mid.y + 0.55f;
    use(MATERIAL_PLANKS, 0x6E6453);
    for (int side = -1; side <= 1; side += 2) {
        const float s = 0.21f * (float)side;
        mesh_beam(m, vec3(x + s, y0, z), vec3(x + 0.8f * s, y1, mid.z + 0.12f), 0.06f, 0.08f);
    }
    const int num = (int)((y1 - y0) / 0.33f);
    for (int i = 1; i < num; i++) {
        const float t = (float)i / (float)num, py = mix(y0, y1, t), pz = mix(z, mid.z + 0.12f, t);
        mesh_tube(m, vec3(x - 0.21f, py, pz), vec3(x + 0.21f, py, pz), 0.022f, 0.022f, 5, false);
    }
}

// a wheel of a cart, lying on top of a pole
static void wheel_on_pole(void) {
    mesh_t* m = ctx.m;
    const float r = 0.5f * ctx.b->w, lean = rnd(-0.12f, 0.12f), y = ctx.b->h;
    const int num = ctx.detail ? 20 : 10;
    const vec3_t hub = vec3(lean, y, -lean);
    use(MATERIAL_OAK, shade(0x5E564B, 0.15f));
    mesh_tube(m, vec3(0.0f, ground_at(0.0f, 0.0f) - 0.5f, 0.0f), vec3(hub.x, y + 0.2f, hub.z), 0.13f, 0.08f, 7, true);
    mesh_tube(m, vec3(hub.x, y - 0.14f, hub.z), vec3(hub.x, y + 0.14f, hub.z), 0.17f, 0.15f, 8, true);
    use(MATERIAL_PLANKS, shade(0x62594C, 0.12f));
    vec3_t rim[21];
    for (int i = 0; i <= num; i++) {
        const float a = step_angle(i % num, num);
        // it isn't level any more
        rim[i] = vec3(hub.x + r * cosf(a), y + 0.09f * cosf(a + 1.0f), hub.z + r * sinf(a));
    }
    for (int i = 0; i < num; i++) {
        mesh_beam(m, rim[i], rim[i + 1], 0.09f, 0.11f);
        if (i % 2 == 0) {
            mesh_beam(m, hub, rim[i], 0.05f, 0.05f);
        }
    }
}

// a slab on two blocks, 'l' is the length along x
static void slab(float x, float z, float l, float w, float h) {
    use(MATERIAL_GNEISS, shade(0x86827A, 0.10f));
    const float y = ground_at(x, z);
    for (int side = -1; side <= 1; side += 2) {
        block(x + 0.33f * l * (float)side, y - 0.3f, z, 0.22f, h + 0.2f, 0.75f * w);
    }
    block(x, y + h - 0.1f, z, l, 0.13f, w);
}

// the judge sits behind the table and looks at the gallows, the others at the sides
static void court(void) {
    slab(0.0f, 0.0f, 1.9f, 0.95f, 0.78f);
    slab(0.0f, -1.05f, 2.1f, 0.42f, 0.46f);
    for (int side = -1; side <= 1; side += 2) {
        // these are turned, so without slab()
        const float x = 1.95f * (float)side, y = ground_at(x, 0.35f);
        use(MATERIAL_OAK, shade(0x6E665A, 0.12f));
        block(x, y + 0.36f, 0.35f, 0.36f, 0.12f, 2.3f);
        use(MATERIAL_GNEISS, shade(0x7C786F, 0.12f));
        block(x, y - 0.3f, -0.45f, 0.32f, 0.66f, 0.26f);
        block(x, y - 0.3f, 1.15f, 0.32f, 0.66f, 0.26f);
    }
}

void gallows_mesh(void) {
    switch (ctx.b->style) {
        case STYLE_TIMBER: wheel_on_pole(); break;
        case STYLE_PLAIN: court(); break;
        default: gallows(); break;
    }
}
