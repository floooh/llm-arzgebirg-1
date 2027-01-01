// LLM maintained
#include <assert.h>
#include "procgen/impl/building_parts.h"
#include "procgen/impl/detail_list.h"

#define WINDOW_COLOR (0x3A3A34)
#define PLANK (0.22727f)        // width of one in the texture
#define ROOF_SLICES (4)

parts_ctx_t ctx;

float rnd(float lo, float hi) {
    return rng_range(&ctx.rng, lo, hi);
}

bool chance(float p) {
    return rng_float(&ctx.rng) < p;
}

// Before and after random numbers for details: the simple mesh doesn't have them, but the rest must be the same.
void swap_rng(void) {
    const rng_t tmp = ctx.rng;
    ctx.rng = ctx.detail_rng;
    ctx.detail_rng = tmp;
}

void begin_flat(void) {
    assert(ctx.m == ctx.solid);
    ctx.m = ctx.flat;
    ctx.m->transform = ctx.solid->transform;
}

void end_flat(void) {
    assert(ctx.m == ctx.flat);
    ctx.m = ctx.solid;
}

void use(int material, uint32_t tint) {
    ctx.m->material = (uint8_t)material;
    ctx.m->tint = tint;
}

// a bit brighter or darker, each building is different
uint32_t shade(uint32_t tint, float range) {
    const float k = 1.0f + rnd(-range, range), warm = rnd(-0.5f, 0.5f) * range;
    const int r = clampi((int)((float)((tint >> 16) & 255) * (k + warm)), 0, 255);
    const int g = clampi((int)((float)((tint >> 8) & 255) * k), 0, 255);
    const int b = clampi((int)((float)(tint & 255) * (k - warm)), 0, 255);
    return (uint32_t)(r << 16 | g << 8 | b);
}

detail_t* add_detail(detail_type_t type, mat44_t frame, vec3_t scale, uint32_t tint) {
    return detail_list_add(ctx.details, ctx.m, type, frame, scale, tint, rnd(0.0f, 1.0f));
}

//=== walls ====================================================================
// four walls without top and bottom
void walls(box_t b) {
    mesh_t* m = ctx.m;
    const float ao = WALL_AO;
    mesh_wall(m, vec3(b.x0, b.y0, b.z1), vec3(b.x1, b.y0, b.z1), vec3(b.x1, b.y1, b.z1), vec3(b.x0, b.y1, b.z1), ao);
    mesh_wall(m, vec3(b.x1, b.y0, b.z0), vec3(b.x0, b.y0, b.z0), vec3(b.x0, b.y1, b.z0), vec3(b.x1, b.y1, b.z0), ao);
    mesh_wall(m, vec3(b.x1, b.y0, b.z1), vec3(b.x1, b.y0, b.z0), vec3(b.x1, b.y1, b.z0), vec3(b.x1, b.y1, b.z1), ao);
    mesh_wall(m, vec3(b.x0, b.y0, b.z0), vec3(b.x0, b.y0, b.z1), vec3(b.x0, b.y1, b.z1), vec3(b.x0, b.y1, b.z0), ao);
}

void block(float x, float y, float z, float w, float h, float d) {
    mesh_box(ctx.m, vec3(x, y + 0.5f * h, z), vec3(w, h, d));
}

void quoins(box_t b) {
    if (!ctx.detail) {
        return;
    }
    begin_flat();
    swap_rng();
    for (int i = 0; i < 4; i++) {
        const float sx = (i & 1) ? 1.0f : -1.0f, sz = (i & 2) ? 1.0f : -1.0f;
        const float x = (i & 1) ? b.x1 : b.x0, z = (i & 2) ? b.z1 : b.z0;
        bool turned = chance(0.5f);
        for (float y = b.y0; y < b.y1 - 0.2f; turned = !turned) {
            // the long side is at one wall, and at the other one in the next row
            const float h = fminf(rnd(0.26f, 0.42f), b.y1 - y), l0 = rnd(0.55f, 0.80f), l1 = rnd(0.28f, 0.40f);
            const float w = turned ? l0 : l1, d = turned ? l1 : l0, out = 0.03f;
            use(MATERIAL_GNEISS, shade(0x8E8A82, 0.14f));
            block(x + sx * (out - 0.5f * w), y, z + sz * (out - 0.5f * d), w, h - 0.015f, d);
            y += h;
        }
    }
    swap_rng();
    end_flat();
}

