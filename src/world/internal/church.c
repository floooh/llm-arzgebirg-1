// LLM maintained
#include "world/internal/church.h"
#include "world/ground.h"
#include "world/building.h"
#include "world/internal/builder.h"
#include "world/internal/ground_internal.h"
#include "base/noise.h"

#define GRAVE_LENGTH (1.9f)
#define GRAVE_WIDTH (0.75f)
#define PARISH_SIZE (0.7f)          // smaller ones are only chapels

static struct {
    church_t church;
    const building_t* building;     // 0: there was no space for the last one
} state;

static float rnd(float lo, float hi) {
    return builder_rnd(lo, hi);
}

bool church_add(const church_t* church) {
    const vec2_t c = church->pos;
    const float size = church->size;
    const building_style_t style = church->tower ? STYLE_TOWER : (church->fortified ? STYLE_TIMBER : STYLE_DEFAULT);
    building_t* b = 0;
    vec2_t p = c;
    // the first attempt is at the exact position
    for (int i = 0; i < 80 && !b; i++) {
        const float a = (float)i * 2.4f, r = 5.0f * sqrtf((float)i);
        p = vec2(c.x + r * cosf(a), c.y + r * sinf(a));
        // the altar is in the east
        b = builder_add(&(site_t){
            .b = {
                .type = BUILDING_CHURCH, .style = style, .pos = flat(p),
                .yaw = rnd(-0.12f, 0.12f), .w = 26.0f * size, .d = 10.5f * size, .h = 7.0f * size,
            },
            .margin = 2.0f, .road = 1.0f, .stream = 4.0f,
            .max_slope = i < 40 ? 6.0f : 9.0f,
        });
    }
    state.church = *church;
    state.building = b;
    if (!b) {
        return false;
    }
    if (church->yard > 0.0f) {
        // the entrance is at the side of the street
        const vec2_t dir = vm_normalize(vm_sub(church->street, p));
        vec2_t ring[25];
        for (int i = 0; i < COUNTOF(ring); i++) {
            // counterclockwise on the map, so that the outside is on the right
            const float a = -step_angle(i, COUNTOF(ring) - 1);
            ring[i] = vec2(p.x + church->yard * cosf(a), p.y + church->yard * sinf(a));
        }
        const vec2_t gate = offset(p, dir, church->yard, dir, 0.0f);
        builder_wall(ring, COUNTOF(ring), &(wall_t){
            .height = 1.8f, .thickness = 0.8f, .style = STYLE_PLAIN, .gaps = &gate, .num_gaps = 1, .gap = 3.0f,
        });
        builder_add(&(site_t){
            .b = {
                .type = BUILDING_GATE, .pos = flat(gate), .yaw = yaw_from_dir(dir), .w = 6.4f, .d = 3.6f, .h = 5.4f
            },
            .no_pad = true, .force = true,
        });
    }
    const float r = church->yard > 0.0f ? church->yard - 3.0f : 22.0f * size;
    for (int j = 0; j < 3; j++) {
        const float a = step_angle(j, 3) + 2.6f;
        builder_tree(vec2(p.x + r * cosf(a), p.y + 0.8f * r * sinf(a)), rnd(1.0f, 1.3f), false);
    }
    return true;
}

//=== graveyard ================================================================
typedef struct { vec2_t lo, hi; } yard_t;       // in the local coordinates of the church, the south is at +z

static vec2_t yard_pos(float x, float z) {
    return building_to_world(state.building, x, z);
}

// Everything around a church was fenced off, also because of the cattle and pigs. Returns the gate.
static vec2_t add_enclosure(const yard_t* yard) {
    enum { PARTS = 12 };
    const vec2_t corners[4] = {
        yard->lo, vec2(yard->hi.x, yard->lo.y), yard->hi, vec2(yard->lo.x, yard->hi.y),
    };
    vec2_t p[4], line[4 * PARTS + 1], gate = { 0 };
    for (int i = 0; i < 4; i++) {
        p[i] = yard_pos(corners[i].x + rnd(-1.5f, 1.5f), corners[i].y + rnd(-1.5f, 1.5f));
    }
    float best = 1e6f;
    for (int i = 0; i < COUNTOF(line); i++) {
        const int k = (i / PARTS) & 3, part = i % PARTS;
        line[i] = vm_lerp(p[k], p[(k + 1) & 3], (float)part / PARTS);
        const float d = vm_distance(line[i], state.church.street);
        // not at a corner
        if (d < best && part > 1 && part < PARTS - 1) {
            best = d;
            gate = line[i];
        }
    }
    const bool stone = state.church.size > PARISH_SIZE;
    builder_enclosure(line, COUNTOF(line), &(enclosure_t){
        .type = stone ? BUILDING_WALL : BUILDING_FENCE, .style = stone ? STYLE_ROUGH : STYLE_PLAIN,
        .height = stone ? 1.15f : 1.2f, .thickness = stone ? 0.7f : 0.3f, .gate = gate, .gap = 1.3f,
    });
    return gate;
}

