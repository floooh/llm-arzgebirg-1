// LLM maintained
#include "procgen/impl/house_mesh.h"
#include "procgen/impl/building_parts.h"
#include "procgen/impl/house.h"

#define DOOR_HEIGHT (1.85f)
#define LOG_END (0.17f)         // the logs stick out at the corners

static struct {
    house_t h;
    uint32_t wood;              // logs and boards
    uint32_t frame;             // half-timbered walls, frames of doors and windows
    uint32_t clay;              // between the timbers, and on walls of stone
} state;

typedef struct {
    wall_side_t side;
    float wall, u0, u1, y0, y1;
    wall_type_t type;
    room_t room;
    bool upper, blind;
} segment_t;

static float seg_u(const segment_t* s, float t) {
    return mix(s->u0, s->u1, t);
}

static opening_t opening(const segment_t* s, float u, float y, float w, float h) {
    return (opening_t){ .side = s->side, .wall = s->wall, .u = u, .y = s->y0 + y, .w = w, .h = h };
}

static void use_wall(wall_type_t type) {
    switch (type) {
        case WALL_LOGS: use(MATERIAL_LOGS, state.wood); break;
        case WALL_BOARDS: use(MATERIAL_PLANKS, state.wood); break;
        // the texture already has the timbers
        case WALL_FRAME: use(ctx.detail ? MATERIAL_PLASTER : MATERIAL_FRAMEWORK, state.clay); break;
        // also walls of stone, otherwise the rain washes the clay out of the joints
        default: use(MATERIAL_PLASTER, state.clay); break;
    }
}

static void fill_segment(const segment_t* s) {
    const opening_t o = opening(s, 0, 0, 0, 0);
    use_wall(s->type);
    mesh_wall(
        ctx.m, on_wall(&o, s->u0, s->y0, 0), on_wall(&o, s->u1, s->y0, 0), on_wall(&o, s->u1, s->y1, 0),
        on_wall(&o, s->u0, s->y1, 0), s->upper ? 0.88f : 0.72f
    );
}

//=== windows and doors ========================================================
static bool is_public(const segment_t* s) {
    return s->side == state.h.front;
}

static bool is_town(void) {
    return ctx.b->type == BUILDING_TOWNHOUSE;
}

// its neighbours are so close that nobody can see its sides
static bool is_row(void) {
    return is_town() && !ctx.b->simple;
}

static int num_fields(const segment_t* s) {
    const float len = s->u1 - s->u0;
    return clampi((int)(len / (s->type == WALL_FRAME ? 1.25f : 1.45f) + 0.5f), 1, 30);
}

typedef struct { uint32_t windows, holes, doors; } fields_t;

// Which fields between two posts have a window or a door. The parlour has its windows next to each other in a corner,
// like in the painting of Großrückerswalde.
static fields_t choose_fields(const segment_t* s, int num) {
    const house_t* h = &state.h;
    fields_t f = { 0 };
    const int mid = num / 2;
    if (s->blind) {
        return f;
    }
    if (s->upper) {
        if (is_town() && is_public(s)) {
            // the parlour of a town house is above the entrance
            const int first = chance(0.5f) ? 0 : num - 3;
            for (int i = 0; i < num; i++) {
                const bool parlour = s->type == WALL_LOGS || (i >= first && i < first + 3);
                f.windows |= parlour || ((i - first) & 1) == 0 ? 1u << i : 0;
            }
            return f;
        }
        for (int i = 1; i < num; i += 2) {
            f.windows |= chance(0.8f) ? 1u << i : 0;
        }
        return f;
    }
    switch (s->room) {
        case ROOM_PARLOUR:
            f.windows = s->side == SIDE_NEG_Z ? 1u << mid : (num > 1 ? 3u << (mid - 1) : 1u);
            break;
        case ROOM_HALL:
            if (is_public(s)) {
                f.doors = 1u << mid;
                f.windows = h->front == SIDE_NEG_X ? ((1u << num) - 1u) & ~(1u << mid) & ~(1u << (num - 1))
                                                   : (num > 2 ? 1u : 0);
            } else if (s->side == SIDE_NEG_Z) {
                f.doors = h->aisle > 0.0f ? 0 : 1u << mid;
            } else {
                f.windows = 1u << mid;
            }
            break;
        case ROOM_STABLE:
            if (s->side == h->front) {
                f.doors = 1u << mid;
            }
            for (int i = 0; i < num; i++) {
                f.holes |= (i & 1) == (num > 2 ? 0 : 1) && chance(0.7f) ? (1u << i) & ~f.doors : 0;
            }
            break;
        case ROOM_CHAMBER:
            if (ctx.b->type == BUILDING_GRANARY) {
                f.doors = is_public(s) ? 1u << mid : 0;
                f.holes = s->side == SIDE_POS_X ? 1u << mid : 0;
            } else if (s->type == WALL_BOARDS) {
                f.holes = 1u << mid;
            } else {
                f.windows = 1u << mid;
                f.doors = is_town() && s->side == SIDE_POS_X ? 1u << (mid > 0 ? mid - 1 : 0) & ~f.windows : 0;
            }
            break;
        default: break;
    }
    return f;
}