// goes into the ground, because the terrain isn't flat everywhere
void plinth(box_t b, float height) {
    use(MATERIAL_DRYSTONE, 0x7A7874);
    walls((box_t){ b.x0 - 0.08f, b.x1 + 0.08f, -2.5f, height, b.z0 - 0.08f, b.z1 + 0.08f });
}

uint32_t old_wood(void) {
    return shade(0x746A5E, 0.18f);
}

//=== roofs ====================================================================
#define MAX_POINTS (10)
typedef struct { vec3_t p[MAX_POINTS]; int num; } polygon_t;

// what is on the right side of x, or on the left side with flip = -1
static polygon_t clip(const polygon_t* in, float x, float flip) {
    polygon_t out = { .num = 0 };
    for (int i = 0; i < in->num; i++) {
        const vec3_t a = in->p[i], b = in->p[(i + 1) % in->num];
        const float da = flip * (a.x - x), db = flip * (b.x - x);
        if (da >= 0.0f) {
            out.p[out.num++] = a;
        }
        if (da * db < 0.0f) {
            out.p[out.num++] = vm_lerp(a, b, da / (da - db));
        }
    }
    return out;
}

typedef struct {
    float zc, half, slope, t;
    float ze, ye, top;          // eaves and ridge, without the thickness
    float yh[2], zh[2];         // where the hips start
    float rx[2], x[2];          // ends of the ridge and of the eaves
} roof_shape_t;

static roof_shape_t roof_shape(const roof_t* r) {
    roof_shape_t s = { .zc = 0.5f * (r->z0 + r->z1), .half = 0.5f * (r->z1 - r->z0), .top = r->y + r->rise };
    s.slope = r->rise / s.half;
    s.t = r->thick * sqrtf(1.0f + s.slope * s.slope);
    s.ze = s.half + r->eave;
    s.ye = r->y - r->eave * s.slope;
    for (int i = 0; i < 2; i++) {
        const float hip = i == 0 ? r->hip0 : r->hip1, flip = i == 0 ? 1.0f : -1.0f;
        s.yh[i] = mix(s.top, s.ye, hip);
        s.zh[i] = s.ze * hip;
        s.x[i] = i == 0 ? r->x0 - r->verge : r->x1 + r->verge;
        s.rx[i] = s.x[i] + flip * 0.72f * (s.top - s.yh[i]);
    }
    if (s.rx[0] > s.rx[1]) {
        s.rx[0] = s.rx[1] = 0.5f * (s.rx[0] + s.rx[1]);
    }
    return s;
}

float roof_height(const roof_t* r, float z) {
    const roof_shape_t s = roof_shape(r);
    return s.top + s.t - s.slope * fabsf(z - s.zc);
}

// an old ridge isn't straight anymore
static vec3_t sag(const roof_t* r, const roof_shape_t* s, vec3_t p) {
    const float t = sat((p.x - s->x[0]) / (s->x[1] - s->x[0])), h = sat((p.y - s->ye - s->t) / (s->top - s->ye));
    return vec3(p.x, p.y - r->sag * 4.0f * t * (1.0f - t) * h, p.z);
}