static bool is_inside(const yard_t* yard, float x, float z) {
    const float r = state.church.yard - 2.0f;
    if (state.church.yard > 0.0f) {
        return x * x + z * z < r * r;
    }
    return x > yard->lo.x + 1.8f && x < yard->hi.x - 1.8f && z > yard->lo.y + 1.4f && z < yard->hi.y - 1.4f;
}

static float distance_to_line(vec2_t p, vec2_t a, vec2_t b) {
    const vec2_t d = vm_sub(b, a), e = vm_sub(p, a);
    const float t = sat(vm_dot(e, d) / fmaxf(vm_dot(d, d), 1e-3f));
    return vm_distance(p, vm_lerp(a, b, t));
}

static bool add_grave(vec2_t pos, float yaw, building_style_t style, float height) {
    return 0 != builder_add(&(site_t){
        .b = {
            .type = BUILDING_GRAVE, .style = style, .pos = flat(pos), .yaw = yaw, .w = GRAVE_LENGTH,
            .d = GRAVE_WIDTH, .h = height,
        },
        .margin = 0.05f, .road = 0.5f, .stream = 2.0f, .max_slope = 1.3f, .no_pad = true,
    });
}

// Where the bones went when a grave was needed again. At the border, and the front looks at the church.
static void add_charnel(const yard_t* yard) {
    const building_t* b = state.building;
    const float round = state.church.yard;
    bool found = state.church.size < PARISH_SIZE;
    for (int i = 0; i < 40 && !found; i++) {
        // the first attempts are in the northeast
        const float a = -0.8f + 2.4f * (float)i, c = cosf(a), s = sinf(a);
        const vec2_t mid = vm_lerp(yard->lo, yard->hi, 0.5f), half = vm_sub(yard->hi, mid);
        const float edge = fminf((half.x - 3.6f) / fmaxf(fabsf(c), 1e-3f), (half.y - 2.6f) / fmaxf(fabsf(s), 1e-3f));
        const float r = round > 0.0f ? round - 3.4f : edge;
        const float side = fabsf(s) * half.x > fabsf(c) * half.y ? (s < 0.0f ? 0.0f : 2.0f) : (c < 0.0f ? 1.0f : 3.0f);
        found = 0 != builder_add(&(site_t){
            .b = {
                .type = BUILDING_CHARNEL, .pos = flat(yard_pos(mid.x + r * c, mid.y + r * s)),
                .yaw = b->yaw + (round > 0.0f ? -a - 0.5f * VECMATH_PI : 0.5f * VECMATH_PI * side), .w = 4.2f,
                .d = 3.4f, .h = 2.3f,
            },
            .margin = 0.3f, .road = 1.0f, .stream = 2.0f, .max_slope = 2.8f,
        });
    }
}

static void add_cross(const yard_t* yard) {
    const building_t* b = state.building;
    const float south = 0.5f * b->d;
    bool found = false;
    for (int i = 0; i < 40 && !found; i++) {
        const float spread = 0.15f * (float)i;
        const float x = 0.1f * b->w + rnd(-spread, spread), z = mix(south, yard->hi.y, 0.6f) + rnd(-spread, spread);
        found = 0 != builder_add(&(site_t){
            .b = {
                .type = BUILDING_CROSS, .style = STYLE_TIMBER, .pos = flat(yard_pos(x, z)),
                .yaw = b->yaw + rnd(-0.1f, 0.1f), .w = 1.2f, .d = 1.2f, .h = 3.8f,
            },
            .margin = 0.4f, .road = 0.8f, .stream = 2.0f, .max_slope = 2.0f, .no_pad = true,
        });
    }
}