static void main_door(const segment_t* s, float u, float w) {
    const float high = fminf(DOOR_HEIGHT, s->y1 - s->y0 - 0.15f);
    if (s->type == WALL_STONE && w > 1.0f && s->room != ROOM_STABLE) {
        const float h = fminf(2.25f, s->y1 - s->y0 - 0.22f);
        arch_door(opening(s, u, -0.05f, fminf(w, 1.5f), h), state.h.whitewash ? 0x8A6E5A : 0x76706A);
    } else {
        door(opening(s, u, -0.05f, w, high), state.frame);
    }
    // a step in front of it
    const opening_t o = opening(s, 0, 0, 0, 0);
    use(MATERIAL_GNEISS, 0x807C74);
    mesh_beam(ctx.m, on_wall(&o, u - 0.5f * w - 0.15f, 0.04f, 0.32f), on_wall(&o, u + 0.5f * w + 0.15f, 0.04f, 0.32f),
        0.55f, 0.28f);
}

// The upper half of the shutter is a small roof and the lower one is the counter.
static void shop_window(const segment_t* s, float u, float w) {
    const opening_t o = opening(s, u, 0.75f, w, 1.05f);
    use(MESH_WINDOW, 0x2A2620);
    panel(&o, WINDOW_OFFSET);
    frame(&o, 0.12f, MATERIAL_PLANKS, state.frame);
    use(MATERIAL_PLANKS, shade(0x786A58, 0.1f));
    const float a = u - 0.5f * w, b = u + 0.5f * w, y0 = o.y, y1 = o.y + o.h;
    const vec3_t p0 = on_wall(&o, a, y0, 0.06f), p1 = on_wall(&o, b, y0, 0.06f);
    const vec3_t q0 = on_wall(&o, a, y0 - 0.02f, 0.62f), q1 = on_wall(&o, b, y0 - 0.02f, 0.62f);
    mesh_quad(ctx.m, q0, q1, p1, p0);
    mesh_quad(ctx.m, p0, p1, q1, q0);
    const vec3_t r0 = on_wall(&o, a, y1 + 0.05f, 0.06f), r1 = on_wall(&o, b, y1 + 0.05f, 0.06f);
    const vec3_t s0 = on_wall(&o, a, y1 + 0.22f, 0.75f), s1 = on_wall(&o, b, y1 + 0.22f, 0.75f);
    mesh_quad(ctx.m, s0, s1, r1, r0);
    mesh_quad(ctx.m, r0, r1, s1, s0);
    for (int k = 0; k < 2; k++) {
        const float x = k == 0 ? a + 0.1f : b - 0.1f;
        mesh_beam(ctx.m, on_wall(&o, x, y0 - 0.5f, 0.05f), on_wall(&o, x, y0 - 0.05f, 0.55f), 0.06f, 0.06f);
        mesh_beam(ctx.m, on_wall(&o, x, y1 - 0.25f, 0.05f), on_wall(&o, x, y1 + 0.2f, 0.7f), 0.05f, 0.05f);
    }
    // goods on the counter
    for (int i = 0; i < (int)(w / 0.34f); i++) {
        static const uint32_t goods[4] = { 0x9A6A44, 0x8A7A52, 0xA08A66, 0x5E4A3A };
        const vec3_t p = on_wall(&o, a + 0.25f + 0.33f * (float)i, y0, 0.36f);
        use(MESH_PLAIN, goods[rng_int(&ctx.rng, 4)]);
        const float r = rnd(0.07f, 0.13f), h = rnd(0.10f, 0.24f);
        mesh_tube(ctx.m, p, vec3(p.x, p.y + h, p.z), r, 0.8f * r, 7, true);
    }
}

static void posts(const segment_t* s) {
    // the front of an open room
    const opening_t o = opening(s, 0, 0, 0, 0);
    const int num = clampi((int)((s->u1 - s->u0) / 2.6f), 1, 6);
    use(MATERIAL_PLANKS, state.wood);
    for (int i = 0; i <= num; i++) {
        const float u = seg_u(s, (float)i / (float)num), y = s->y1 - 0.12f;
        mesh_beam(ctx.m, on_wall(&o, u, -0.4f, -0.12f), on_wall(&o, u, y, -0.12f), 0.2f, 0.2f);
        for (int k = -1; k <= 1; k += 2) {
            const float v = u + 0.65f * (float)k;
            if (v > s->u0 && v < s->u1) {
                mesh_beam(ctx.m, on_wall(&o, u, y - 0.7f, -0.12f), on_wall(&o, v, y, -0.12f), 0.12f, 0.12f);
            }
        }
    }
    mesh_beam(ctx.m, on_wall(&o, s->u0, s->y1 - 0.1f, -0.12f), on_wall(&o, s->u1, s->y1 - 0.1f, -0.12f), 0.22f, 0.22f);
}