// 'first' is the lower left corner of the texture, 'dir' the direction of the rows
static void roof_part(
    const roof_t* r, const roof_shape_t* s, const polygon_t* p, vec3_t first, vec3_t dir, bool lower
) {
    if (p->num < 3) {
        return;
    }
    vec3_t q[MAX_POINTS];
    for (int i = 0; i < p->num; i++) {
        q[i] = sag(r, s, p->p[i]);
    }
    const vec3_t n0 = vm_normalize(vm_cross(vm_sub(p->p[1], p->p[0]), vm_sub(p->p[2], p->p[0])));
    vec3_t n = vm_normalize(vm_cross(vm_sub(q[1], q[0]), vm_sub(q[2], q[0])));
    const vec3_t up = vm_normalize(vm_cross(n0, dir));
    n = lower ? vm_mul(n, -1.0f) : n;
    int idx[MAX_POINTS];
    for (int i = 0; i < p->num; i++) {
        const vec3_t d = vm_sub(p->p[i], first);
        const vec3_t pos = lower ? vec3(q[i].x, q[i].y - s->t, q[i].z) : q[i];
        idx[i] = mesh_vertex(ctx.m, &(mesh_vertex_t){
            .pos = pos, .normal = n, .uv = vec2(vm_dot(d, dir), vm_dot(d, up)), .ao = d.y < 0.01f ? 0.85f : 1.0f,
        });
    }
    for (int i = 1; i < p->num - 1; i++) {
        mesh_triangle(ctx.m, idx[0], lower ? idx[i + 1] : idx[i], lower ? idx[i] : idx[i + 1]);
    }
}

static void ridge(const roof_t* r, const roof_shape_t* s) {
    const bool thatch = r->material == MATERIAL_THATCH;
    const float y = s->top + s->t - (thatch ? 0.10f : 0.0f);
    use(thatch ? MATERIAL_THATCH : MATERIAL_PLANKS, thatch ? 0x5E5C44 : 0x5A5148);
    for (int i = 0; i < ROOF_SLICES; i++) {
        const vec3_t a = sag(r, s, vec3(mix(s->rx[0], s->rx[1], (float)i / ROOF_SLICES), y, s->zc));
        const vec3_t b = sag(r, s, vec3(mix(s->rx[0], s->rx[1], (float)(i + 1) / ROOF_SLICES), y, s->zc));
        if (thatch) {
            mesh_tube(ctx.m, a, b, 0.24f, 0.24f, 6, false);
        } else {
            mesh_beam(ctx.m, a, b, 0.24f, 0.07f);
        }
    }
    if (thatch) {
        // crossed sticks hold the turf on the ridge
        use(MATERIAL_SPRUCE, 0x6E6A60);
        for (float x = s->rx[0] + 0.3f; x < s->rx[1]; x += 1.1f) {
            const vec3_t p = sag(r, s, vec3(x, y, s->zc));
            for (int k = -1; k <= 1; k += 2) {
                const float dir = (float)k;
                mesh_tube(
                    ctx.m, vec3(x, p.y - 0.38f, p.z + 0.52f * dir), vec3(x + 0.05f, p.y + 0.52f, p.z - 0.20f * dir),
                    0.035f, 0.03f, 4, true
                );
            }
        }
    }
}