void church_add_graveyard(void) {
    const building_t* b = state.building;
    if (!b) {
        return;
    }
    const church_t* church = &state.church;
    const bool round = church->yard > 0.0f;
    // more space in the south, where the sun is
    const yard_t yard = round ?
        (yard_t){ vec2(-church->yard, -church->yard), vec2(church->yard, church->yard) } :
        (yard_t){
            vec2(-0.5f * b->w - 7.0f, -0.5f * b->d - 6.5f),
            vec2(0.5f * b->w + 6.0f, 0.5f * b->d + 6.0f + 9.0f * church->size),
        };
    const vec2_t mid = vm_lerp(yard.lo, yard.hi, 0.5f);
    const float inset = round ? 0.85f : 1.0f;
    builder_garden(yard_pos(mid.x, mid.y), b->yaw, inset * (yard.hi.x - mid.x), inset * (yard.hi.y - mid.y));
    vec2_t gate = offset(vec2(b->pos.x, b->pos.z), vm_normalize(vm_sub(church->street, vec2(b->pos.x, b->pos.z))),
        church->yard - 2.0f, vec2(0, 0), 0.0f);
    if (!round) {
        gate = add_enclosure(&yard);
    }
    // to the door in the west or in the south
    const vec2_t west = yard_pos(-0.5f * b->w - 1.5f, 0.0f), south = yard_pos(-0.2f * b->w, 0.5f * b->d + 1.5f);
    const vec2_t entrance = vm_distance(gate, west) < vm_distance(gate, south) ? west : south;
    ground_add(&(ground_feature_t){
        .type = GROUND_ROAD, .a = gate, .b = entrance, .ha = ground_height(gate.x, gate.y),
        .hb = ground_height(entrance.x, entrance.y), .radius = 0.7f, .falloff = 1.6f,
    });
    add_charnel(&yard);
    add_cross(&yard);
    // Close together, everybody wanted to be near the church. Nobody measured the rows.
    const float dx = GRAVE_LENGTH + 0.75f, dz = GRAVE_WIDTH + 0.65f;
    const int nx = (int)((yard.hi.x - yard.lo.x) / dx) + 1, nz = (int)((yard.hi.y - yard.lo.y) / dz) + 1;
    for (int i = 0; i < nx * nz; i++) {
        const int ix = i % nx, iz = i / nx;
        const float shift = 0.6f * noise2((float)ix * 0.7f, (float)iz * 0.21f, 760);
        const float x = yard.lo.x + dx * (float)ix + shift + rnd(-0.18f, 0.18f);
        const float z = yard.lo.y + dz * ((float)iz + 0.5f * (float)(ix & 1)) + rnd(-0.18f, 0.18f);
        // old graves disappear
        const float used = 0.62f + 0.55f * noise2(x * 0.16f + b->pos.x, z * 0.16f, 761), kind = rnd(0.0f, 1.0f);
        const float turn = rnd(-0.09f, 0.09f), height = rnd(0.75f, 1.15f);
        const bool skip = rnd(0.0f, 1.0f) > used;
        const vec2_t pos = yard_pos(x, z);
        if (skip || !is_inside(&yard, x, z) || distance_to_line(pos, gate, entrance) < 2.0f) {
            continue;
        }
        const building_style_t style = kind < 0.50f ? STYLE_DEFAULT :
            (kind < 0.70f ? STYLE_PLAIN : (kind < 0.93f ? STYLE_TIMBER : STYLE_ROUGH));
        add_grave(pos, b->yaw + turn, style, height);
    }
}

void church_add_graves_of_monks(vec2_t center, float yaw, float hw, float hd) {
    const float dx = GRAVE_LENGTH + 0.9f, dz = GRAVE_WIDTH + 0.75f, c = cosf(yaw), s = sinf(yaw);
    const int nx = (int)(2.0f * hw / dx), nz = (int)(2.0f * hd / dz);
    for (int i = 0; i < nx * nz; i++) {
        const float x = ((float)(i % nx) - 0.5f * (float)(nx - 1)) * dx;
        const float z = ((float)(i / nx) - 0.5f * (float)(nz - 1)) * dz;
        if (rnd(0.0f, 1.0f) < 0.85f) {
            add_grave(vec2(center.x + x * c + z * s, center.y - x * s + z * c), yaw + rnd(-0.02f, 0.02f),
                rnd(0.0f, 1.0f) < 0.96f ? STYLE_TIMBER : STYLE_ROUGH, 0.85f);
        }
    }
}