static void openings(const segment_t* s) {
    if (s->room == ROOM_FLOOR && (s->side == SIDE_POS_Z || s->side == SIDE_NEG_Z)) {
        const float w = s->u1 - s->u0 - 0.5f, h = s->y1 + 0.02f;
        const float out = s->side == SIDE_POS_Z ? 0.08f : -0.08f;
        const opening_t o = { .side = s->side, .wall = s->wall + out, .u = seg_u(s, 0.5f),
                              .y = 0.02f, .w = w, .h = fminf(h - 0.25f, 3.4f) };
        gate_door(o, state.wood, s->side == SIDE_POS_Z && chance(0.3f));
        return;
    }
    if (s->room == ROOM_BAY || s->room == ROOM_FLOOR) {
        if (chance(0.6f)) {
            window(opening(s, seg_u(s, 0.5f), 0.62f * (s->y1 - s->y0), 0.35f, 0.35f), state.wood, false);
        }
        return;
    }
    const int num = num_fields(s);
    const float w = (s->u1 - s->u0) / (float)num, town = is_row() ? 1.0f : 0.0f;
    const bool parlour = s->room == ROOM_PARLOUR || s->upper || town > 0.0f;
    const float rail = s->upper || town > 0.0f ? 0.90f : 0.85f, high = mix(parlour ? 0.52f : 0.42f, 0.88f, town);
    fields_t f;
    if (s->room == ROOM_SHOP && is_public(s) && !s->upper) {
        // the door is on one side, the rest is the shop
        f = (fields_t){ .doors = 1u };
        const int wide = num > 4 ? 2 : 1;
        for (int i = 2; i + wide <= num; i += wide + 1) {
            f.doors |= (wide == 2 ? 3u : 1u) << i;
            shop_window(s, s->u0 + w * ((float)i + 0.5f * (float)wide), w * (float)wide - 0.45f);
        }
        main_door(s, s->u0 + 0.5f * w + 0.05f, fminf(w - 0.35f, 1.25f));
    } else {
        f = choose_fields(s, num);
        for (int i = 0; i < num; i++) {
            const float u = s->u0 + w * ((float)i + 0.5f);
            if (f.doors >> i & 1) {
                const float wide = s->room == ROOM_STABLE ? 1.15f : (is_town() && is_public(s) ? 1.35f : 1.0f);
                main_door(s, u, s->type == WALL_FRAME ? fminf(wide, w - 0.36f) : wide);
            } else if (f.windows >> i & 1) {
                const float most = mix(0.56f, 0.74f, town);
                window(opening(s, u, rail + 0.08f, fminf(w - 0.38f, most), high), state.frame, parlour);
            } else if (f.holes >> i & 1) {
                window(opening(s, u, 1.10f, 0.42f, 0.32f), state.frame, false);
            }
        }
    }
    if (s->type == WALL_FRAME) {
        framework(&(framework_t){
            .side = s->side, .wall = s->wall, .u0 = s->u0, .u1 = s->u1, .y0 = s->y0, .y1 = s->y1, .fields = num,
            .windows = f.windows, .doors = f.doors, .rail = rail, .window_h = high, .pattern = state.h.braces,
            .tint = state.frame,
        });
    }
}

static void segment(const segment_t* s) {
    if (s->type == WALL_NONE) {
        if (ctx.detail) {
            posts(s);
        }
        return;
    }
    fill_segment(s);
    if (ctx.detail) {
        openings(s);
    }
}

//=== walls ====================================================================
// The logs of two walls cross each other in the corner and stick out a bit.
static void log_ends(float x, float z, float out_x, float out_z, float y0, float y1) {
    if (!ctx.detail) {
        return;
    }
    use(MATERIAL_LOGS, state.wood);
    const float h = y1 - y0, half = 0.5f * LOG_END;
    if (out_z != 0.0f) {
        block(x - (out_x != 0.0f ? out_x * 0.12f : 0.0f), y0, z + out_z * half, 0.24f, h, LOG_END);
    }
    if (out_x != 0.0f) {
        block(x + out_x * half, y0, z - out_z * 0.12f, LOG_END, h, 0.24f);
    }
}