void roof(const roof_t* r) {
    mesh_t* m = ctx.m;
    const roof_shape_t s = roof_shape(r);
    for (int side = -1; side <= 1; side += 2) {
        const float f = (float)side;
        // from the left to the right for somebody in front of it
        const int a = side > 0 ? 0 : 1, b = 1 - a;
        polygon_t p = { .num = 0 };
        p.p[p.num++] = vec3(s.x[a], s.ye + s.t, s.zc + f * s.ze);
        p.p[p.num++] = vec3(s.x[b], s.ye + s.t, s.zc + f * s.ze);
        const float hip_a = a == 0 ? r->hip0 : r->hip1, hip_b = a == 0 ? r->hip1 : r->hip0;
        if (hip_b < 1.0f && hip_b > 0.0f) {
            p.p[p.num++] = vec3(s.x[b], s.yh[b] + s.t, s.zc + f * s.zh[b]);
        }
        p.p[p.num++] = vec3(s.rx[b], s.top + s.t, s.zc);
        p.p[p.num++] = vec3(s.rx[a], s.top + s.t, s.zc);
        if (hip_a < 1.0f && hip_a > 0.0f) {
            p.p[p.num++] = vec3(s.x[a], s.yh[a] + s.t, s.zc + f * s.zh[a]);
        }
        const vec3_t first = p.p[0], dir = vec3(f, 0, 0);
        const int slices = r->sag > 0.0f ? ROOF_SLICES : 1;
        for (int i = 0; i < slices; i++) {
            polygon_t q = p;
            if (i > 0) {
                q = clip(&q, mix(s.rx[0], s.rx[1], (float)i / (float)slices), 1.0f);
            }
            if (i < slices - 1) {
                q = clip(&q, mix(s.rx[0], s.rx[1], (float)(i + 1) / (float)slices), -1.0f);
            }
            use(r->material, r->tint);
            roof_part(r, &s, &q, first, dir, false);
            if (ctx.detail) {
                use(MATERIAL_PLANKS, 0x4A4238);
                roof_part(r, &s, &q, first, dir, true);
            }
        }
        if (!ctx.detail) {
            continue;
        }
        // the edges
        use(r->material, r->tint);
        const vec3_t d = vec3(0, -s.t, 0), e0 = p.p[0], e1 = p.p[1];
        mesh_quad(m, vm_add(e0, d), vm_add(e1, d), e1, e0);
        for (int i = 0; i < 2; i++) {
            const float hip = i == 0 ? r->hip0 : r->hip1;
            if (hip >= 1.0f) {
                continue;
            }
            const vec3_t e = vec3(s.x[i], s.ye + s.t, s.zc + f * s.ze);
            const vec3_t h = vec3(s.x[i], s.yh[i] + s.t, s.zc + f * s.zh[i]);
            if (r->material == MATERIAL_THATCH || r->verge < 0.05f) {
                const vec3_t e2 = vm_add(e, d), h2 = vm_add(h, d);
                use(r->material, r->tint);
                if ((i == 0) == (side > 0)) {
                    mesh_quad(m, h2, e2, e, h);
                } else {
                    mesh_quad(m, e2, h2, h, e);
                }
            } else {
                // a board against the wind
                use(MATERIAL_PLANKS, 0x5E564C);
                const vec3_t down = vec3(0, -0.10f, 0);
                mesh_beam(m, vm_add(e, down), vm_add(h, down), 0.05f, 0.24f);
            }
        }
    }
    use(r->material, r->tint);
    for (int i = 0; i < 2; i++) {
        const float hip = i == 0 ? r->hip0 : r->hip1, f = i == 0 ? 1.0f : -1.0f;
        if (hip > 0.0f) {
            polygon_t p = { .num = 3 };
            p.p[0] = vec3(s.x[i], s.yh[i] + s.t, s.zc - f * s.zh[i]);
            p.p[1] = vec3(s.x[i], s.yh[i] + s.t, s.zc + f * s.zh[i]);
            p.p[2] = vec3(s.rx[i], s.top + s.t, s.zc);
            roof_part(r, &s, &p, p.p[0], vec3(0, 0, f), false);
            if (ctx.detail) {
                const vec3_t d = vec3(0, -s.t, 0);
                mesh_quad(m, vm_add(p.p[0], d), vm_add(p.p[1], d), p.p[1], p.p[0]);
                use(MATERIAL_PLANKS, 0x4A4238);
                roof_part(r, &s, &p, p.p[0], vec3(0, 0, f), true);
                use(r->material, r->tint);
            }
        }
    }
    if (ctx.detail) {
        ridge(r, &s);
    }
}

static void gable_quads(const roof_t* r, float ext, bool inside) {
    const float zc = 0.5f * (r->z0 + r->z1), half = 0.5f * (r->z1 - r->z0);
    for (int i = 0; i < 2; i++) {
        // the eaves are lower than the wall
        const float hip = i == 0 ? r->hip0 : r->hip1, f = i == 0 ? 1.0f : -1.0f;
        const float k = sat(1.0f - hip * (1.0f + r->eave / half)), y1 = r->y + r->rise * k, z = half * (1.0f - k);
        const float x = i == 0 ? r->x0 - ext : r->x1 + ext;
        if (k > 0.0f) {
            const float g = inside ? -f : f;
            mesh_quad(
                ctx.m, vec3(x, r->y, zc - g * half), vec3(x, r->y, zc + g * half), vec3(x, y1, zc + g * z),
                vec3(x, y1, zc - g * z)
            );
        }
    }
}

void gables(const roof_t* r, material_t material, uint32_t tint, float ext) {
    use(material, tint);
    gable_quads(r, ext, false);
}

void gables_inside(const roof_t* r, material_t material, uint32_t tint) {
    use(material, tint);
    gable_quads(r, -0.04f, true);
}

void smoke_hole(const roof_t* r, float x, wall_side_t side, float t, float w) {
    mesh_t* m = ctx.m;
    const roof_shape_t s = roof_shape(r);
    const float f = side == SIDE_POS_Z ? 1.0f : -1.0f, h = 0.55f, flat_slope = 0.32f;
    const float z = s.zc + f * s.ze * (1.0f - t), y = s.ye + s.t + (s.top - s.ye) * t - 0.06f;
    // the flat roof ends where it meets the steep one
    const float back = h / (s.slope - flat_slope), over = 0.22f, hw = 0.5f * w;
    const float zb = z - f * back, yb = y + h + flat_slope * back, zf = z + f * over, yf = y + h - flat_slope * over;
    const float a = x - f * hw, b = x + f * hw;
    use(MESH_PLAIN, 0x14110E);
    mesh_quad(m, vec3(a, y, z), vec3(b, y, z), vec3(b, y + h, z), vec3(a, y + h, z));
    use(MATERIAL_PLANKS, 0x5E564C);
    mesh_tri(m, vec3(a, y, z), vec3(a, y + h, z), vec3(a, yb, zb));
    mesh_tri(m, vec3(b, y + h, z), vec3(b, y, z), vec3(b, yb, zb));
    mesh_beam(m, vec3(a, y - 0.1f, z), vec3(a, y + h, z), 0.09f, 0.09f);
    mesh_beam(m, vec3(b, y - 0.1f, z), vec3(b, y + h, z), 0.09f, 0.09f);
    const float c = x - f * (hw + 0.16f), d = x + f * (hw + 0.16f), th = 0.07f;
    use(r->material, r->tint);
    mesh_quad(m, vec3(c, yf + th, zf), vec3(d, yf + th, zf), vec3(d, yb + th, zb), vec3(c, yb + th, zb));
    use(MATERIAL_PLANKS, 0x4A4238);
    mesh_quad(m, vec3(c, yf - 0.02f, zf), vec3(d, yf - 0.02f, zf), vec3(d, yf + th, zf), vec3(c, yf + th, zf));
    mesh_quad(m, vec3(d, yf, zf), vec3(c, yf, zf), vec3(c, yb, zb), vec3(d, yb, zb));
}