// the walls and the ceiling of an open room, from inside
static void open_room(const zone_t* z) {
    const house_t* h = &state.h;
    const float x0 = z->x0 + 0.1f, x1 = z->x1 - 0.1f, z0 = h->z0 + 0.1f, z1 = h->z1, y0 = -0.5f, y1 = h->top;
    use(MATERIAL_PLANKS, state.wood);
    mesh_wall(ctx.m, vec3(x0, y0, z0), vec3(x1, y0, z0), vec3(x1, y1, z0), vec3(x0, y1, z0), 0.4f);
    mesh_wall(ctx.m, vec3(x0, y0, z1), vec3(x0, y0, z0), vec3(x0, y1, z0), vec3(x0, y1, z1), 0.4f);
    mesh_wall(ctx.m, vec3(x1, y0, z0), vec3(x1, y0, z1), vec3(x1, y1, z1), vec3(x1, y1, z0), 0.4f);
    ctx.m->tint = 0x40382E;
    mesh_quad(ctx.m, vec3(x0, y1, z0), vec3(x1, y1, z0), vec3(x1, y1, z1), vec3(x0, y1, z1));
}

static void ground_floor(void) {
    const house_t* h = &state.h;
    const bool row = is_row();
    for (int i = 0; i < h->num_zones; i++) {
        const zone_t* z = &h->zones[i];
        if (z->wall == WALL_NONE) {
            open_room(z);
        }
        segment_t s = { .side = SIDE_POS_Z, .wall = h->z1, .u0 = z->x0, .u1 = z->x1, .y0 = h->base, .y1 = h->top,
                        .type = z->wall, .room = z->room, .blind = row && h->front == SIDE_NEG_X };
        segment(&s);
        // the back of an open room is closed
        s.side = SIDE_NEG_Z;
        s.wall = h->z0;
        s.u0 = -z->x1;
        s.u1 = -z->x0;
        s.type = z->wall == WALL_NONE ? WALL_BOARDS : z->wall;
        s.room = z->wall == WALL_NONE ? ROOM_BAY : z->room;
        const bool hidden = h->aisle > 0.0f && z->x0 > h->aisle_x0 - 0.1f && z->x1 < h->aisle_x1 + 0.1f;
        s.blind = s.blind || hidden;
        segment(&s);
        for (int k = 0; k < 2; k++) {
            const bool first = k == 0 && i == 0, last = k == 1 && i == h->num_zones - 1;
            const float x = k == 0 ? z->x0 : z->x1;
            if (first || last) {
                s.side = first ? SIDE_NEG_X : SIDE_POS_X;
                s.wall = x;
                s.u0 = first ? h->z0 : -h->z1;
                s.u1 = first ? h->z1 : -h->z0;
                s.type = z->wall == WALL_NONE ? WALL_BOARDS : z->wall;
                s.room = z->wall == WALL_NONE ? ROOM_BAY : z->room;
                s.blind = row && h->front == SIDE_POS_Z;
                segment(&s);
            } else if (z->wall == WALL_NONE) {
                // the wall between the open room and the next one, a bit smaller than the other walls around it
                use(MATERIAL_PLANKS, state.wood);
                block(x + (k == 0 ? 0.04f : -0.04f), -0.3f, 0.5f * (h->z0 + h->z1) + 0.02f, 0.08f, h->top + 0.3f,
                    h->z1 - h->z0 - 0.04f);
            }
            const bool is_done = k == 0 && i > 0 && h->zones[i - 1].wall == WALL_LOGS;
            if (z->wall == WALL_LOGS && !row && !is_done) {
                const float out = first ? -1.0f : (last ? 1.0f : 0.0f);
                log_ends(x, h->z1, out, 1.0f, h->base, h->top);
                log_ends(x, h->z0, out, -1.0f, h->base, h->top);
            }
        }
    }
}

// moves the walls out for the next storey
static void jetty(box_t* w, float out) {
    if (out <= 0.0f) {
        return;
    }
    const bool gable = state.h.front == SIDE_NEG_X, both = ctx.b->type == BUILDING_GRANARY;
    const box_t old = *w;
    if (gable) {
        w->x0 -= out;
    } else {
        w->z1 += out;
        w->z0 -= both ? out : 0.0f;
    }
    if (!is_row() && !both) {
        w->x0 -= 0.5f * out;
        w->x1 += 0.5f * out;
    }
    // the floor of the part which hangs over, and the ends of its beams
    use(MATERIAL_PLANKS, state.frame);
    const float y = w->y0;
    mesh_quad(ctx.m, vec3(w->x0, y, w->z0), vec3(w->x1, y, w->z0), vec3(w->x1, y, w->z1), vec3(w->x0, y, w->z1));
    if (!ctx.detail) {
        return;
    }
    if (gable) {
        for (float z = w->z0 + 0.2f; z < w->z1 - 0.1f; z += 0.72f) {
            mesh_beam(ctx.m, vec3(old.x0 + 0.1f, y - 0.10f, z), vec3(w->x0 - 0.04f, y - 0.10f, z), 0.17f, 0.18f);
        }
        for (int k = 0; k < 2; k++) {
            const float z = k == 0 ? w->z0 + 0.18f : w->z1 - 0.18f;
            mesh_beam(ctx.m, vec3(old.x0, y - 0.75f, z), vec3(w->x0 + 0.06f, y - 0.18f, z), 0.16f, 0.16f);
        }
    } else {
        for (float x = w->x0 + 0.3f; x < w->x1 - 0.1f; x += 0.85f) {
            mesh_beam(ctx.m, vec3(x, y - 0.10f, old.z1 - 0.1f), vec3(x, y - 0.10f, w->z1 + 0.04f), 0.17f, 0.18f);
            if (both) {
                mesh_beam(ctx.m, vec3(x, y - 0.10f, old.z0 + 0.1f), vec3(x, y - 0.10f, w->z0 - 0.04f), 0.17f, 0.18f);
            }
        }
    }
}