// four sided, the ridge is a point
void pyramid(float x, float z, float w, float d, float y, float rise, float over, material_t material, uint32_t tint) {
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

//=== openings =================================================================
vec3_t on_wall(const opening_t* o, float u, float y, float out) {
    switch (o->side) {
        case SIDE_POS_Z: return vec3(u, y, o->wall + out);
        case SIDE_POS_X: return vec3(o->wall + out, y, -u);
        case SIDE_NEG_Z: return vec3(-u, y, o->wall - out);
        default: return vec3(o->wall - out, y, u);
    }
}

void panel(const opening_t* o, float out) {
    const float a = o->u - 0.5f * o->w, b = o->u + 0.5f * o->w;
    mesh_quad(
        ctx.m, on_wall(o, a, o->y, out), on_wall(o, b, o->y, out), on_wall(o, b, o->y + o->h, out),
        on_wall(o, a, o->y + o->h, out)
    );
}

// a frame of beams around an opening
void frame(const opening_t* o, float size, material_t material, uint32_t tint) {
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

void window(opening_t o, uint32_t tint, bool is_lit) {
    if (!ctx.detail) {
        return;
    }
    begin_flat();
    use(is_lit ? MESH_WINDOW : MESH_PLAIN, is_lit ? WINDOW_COLOR : 0x16130F);
    panel(&o, WINDOW_OFFSET);
    frame(&o, 0.08f, MATERIAL_PLANKS, tint);
    if (o.w > 0.58f) {
        const float out = WINDOW_OFFSET + 0.02f;
        mesh_beam(ctx.m, on_wall(&o, o.u, o.y, out), on_wall(&o, o.u, o.y + o.h, out), 0.05f, 0.05f);
        if (o.h > 0.75f) {
            const float y = o.y + 0.62f * o.h;
            const float hw = 0.5f * o.w;
            mesh_beam(ctx.m, on_wall(&o, o.u - hw, y, out), on_wall(&o, o.u + hw, y, out), 0.05f, 0.05f);
        }
    }
    // a board to close it slides in front of the wall or of the window
    swap_rng();
    if (o.w < 0.62f && chance(0.35f)) {
        opening_t s = o;
        s.w = 0.55f * o.w;
        s.u += chance(0.5f) ? 0.22f * o.w : -0.22f * o.w;
        use(MATERIAL_PLANKS, tint);
        panel(&s, WINDOW_OFFSET + 0.012f);
    }
    swap_rng();
    end_flat();
}

void door(opening_t o, uint32_t tint) {
    if (!ctx.detail) {
        return;
    }
    begin_flat();
    swap_rng();
    use(MATERIAL_PLANKS, shade(0x6E5E4C, 0.15f));
    swap_rng();
    panel(&o, WINDOW_OFFSET);
    frame(&o, 0.16f, MATERIAL_PLANKS, tint);
    // hinges
    use(MESH_PLAIN, 0x1E1C1A);
    for (int i = 0; i < 2; i++) {
        const float y = o.y + (0.2f + 0.55f * (float)i) * o.h;
        panel(&(opening_t){ o.side, o.wall, o.u - 0.12f * o.w, y, 0.72f * o.w, 0.05f }, WINDOW_OFFSET + 0.012f);
    }
    end_flat();
}

void arch_door(opening_t o, uint32_t stone) {
    if (!ctx.detail) {
        return;
    }
    begin_flat();
    enum { SEGS = 8 };
    const float spring = o.y + o.h - 0.5f * o.w;
    for (int pass = 0; pass < 2; pass++) {
        const float g = pass == 0 ? 0.20f : 0.0f, r = 0.5f * o.w + g, out = (float)(pass + 1) * WINDOW_OFFSET;
        use(pass == 0 ? MATERIAL_PLASTER : MATERIAL_PLANKS, pass == 0 ? stone : 0x5E4C3C);
        panel(&(opening_t){ o.side, o.wall, o.u, o.y, 2.0f * r, spring - o.y }, out);
        const vec3_t center = on_wall(&o, o.u, spring, out);
        for (int i = 0; i < SEGS; i++) {
            const float a0 = VECMATH_PI * (float)i / SEGS, a1 = VECMATH_PI * (float)(i + 1) / SEGS;
            // the texture starts at the center, so that the boards are vertical
            const vec2_t d0 = vec2(r * cosf(a0), r * sinf(a0)), d1 = vec2(r * cosf(a1), r * sinf(a1));
            const vec3_t p0 = on_wall(&o, o.u + d0.x, spring + d0.y, out);
            const vec3_t p1 = on_wall(&o, o.u + d1.x, spring + d1.y, out);
            mesh_quad_uv(ctx.m, (vec3_t[4]){ center, p0, p1, center }, (vec2_t[4]){
                { r, 0 }, { r + d0.x, d0.y }, { r + d1.x, d1.y }, { r, 0 },
            });
        }
    }
    end_flat();
}

void gate_door(opening_t o, uint32_t tint, bool is_open) {
    if (!ctx.detail) {
        return;
    }
    // open doors stand out from the wall
    if (!is_open) {
        begin_flat();
    }
    const float half = 0.5f * o.w;
    if (is_open) {
        use(MESH_PLAIN, 0x0E0C0A);
        panel(&o, WINDOW_OFFSET);
    }
    for (int k = -1; k <= 1; k += 2) {
        const float s = (float)k;
        use(MATERIAL_PLANKS, tint);
        if (!is_open) {
            panel(&(opening_t){ o.side, o.wall, o.u + s * 0.25f * o.w, o.y, half - 0.03f, o.h }, WINDOW_OFFSET);
            continue;
        }
        const float hinge = o.u + s * half, end = hinge + s * 0.35f * half, reach = 0.92f * half;
        const vec3_t a = on_wall(&o, hinge, o.y, 0.06f), b = on_wall(&o, end, o.y, reach);
        const vec3_t c = on_wall(&o, end, o.y + o.h, reach), d = on_wall(&o, hinge, o.y + o.h, 0.06f);
        mesh_quad(ctx.m, a, b, c, d);
        mesh_quad(ctx.m, b, a, d, c);
    }
    frame(&o, 0.18f, MATERIAL_PLANKS, tint);
    if (!is_open) {
        end_flat();
    }
}

void timber(const opening_t* o, float u0, float y0, float u1, float y1, float size, float out) {
    const vec2_t d = vec2(u1 - u0, y1 - y0);
    const float len = vm_length(d), px = -0.5f * size * d.y / len, py = 0.5f * size * d.x / len;
    vec3_t p[4], q[4];
    for (int i = 0; i < 4; i++) {
        const bool end = i == 1 || i == 2;
        const float s = i < 2 ? -1.0f : 1.0f, u = (end ? u1 : u0) + s * px, y = (end ? y1 : y0) + s * py;
        p[i] = on_wall(o, u, y, out);
        q[i] = on_wall(o, u, y, 0.0f);
    }
    // always inside of one board of the texture
    const float a = PLANK * (float)rng_int(&ctx.detail_rng, 11) + 0.02f, b = a + 0.18f;
    const float v = rng_float(&ctx.detail_rng) * 2.5f;
    mesh_quad_uv(ctx.m, p, (vec2_t[4]){ { a, v }, { a, v + len }, { b, v + len }, { b, v } });
    const vec2_t uv[4] = { { a, v }, { a, v + len }, { a + 0.04f, v + len }, { a + 0.04f, v } };
    mesh_quad_uv(ctx.m, (vec3_t[4]){ q[0], q[1], p[1], p[0] }, uv);
    mesh_quad_uv(ctx.m, (vec3_t[4]){ p[3], p[2], q[2], q[3] }, uv);
}

void framework(const framework_t* f) {
    if (!ctx.detail) {
        return;
    }
    begin_flat();
    const opening_t o = { .side = f->side, .wall = f->wall };
    const float w = (f->u1 - f->u0) / (float)f->fields, h = f->y1 - f->y0, out = WINDOW_OFFSET + 0.01f;
    use(MATERIAL_PLANKS, f->tint);
    // braces are cut into the posts and rails, so they are in front of them. They are long, and only at some posts
    const float reach = fminf(0.62f * h, 1.1f * w);
    for (int i = 0; i <= f->fields; i++) {
        const bool corner = i == 0 || i == f->fields;
        const float u = f->u0 + w * (float)i;
        for (int k = -1; k <= 1; k += 2) {
            const int field = k < 0 ? i - 1 : i;
            if (field < 0 || field >= f->fields || ((f->doors | f->windows) >> field & 1)) {
                continue;
            }
            const bool foot = corner || (f->pattern > 0 && (i & 1) == 0);
            const float s = (float)k;
            if (foot) {
                timber(&o, u + 0.05f * s, f->y0 + 0.78f * h, u + reach * s, f->y0 + 0.12f, 0.16f, out + 0.012f);
            }
            if (f->pattern == 2 && !corner && (i & 1) == 0) {
                timber(&o, u + 0.05f * s, f->y0 + 0.62f * h, u + 0.55f * reach * s, f->y1 - 0.12f, 0.15f, out + 0.012f);
            }
        }
        const float size = corner ? 0.26f : 0.20f, pos = corner ? (i == 0 ? u + 0.13f : u - 0.13f) : u;
        timber(&o, pos, f->y0, pos, f->y1, size, out);
    }
    for (int i = 0; i < f->fields; i++) {
        const float a = f->u0 + w * (float)i, b = a + w;
        const bool has_door = f->doors >> i & 1, has_window = f->windows >> i & 1;
        if (!has_door) {
            timber(&o, a, f->y0 + 0.11f, b, f->y0 + 0.11f, 0.22f, out + 0.006f);
            timber(&o, a, f->y0 + f->rail, b, f->y0 + f->rail, 0.16f, out - 0.004f);
        }
        if (has_window) {
            const float y = f->y0 + f->rail + f->window_h + 0.16f;
            timber(&o, a, y, b, y, 0.14f, out - 0.004f);
        }
        timber(&o, a, f->y1 - 0.10f, b, f->y1 - 0.10f, 0.20f, out + 0.006f);
    }
    end_flat();
}

// with a pointed arch
void church_window(opening_t o) {
    if (!ctx.detail) {
        return;
    }
    begin_flat();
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
    end_flat();
}

void chimney(float x, float z, float y0, float y1) {
    use(MATERIAL_MASONRY, 0x6E6660);
    block(x, y0, z, 0.8f, y1 - y0, 0.8f);
}

float ground_at(float x, float z) {
    return ctx.ground.height(x, z, ctx.ground.arg);
}

// Hazel rods, woven around stakes. The texture of the logs with a smaller scale looks like the rods.
void wattle(vec2_t from, vec2_t to, float height) {
    mesh_t* m = ctx.m;
    const float len = vm_distance(from, to);
    const int num = clampi((int)(len / 0.55f), 2, 200);
    const vec2_t dir = vm_mul(vm_sub(to, from), 1.0f / len);
    const float scale = 4.5f;
    const uint32_t tint = shade(0x747270, 0.12f);
    vec3_t prev = { 0 };
    float prev_u = 0.0f, prev_h = 0.0f;
    for (int i = 0; i <= num; i++) {
        const float u = len * (float)i / (float)num, side = i & 1 ? 0.05f : -0.05f, h = height * rnd(0.90f, 1.0f);
        const float x = from.x + u * dir.x, z = from.y + u * dir.y, y = ground_at(x, z);
        const vec3_t p = vec3(x - side * dir.y, y, z + side * dir.x);
        if (i > 0) {
            use(MATERIAL_LOGS, tint);
            const vec3_t a = vec3(prev.x, prev.y - 0.05f, prev.z), c = vec3(p.x, p.y - 0.05f, p.z);
            const vec3_t d = vec3(p.x, p.y + h, p.z), e = vec3(prev.x, prev.y + prev_h, prev.z);
            const float u0 = scale * prev_u, u1 = scale * u, v0 = scale * prev_h, v1 = scale * h;
            mesh_quad_uv(m, (vec3_t[4]){ a, c, d, e }, (vec2_t[4]){ { u0, 0 }, { u1, 0 }, { u1, v1 }, { u0, v0 } });
            mesh_quad_uv(m, (vec3_t[4]){ c, a, e, d }, (vec2_t[4]){ { u1, 0 }, { u0, 0 }, { u0, v0 }, { u1, v1 } });
        }
        use(MATERIAL_SPRUCE, 0x6E6A60);
        const vec3_t top = vec3(x + rnd(-0.03f, 0.03f), y + h + rnd(0.08f, 0.22f), z);
        mesh_tube(m, vec3(x, y - 0.2f, z), top, 0.035f, 0.025f, 5, true);
        prev = p;
        prev_u = u;
        prev_h = h;
    }
}