static void upper_storeys(box_t* w) {
    const house_t* h = &state.h;
    const bool row = is_row();
    for (int i = 0; i < h->storeys; i++) {
        w->y0 = w->y1;
        w->y1 += h->storey;
        jetty(w, h->jetty);
        segment_t s = { .y0 = w->y0, .y1 = w->y1, .type = h->upper, .room = ROOM_CHAMBER, .upper = true };
        for (wall_side_t side = 0; side < NUM_SIDES; side++) {
            const bool x_side = side == SIDE_POS_X || side == SIDE_NEG_X;
            const float lo = x_side ? w->z0 : w->x0, hi = x_side ? w->z1 : w->x1;
            s.side = side;
            s.wall = side == SIDE_POS_Z ? w->z1 : (side == SIDE_POS_X ? w->x1 : (side == SIDE_NEG_Z ? w->z0 : w->x0));
            s.u0 = side == SIDE_POS_X || side == SIDE_NEG_Z ? -hi : lo;
            s.u1 = side == SIDE_POS_X || side == SIDE_NEG_Z ? -lo : hi;
            s.blind = (row && x_side == (h->front == SIDE_POS_Z)) ||
                      (ctx.b->type == BUILDING_GRANARY && side != SIDE_POS_Z);
            segment(&s);
        }
        if (h->upper == WALL_LOGS && !row) {
            for (int k = 0; k < 4; k++) {
                const float sx = k & 1 ? 1.0f : -1.0f, sz = k & 2 ? 1.0f : -1.0f;
                log_ends(k & 1 ? w->x1 : w->x0, k & 2 ? w->z1 : w->z0, sx, sz, w->y0, w->y1);
            }
        }
    }
}

//=== roof =====================================================================
static void gable_details(const roof_t* r) {
    const house_t* h = &state.h;
    const float half = 0.5f * (r->z1 - r->z0), zc = 0.5f * (r->z0 + r->z1);
    for (int i = 0; i < 2; i++) {
        const float hip = i == 0 ? r->hip0 : r->hip1, k = sat(1.0f - hip * (1.0f + r->eave / half)), top = k * r->rise;
        if (top < 1.0f) {
            continue;
        }
        const opening_t o = {
            .side = i == 0 ? SIDE_NEG_X : SIDE_POS_X, .wall = i == 0 ? r->x0 - 0.02f : r->x1 + 0.02f,
        };
        const float u0 = i == 0 ? zc : -zc;
        if (h->gable == WALL_FRAME) {
            begin_flat();
            use(MATERIAL_PLANKS, state.frame);
            const float step = 1.2f, out = WINDOW_OFFSET + 0.01f;
            timber(&o, u0 - half, r->y + 0.1f, u0 + half, r->y + 0.1f, 0.2f, out + 0.004f);
            for (float y = 1.9f; y < top - 0.5f; y += 1.9f) {
                const float w = half * (1.0f - y / r->rise);
                timber(&o, u0 - w, r->y + y, u0 + w, r->y + y, 0.18f, out + 0.004f);
            }
            for (int j = -8; j <= 8; j++) {
                const float u = step * ((float)j + 0.5f), y = fminf(r->rise * (1.0f - fabsf(u) / half) - 0.1f, top);
                if (y > 0.5f) {
                    timber(&o, u0 + u, r->y, u0 + u, r->y + y, 0.18f, out);
                }
            }
            end_flat();
        }
        const bool town = is_row(), street = town && h->front == SIDE_NEG_X && i == 0;
        const float w = town ? 0.62f : 0.42f, wh = town ? 0.80f : 0.42f;
        const int num = town && half > 2.8f ? 2 : 1;
        for (int j = 0; j < num; j++) {
            const float u = num == 1 ? 0.0f : (j == 0 ? -1.2f : 1.2f);
            if (r->rise * (1.0f - (fabsf(u) + 0.5f * w) / half) > wh + 0.7f && !(street && num == 1)) {
                window((opening_t){ o.side, o.wall, u0 + u, r->y + 0.55f, w, wh }, state.frame, false);
            }
        }
        if (street) {
            // sacks and barrels are pulled up to the loft
            door((opening_t){ o.side, o.wall, u0, r->y + 0.25f, 0.95f, 1.45f }, state.frame);
            if (top > 3.0f) {
                use(MATERIAL_PLANKS, state.frame);
                mesh_beam(ctx.m, on_wall(&o, u0, r->y + 2.5f, -0.2f), on_wall(&o, u0, r->y + 2.5f, 1.0f), 0.16f, 0.18f);
            }
        }
    }
}

static roof_t main_roof(const box_t* w) {
    const house_t* h = &state.h;
    const bool shingles = !h->thatch, gable_row = is_row() && h->front == SIDE_NEG_X;
    return (roof_t){
        .x0 = w->x0, .x1 = w->x1, .z0 = w->z0, .z1 = w->z1, .y = w->y1, .rise = h->rise, .eave = h->eave,
        .verge = is_row() && h->front == SIDE_POS_Z ? 0.03f : (gable_row ? 0.30f : 0.42f),
        .hip0 = h->hip0, .hip1 = h->hip1, .sag = h->sag, .thick = shingles ? 0.08f : 0.27f,
        .material = shingles ? MATERIAL_SHINGLES : MATERIAL_THATCH,
        .tint = shade(shingles ? 0x7A756C : 0x7E7A72, 0.14f),
    };
}

// the roof of the lower rooms at the back starts at the eaves of the house
static void aisle(uint32_t tint) {
    const house_t* h = &state.h;
    const float y1 = h->top + 0.12f, slope = 0.36f, y0 = h->top - slope * h->aisle, z = h->z0 - h->aisle, over = 0.35f;
    const float a = h->aisle_x0, b = h->aisle_x1, t = 0.09f;
    mesh_t* m = ctx.m;
    use_wall(h->aisle_wall);
    mesh_wall(m, vec3(b, 0.1f, z), vec3(a, 0.1f, z), vec3(a, y0, z), vec3(b, y0, z), 0.72f);
    mesh_wall(m, vec3(a, 0.1f, z), vec3(a, 0.1f, h->z0), vec3(a, y1, h->z0), vec3(a, y0, z), 0.72f);
    mesh_wall(m, vec3(b, 0.1f, h->z0), vec3(b, 0.1f, z), vec3(b, y0, z), vec3(b, y1, h->z0), 0.72f);
    const vec3_t e0 = vec3(b + 0.25f, y0 - slope * over + t, z - over), e1 = vec3(a - 0.25f, e0.y, e0.z);
    const vec3_t r0 = vec3(b + 0.25f, y1 + t + 0.1f, h->z0 + 0.1f), r1 = vec3(a - 0.25f, r0.y, r0.z);
    use(h->thatch ? MATERIAL_THATCH : MATERIAL_SHINGLES, tint);
    mesh_wall(m, e0, e1, r1, r0, 0.9f);
    if (!ctx.detail) {
        return;
    }
    const vec3_t d = vec3(0, -t, 0);
    use(MATERIAL_PLANKS, 0x4A4238);
    mesh_quad(m, vm_add(e0, d), vm_add(e1, d), e1, e0);
    mesh_quad(m, vm_add(e1, d), vm_add(e0, d), vm_add(r0, d), vm_add(r1, d));
    mesh_quad(m, vm_add(r0, d), vm_add(e0, d), e0, r0);
    mesh_quad(m, vm_add(e1, d), vm_add(r1, d), r1, e1);
    door((opening_t){ SIDE_NEG_Z, z, -mix(a, b, 0.3f), 0.1f, 0.85f, fminf(1.5f, y0 - 0.3f) }, state.wood);
    window((opening_t){ SIDE_NEG_Z, z, -mix(a, b, 0.7f), 1.0f, 0.35f, 0.3f }, state.wood, false);
}

static void roof_and_gables(const box_t* w) {
    const house_t* h = &state.h;
    const roof_t r = main_roof(w);
    roof(&r);
    const bool frame = h->gable == WALL_FRAME;
    gables(&r, frame ? (ctx.detail ? MATERIAL_PLASTER : MATERIAL_FRAMEWORK) : MATERIAL_PLANKS,
        frame ? state.clay : state.wood, 0.02f);
    if (h->aisle > 0.0f) {
        aisle(r.tint);
    }
    if (h->chimney) {
        const bool work = ctx.b->type == BUILDING_SMITHY || ctx.b->type == BUILDING_MILL;
        const zone_t* z = &h->zones[h->num_zones > 1 && !is_town() ? 1 : 0];
        const float x = is_town() ? mix(w->x0, w->x1, 0.55f) : 0.5f * (z->x0 + z->x1), zc = 0.5f * (w->z0 + w->z1);
        chimney(x, zc - 0.5f, w->y1 + 0.5f * h->rise, w->y1 + h->rise + (work ? 1.4f : 0.7f));
    }
    if (!ctx.detail) {
        return;
    }
    gable_details(&r);
    for (int i = 0; i < h->smoke_holes; i++) {
        const float t = ((float)i + rnd(0.7f, 1.3f)) / (float)(h->smoke_holes + 1);
        const wall_side_t side = h->smoke_holes > 2 && (i & 1) ? SIDE_NEG_Z : SIDE_POS_Z;
        smoke_hole(&r, mix(w->x0 + 1.2f, w->x1 - 1.2f, mix(0.2f, 0.8f, t)), side, rnd(0.35f, 0.55f), rnd(0.75f, 1.1f));
    }
    if (!is_row()) {
        // ends of the beams below the eaves
        use(MATERIAL_PLANKS, state.wood);
        const float reach = 0.75f * h->eave;
        for (float x = w->x0 + 0.5f; x < w->x1; x += 1.6f) {
            mesh_beam(ctx.m, vec3(x, w->y1 - 0.12f, w->z1 - 0.1f), vec3(x, w->y1 - 0.12f, w->z1 + reach), 0.15f, 0.17f);
            if (h->aisle <= 0.0f) {
                const float y = w->y1 - 0.12f;
                mesh_beam(ctx.m, vec3(x, y, w->z0 + 0.1f), vec3(x, y, w->z0 - reach), 0.15f, 0.17f);
            }
        }
    }
}

//=== other ====================================================================
// Posts in front of the parlour carry the roof, so that the logs can shrink. The large arches are from later times.
static void umgebinde(void) {
    const house_t* h = &state.h;
    const zone_t* z = h->zones[0].room == ROOM_PARLOUR ? &h->zones[0] : &h->zones[h->num_zones - 1];
    const float out = 0.28f, y = h->top - 0.05f, zf = h->z1 + out;
    const bool left = z == &h->zones[0];
    const float end = left ? z->x0 - out : z->x1 + out, x0 = left ? end : z->x0 + 0.2f, x1 = left ? z->x1 - 0.2f : end;
    use(MATERIAL_PLANKS, state.frame);
    enum { NUM = 3 };
    for (int i = 0; i <= NUM; i++) {
        const float t = (float)i / NUM;
        const vec3_t p[2] = { vec3(mix(x0, x1, t), y, zf), vec3(end, y, mix(h->z0, zf, t)) };
        for (int k = 0; k < 2; k++) {
            mesh_beam(ctx.m, vec3(p[k].x, -0.2f, p[k].z), p[k], 0.17f, 0.17f);
            for (int s = -1; s <= 1; s += 2) {
                const float d = 0.45f * (float)s;
                const vec3_t q = k == 0 ? vec3(p[k].x + d, y, zf) : vec3(end, y, p[k].z + d);
                const bool inside = k == 0 ? (q.x > x0 && q.x < x1) : (q.z > h->z0 && q.z < zf);
                if (inside) {
                    mesh_beam(ctx.m, vec3(p[k].x, y - 0.5f, p[k].z), q, 0.11f, 0.11f);
                }
            }
        }
    }
    mesh_beam(ctx.m, vec3(x0, y, zf), vec3(x1, y, zf), 0.2f, 0.2f);
    mesh_beam(ctx.m, vec3(end, y, h->z0), vec3(end, y, zf), 0.2f, 0.2f);
}

static void bench(void) {
    const house_t* h = &state.h;
    const zone_t* z = h->zones[0].room == ROOM_PARLOUR ? &h->zones[0] : &h->zones[h->num_zones - 1];
    const float x = 0.5f * (z->x0 + z->x1), d = h->z1 + 0.40f;
    use(MATERIAL_PLANKS, state.wood);
    mesh_beam(ctx.m, vec3(x - 0.95f, 0.45f, d), vec3(x + 0.95f, 0.45f, d), 0.36f, 0.07f);
    mesh_beam(ctx.m, vec3(x - 0.7f, -0.1f, d), vec3(x - 0.7f, 0.42f, d), 0.12f, 0.3f);
    mesh_beam(ctx.m, vec3(x + 0.7f, -0.1f, d), vec3(x + 0.7f, 0.42f, d), 0.12f, 0.3f);
}

// posts with flat stones on top, no mouse can climb over them
static void granary_posts(void) {
    const house_t* h = &state.h;
    for (int i = 0; i < 6; i++) {
        const float x = mix(h->x0 + 0.25f, h->x1 - 0.25f, 0.5f * (float)(i % 3));
        const float z = i < 3 ? h->z0 + 0.25f : h->z1 - 0.25f;
        use(MATERIAL_PLANKS, state.wood);
        mesh_beam(ctx.m, vec3(x, -0.6f, z), vec3(x, h->base - 0.24f, z), 0.24f, 0.24f);
        use(MATERIAL_GNEISS, 0x807C74);
        block(x, h->base - 0.24f, z, 0.6f, 0.08f, 0.6f);
    }
    use(MATERIAL_PLANKS, state.wood);
    for (int k = 0; k < 2; k++) {
        const float z = k == 0 ? h->z0 + 0.12f : h->z1 - 0.12f;
        mesh_beam(ctx.m, vec3(h->x0 - 0.2f, h->base - 0.06f, z), vec3(h->x1 + 0.2f, h->base - 0.06f, z), 0.22f, 0.2f);
    }
    mesh_quad(ctx.m, vec3(h->x0, h->base, h->z0), vec3(h->x1, h->base, h->z0), vec3(h->x1, h->base, h->z1),
        vec3(h->x0, h->base, h->z1));
    // stairs which can be taken away
    const float x = 0.5f * (h->x0 + h->x1);
    for (int k = -1; k <= 1; k += 2) {
        const float dx = 0.35f * (float)k;
        mesh_beam(ctx.m, vec3(x + dx, -0.1f, h->z1 + 1.0f), vec3(x + dx, h->base, h->z1 + 0.1f), 0.07f, 0.2f);
    }
    for (int i = 1; i < 4; i++) {
        const float t = (float)i / 4.0f, y = mix(-0.05f, h->base, t), z = mix(h->z1 + 1.0f, h->z1 + 0.1f, t);
        mesh_beam(ctx.m, vec3(x - 0.36f, y, z), vec3(x + 0.36f, y, z), 0.24f, 0.05f);
    }
}

static void forge(void) {
    const house_t* h = &state.h;
    const zone_t* open = h->zones[0].room == ROOM_OPEN ? &h->zones[0] : &h->zones[1];
    const float s = open == &h->zones[0] ? 1.0f : -1.0f, x = s > 0.0f ? open->x1 : open->x0;
    use(MATERIAL_DRYSTONE, 0x6E6862);
    block(x - s * 0.7f, 0.0f, h->z0 + 1.4f, 1.3f, 0.85f, 1.7f);
    use(MESH_WINDOW, 0x3A1A0C);
    block(x - s * 0.7f, 0.85f, h->z0 + 1.4f, 0.7f, 0.06f, 0.8f);
    // hood above the fire
    use(MATERIAL_PLASTER, 0x4A443E);
    mesh_quad(ctx.m, vec3(x - s * 1.5f, 1.9f, h->z0 + 2.4f), vec3(x, 1.9f, h->z0 + 2.4f), vec3(x, h->top, h->z0 + 1.6f),
        vec3(x - s * 0.9f, h->top, h->z0 + 1.6f));
    // the anvil
    use(MATERIAL_SPRUCE, 0x787068);
    mesh_tube(ctx.m, vec3(x - s * 2.0f, -0.1f, 0.3f), vec3(x - s * 2.0f, 0.55f, 0.3f), 0.26f, 0.24f, 9, true);
    use(MESH_PLAIN, 0x2A2C30);
    block(x - s * 2.0f, 0.55f, 0.3f, 0.5f, 0.2f, 0.18f);
}

void house_mesh(void) {
    const building_t* b = ctx.b;
    house_plan(b, &state.h);
    const house_t* h = &state.h;
    state.wood = old_wood();
    state.frame = shade(is_row() ? 0x5E4C3C : (is_town() ? 0x6C6052 : 0x665646), 0.18f);
    state.clay = shade(h->whitewash ? 0x888279 : 0x7E6950, 0.10f);
    box_t w = { h->x0, h->x1, h->base, h->top, h->z0, h->z1 };
    if (h->posts) {
        if (ctx.detail) {
            granary_posts();
        }
    } else {
        plinth(w, h->base);
    }
    if (h->aisle > 0.0f) {
        use(MATERIAL_DRYSTONE, 0x7A7874);
        walls((box_t){ h->aisle_x0 - 0.06f, h->aisle_x1 + 0.06f, -2.5f, 0.2f, h->z0 - h->aisle - 0.06f, h->z0 });
    }
    ground_floor();
    upper_storeys(&w);
    roof_and_gables(&w);
    if (!ctx.detail) {
        return;
    }
    if (h->umgebinde) {
        umgebinde();
    }
    if (b->type == BUILDING_FARMHOUSE && !h->umgebinde && chance(0.6f)) {
        bench();
    }
    if (b->type == BUILDING_SMITHY) {
        forge();
    }
}
