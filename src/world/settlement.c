// LLM maintained
#include <assert.h>
#include <stdlib.h>
#include <string.h>
#include "world/settlement.h"
#include "world/builder.h"
#include "world/layout.h"
#include "world/towns.h"
#include "world/paths.h"
#include "world/streams.h"
#include "world/ground.h"
#include "world/heightmap.h"
#include "base/noise.h"

#define MAX_PLACES (64)
#define MAX_AXIS (512)
#define SHAFT_DIST (26.0f)          // between two pits of a mine
#define FARMLAND_SIZE (1024)
#define FARMLAND_CELL (WORLD_SIZE / FARMLAND_SIZE)
#define FARMLAND_DEPTH (430.0f)
#define TOWN_FARMLAND_DEPTH (330.0f)

typedef struct {
    float along, dist, across, depth;
    int8_t place, side;
    bool outside;               // next to the last strip, only for the interpolation
    vec2_t dir;
} farm_cell_t;

static struct {
    place_t places[MAX_PLACES];
    int num_places;
    struct { vec2_t points[MAX_AXIS]; int num; } axes[MAX_PLACES];
    farm_cell_t* farmland;
    int num_strips[MAX_PLACES];
} state;

//=== roads ====================================================================
void settlement_init_places(void) {
    state.num_places = layout_num_places();
    assert(state.num_places <= MAX_PLACES);
    for (int i = 0; i < state.num_places; i++) {
        place_t* p = &state.places[i];
        *p = *layout_place(i);
        vec2_t* axis = state.axes[i].points;
        state.axes[i].num = line_from_utm(&p->line, axis, MAX_AXIS);
        p->pos = line_at(axis, state.axes[i].num, 0.5f * line_length(axis, state.axes[i].num), 0);
        if (p->type == PLACE_TOWN) {
            p->pos = world_from_utm_m(p->town->market);
        }
    }
}

// all streets are created before the first road, so that the roads use them
void settlement_init_streets(int place) {
    static vec2_t points[PATHS_MAX_POINTS];
    place_t* p = &state.places[place];
    if (p->type == PLACE_TOWN) {
        towns_init_streets(p);
    } else if (p->type == PLACE_MONASTERY) {
        towns_init_monastery_streets();
    } else if (p->type == PLACE_VILLAGE) {
        vec2_t* axis = state.axes[place].points;
        const path_desc_t desc = {
            .points = axis, .num = state.axes[place].num, .width = 3.6f, .is_street = true
        };
        const int num = paths_find(&desc, points);
        state.axes[place].num = num < MAX_AXIS ? num : MAX_AXIS;
        memcpy(axis, points, (size_t)state.axes[place].num * sizeof(vec2_t));
        p->pos = points[num / 2];
    }
}

// in the order of the table, the most important ones are first
void settlement_init_road(int index) {
    static vec2_t points[PATHS_MAX_POINTS], course[64];
    const road_t* road = layout_road(index);
    const path_desc_t desc = {
        .points = course, .num = line_from_utm(&road->line, course, COUNTOF(course)),
        .width = road->width, .hollow = road->hollow, .free = road->free, .tracks = road->tracks, .join = true,
    };
    paths_find(&desc, points);
}

//=== villages =================================================================
static float rnd(float lo, float hi) {
    return builder_rnd(lo, hi);
}

// house, barn and shed around a yard, which is open to the street
static void add_farm(vec2_t street, vec2_t dir, vec2_t side) {
    const float setback = rnd(9.0f, 17.0f);
    const float flip = rnd(0.0f, 1.0f) < 0.5f ? -1.0f : 1.0f;
    const float w = rnd(13.0f, 18.0f), d = rnd(7.5f, 9.0f);
    const float twist = rnd(-0.09f, 0.09f);
    building_t* house = 0;
    vec2_t base = street;
    for (int i = 0; i < 5 && !house; i++) {
        // the gable is at the street, the front looks at the yard
        base = offset(street, dir, flip * -8.0f, side, setback + (float)i * 7.0f);
        house = builder_add(&(site_t){
            .b = {
                .type = BUILDING_FARMHOUSE,
                .pos = flat(offset(base, dir, 0.0f, side, 0.5f * w)),
                .yaw = yaw_from_dir(vm_mul(dir, flip)) + twist,
                .w = w, .d = d, .h = rnd(2.6f, 3.0f),
            },
            .margin = 1.5f, .road = 1.8f, .stream = 3.0f, .max_slope = 3.8f,
        });
    }
    // on a steep slope, the house is parallel to the street
    const bool parallel = !house;
    for (int i = 0; i < 3 && !house; i++) {
        base = offset(street, dir, flip * -8.0f, side, setback + (float)i * 5.0f);
        house = builder_add(&(site_t){
            .b = {
                .type = BUILDING_FARMHOUSE,
                .pos = flat(offset(base, dir, 0.0f, side, 0.5f * d)),
                .yaw = yaw_from_dir(vm_mul(side, -1.0f)) + twist,
                .w = w, .d = d, .h = rnd(2.6f, 3.0f),
            },
            .margin = 1.5f, .road = 1.8f, .stream = 3.0f, .max_slope = 4.8f,
        });
    }
    if (!house) {
        return;
    }
    const float bw = rnd(12.0f, 17.0f), bd = rnd(7.5f, 9.5f);
    builder_add(&(site_t){
        .b = {
            .type = BUILDING_BARN,
            .pos = flat(offset(base, dir, flip * 9.0f, side, (parallel ? d : w) + 0.5f * bd + rnd(1.0f, 4.0f))),
            .yaw = yaw_from_dir(vm_mul(side, -1.0f)) + twist,
            .w = bw, .d = bd, .h = rnd(3.2f, 4.0f),
        },
        .margin = 0.8f, .road = 1.5f, .stream = 3.0f, .max_slope = 4.5f,
    });
    if (rnd(0.0f, 1.0f) < 0.65f) {
        const float sw = rnd(7.0f, 11.0f);
        builder_add(&(site_t){
            .b = {
                .type = BUILDING_SHED,
                .pos = flat(offset(base, dir, flip * 18.5f, side, 0.5f * sw + rnd(0.0f, 4.0f))),
                .yaw = yaw_from_dir(vm_mul(dir, -flip)) + twist,
                .w = sw, .d = rnd(5.0f, 6.0f), .h = rnd(2.2f, 2.7f),
            },
            .margin = 0.8f, .road = 1.5f, .stream = 3.0f, .max_slope = 3.5f,
        });
    }
    const float along = flip * 9.0f;
    if (rnd(0.0f, 1.0f) < 0.6f) {
        builder_prop(
            BUILDING_WELL, offset(base, dir, along * 0.9f, side, rnd(3.0f, 7.0f)), rnd(0.0f, 6.0f), 1.8f, 1.8f, 1.0f
        );
    }
    if (rnd(0.0f, 1.0f) < 0.7f) {
        const vec2_t p = offset(base, dir, flip * -(0.5f * d + 1.3f), side, rnd(0.3f, 0.7f) * w);
        builder_prop(BUILDING_WOODPILE, p, yaw_from_dir(dir), rnd(3.0f, 6.0f), 1.1f, 1.5f);
    }
    if (rnd(0.0f, 1.0f) < 0.4f) {
        builder_prop(
            BUILDING_CART, offset(base, dir, along * 1.1f, side, rnd(8.0f, 12.0f)), rnd(0.0f, 6.0f), 3.6f, 1.8f, 1.2f
        );
    }
    // garden with a fence and fruit trees behind the buildings
    const float back = w + bd + 9.0f;
    for (int i = 0; i < 9; i++) {
        const float x = -14.0f + 9.0f * (float)(i % 3) + rnd(-2.0f, 2.0f),
                    z = back + 9.0f * (float)(i / 3) + rnd(-2.0f, 2.0f);
        if (rnd(0.0f, 1.0f) < 0.75f) {
            builder_tree(offset(base, dir, flip * (x + 14.0f) - flip * 4.0f, side, z), rnd(0.75f, 1.15f), true);
        }
    }
    const vec2_t fence_x = offset(base, dir, flip * 6.0f, side, back - 4.0f);
    const vec2_t fence_z = offset(base, dir, flip * -8.5f, side, back + 9.0f);
    builder_prop(BUILDING_FENCE, fence_x, yaw_from_dir(side), 28.0f, 0.3f, 1.1f);
    builder_prop(BUILDING_FENCE, fence_z, yaw_from_dir(dir), 26.0f, 0.3f, 1.1f);
    if (rnd(0.0f, 1.0f) < 0.5f) {
        builder_prop(BUILDING_HAYSTACK, offset(base, dir, flip * 20.0f, side, back + 3.0f), 0.0f, 3.4f, 3.4f, 3.4f);
    }
    if (rnd(0.0f, 1.0f) < 0.35f) {
        builder_tree(offset(base, dir, flip * -9.0f, side, -2.0f), rnd(0.8f, 1.1f), false);
    }
}

static void add_mill(vec2_t center, float max_dist, bool hammer) {
    const stream_point_t* p = streams_points();
    int best = -1;
    float best_dist = max_dist;
    for (int k = 0; k < streams_num(); k++) {
        const stream_t* s = streams_get(k);
        for (int i = s->first + 2; i < s->first + s->num - 2; i++) {
            const float d = vm_distance(p[i].pos, center) + (p[i].width < 1.8f ? 200.0f : 0.0f);
            if (d < best_dist) {
                best_dist = d;
                best = i;
            }
        }
    }
    for (int i = 0; i < 100 && best >= 0; i++) {
        // looks for a place in both directions, at both banks
        const int k = best + (i / 4) * ((i & 2) ? 1 : -1);
        if (k < 1 || k >= streams_num_points() - 1) {
            continue;
        }
        const vec2_t dir = vm_normalize(vm_sub(p[k + 1].pos, p[k - 1].pos));
        const float flip = (i & 1) ? 1.0f : -1.0f;
        const vec2_t side = vec2(dir.y * flip, -dir.x * flip);
        const float d = hammer ? 11.0f : 8.0f, w = hammer ? 17.0f : 12.0f;
        building_t* b = builder_add(&(site_t){
            .b = {
                .type = BUILDING_MILL,
                .pos = flat(offset(p[k].pos, dir, 0.0f, side, 0.5f * p[k].width + 0.5f * d + 2.6f)),
                .yaw = yaw_from_dir(side), .w = w, .d = d, .h = hammer ? 4.2f : 3.4f,
            },
            .margin = 0.3f, .road = 1.5f, .stream = 1.2f, .max_slope = 5.0f,
        });
        if (!b) {
            continue;
        }
        // the wheel needs to know where the water is
        b->drop = b->pos.y - p[k].level;
        if (hammer) {
            for (int j = 0; j < 14; j++) {
                const vec2_t q = offset(p[k].pos, dir, rnd(-60.0f, 60.0f), side, rnd(24.0f, 60.0f));
                const bool shed = j < 5;
                const float sw = shed ? rnd(9.0f, 14.0f) : rnd(3.0f, 6.0f);
                if (shed) {
                    builder_add(&(site_t){
                        .b = { .type = j == 0 ? BUILDING_FARMHOUSE : BUILDING_SHED,
                               .pos = flat(q),
                               .yaw = yaw_from_dir(side) + rnd(-0.3f, 0.3f),
                               .w = sw,
                               .d = 6.5f,
                               .h = 2.8f },
                        .margin = 1.0f,
                        .road = 1.5f,
                        .stream = 3.0f,
                        .max_slope = 5.0f,
                    });
                } else {
                    builder_prop(BUILDING_WOODPILE, q, rnd(0.0f, 6.0f), sw, 1.2f, 1.7f);
                }
            }
        }
        return;
    }
}

// between the gardens and the fields, against the animals
static void add_village_fence(const vec2_t* axis, int num) {
    const float length = line_length(axis, num), step = 9.0f, dist = 43.0f;
    for (int i = 0; i < 2; i++) {
        const float flip = i == 0 ? 1.0f : -1.0f;
        vec2_t prev = vec2(0.0f, 0.0f);
        for (int k = 0; (float)k * step < length; k++) {
            vec2_t dir;
            const vec2_t p = line_at(axis, num, (float)k * step, &dir);
            const vec2_t pos = offset(p, dir, 0.0f, vec2(dir.y * flip, -dir.x * flip), dist);
            const float len = vm_distance(prev, pos);
            // the way to the fields is open
            if (k > 0 && k % 5 != 2 && len > 3.0f && len < 2.0f * step) {
                const vec2_t d = vm_sub(pos, prev);
                builder_add(&(site_t){
                    .b = {
                        .type = BUILDING_FENCE, .style = STYLE_PLAIN, .pos = flat(vm_lerp(prev, pos, 0.5f)),
                        .yaw = yaw_from_dir(vec2(-d.y / len, d.x / len)), .w = len, .d = 0.3f, .h = 1.25f,
                    },
                    // the segments touch each other
                    .margin = -0.15f, .road = 0.4f, .stream = 1.0f, .max_slope = 6.0f, .no_pad = true,
                });
            }
            prev = pos;
        }
    }
}

static void init_village(const place_t* place, const vec2_t* axis, int num) {
    const float length = line_length(axis, num);
    if (place->church.e > 0) {
        const vec2_t pos = world_from_utm_m(place->church);
        builder_church(&(church_t){
            .pos = pos, .street = line_at(axis, num, line_closest(axis, num, pos), 0),
            .size = place->church_size, .yard = place->churchyard,
        });
    }
    add_mill(place->mill.e > 0 ? world_from_utm_m(place->mill) : line_at(axis, num, 0.3f * length, 0), 160.0f, false);
    // some farms don't find enough space
    const float spacing = fmaxf(FARM_WIDTH, 1.85f * length / (float)place->farms);
    vec2_t dir;
    for (int i = 0; i < 2; i++) {
        const float flip = i == 0 ? 1.0f : -1.0f;
        for (float s = 10.0f + 0.5f * spacing * (float)i; s < length; s += spacing * rnd(0.85f, 1.2f)) {
            const vec2_t p = line_at(axis, num, s, &dir);
            add_farm(p, dir, vec2(dir.y * flip, -dir.x * flip));
        }
    }
    add_village_fence(axis, num);
    const vec2_t end = line_at(axis, num, 2.0f, &dir);
    builder_prop(BUILDING_CROSS, offset(end, dir, 0.0f, vec2(dir.y, -dir.x), 4.0f), rnd(0.0f, 6.0f), 0.8f, 0.8f, 1.9f);
}

// buildings around a large yard, open to the path in the north
static void init_castle_farm(const place_t* place) {
    static const struct { building_type_t type; float x, z, turn, w, d, h; } parts[] = {
        { BUILDING_FARMHOUSE, -17.0f, -8.0f, 0.5f, 18.0f, 9.0f, 3.0f },
        { BUILDING_BARN, 18.0f, -4.0f, -0.5f, 26.0f, 10.5f, 4.4f },
        { BUILDING_BARN, -2.0f, 19.0f, 1.0f, 28.0f, 10.5f, 4.4f },
        { BUILDING_SHED, -20.2f, 13.0f, 0.5f, 13.0f, 6.5f, 2.8f },
        { BUILDING_WELL, -4.0f, 1.0f, 0.0f, 2.0f, 2.0f, 1.0f },
        { BUILDING_CART, 6.0f, 6.0f, 0.3f, 3.6f, 1.8f, 1.2f },
        { BUILDING_HAYSTACK, 29.0f, 12.0f, 0.0f, 3.6f, 3.6f, 3.6f },
        { BUILDING_HAYSTACK, 30.0f, 6.0f, 0.0f, 3.4f, 3.4f, 3.4f },
        { BUILDING_FENCE, -13.0f, 30.0f, 0.0f, 28.0f, 0.3f, 1.1f },
        { BUILDING_FENCE, 15.0f, 30.0f, 0.0f, 28.0f, 0.3f, 1.1f },
    };
    for (int i = 0; i < COUNTOF(parts); i++) {
        builder_add(&(site_t){
            .b = {
                .type = parts[i].type, .pos = vec3(place->pos.x + parts[i].x, 0.0f, place->pos.y + parts[i].z),
                .yaw = parts[i].turn * VECMATH_PI, .w = parts[i].w, .d = parts[i].d, .h = parts[i].h,
            },
            .no_pad = i > 3, .force = true,
        });
    }
    for (int i = 0; i < 12; i++) {
        const float x = -21.0f + 8.0f * (float)(i % 6), z = 35.0f + 8.0f * (float)(i / 6);
        const vec2_t p = vec2(place->pos.x + x + rnd(-1.5f, 1.5f), place->pos.y + z + rnd(-1.5f, 1.5f));
        builder_tree(p, rnd(0.75f, 1.1f), true);
    }
}

// nobody lives here anymore: a few old fruit trees, wells and a cross are left
static void init_deserted(const vec2_t* axis, int num) {
    const float length = line_length(axis, num);
    for (float s = 20.0f; s < length; s += rnd(35.0f, 70.0f)) {
        vec2_t dir;
        const vec2_t p = line_at(axis, num, s, &dir);
        const vec2_t side = rnd(0.0f, 1.0f) < 0.5f ? vec2(dir.y, -dir.x) : vec2(-dir.y, dir.x);
        for (int i = 0; i < 4; i++) {
            const vec2_t q = offset(p, dir, rnd(-14.0f, 14.0f), side, rnd(14.0f, 42.0f));
            builder_tree(q, rnd(0.9f, 1.25f), true);
        }
        if (rnd(0.0f, 1.0f) < 0.3f) {
            builder_prop(BUILDING_WELL, offset(p, dir, 0.0f, side, 12.0f), rnd(0.0f, 6.0f), 1.8f, 1.8f, 1.0f);
        }
    }
}

//=== mines ====================================================================
static void add_spoil(vec2_t pos, float radius, float height) {
    ground_add(&(ground_feature_t){
        .type = GROUND_SPOIL, .a = pos, .b = vec2(pos.x + rnd(-2.0f, 2.0f), pos.y + rnd(-2.0f, 2.0f)),
        .ha = height, .hb = height, .radius = 0.3f * radius, .falloff = radius,
    });
}

// Small groups of miners: many open pits with their heaps in a row, and a few shafts with a windlass between them.
static void init_mine(const vec2_t* axis, int num) {
    const float length = line_length(axis, num);
    int index = 0;
    for (float s = 5.0f; s < length; s += SHAFT_DIST * rnd(0.7f, 1.3f), index++) {
        vec2_t dir;
        const vec2_t c = line_at(axis, num, s, &dir);
        const vec2_t side = vec2(dir.y, -dir.x);
        const vec2_t p = offset(c, dir, 0.0f, side, rnd(-16.0f, 16.0f));
        const building_t* shaft = index % 2 != 0 ? 0 : builder_add(&(site_t){
            .b = { .type = BUILDING_MINE, .pos = flat(p), .yaw = rnd(0.0f, 6.28f), .w = 6.5f, .d = 5.5f, .h = 2.4f },
            .margin = 2.0f, .road = 1.0f, .stream = 4.0f, .max_slope = 8.5f,
        });
        const ground_info_t g = ground_info(p.x, p.y);
        if (!shaft && g.road > 7.0f && g.stream > 6.0f && g.pad > 6.0f) {
            add_spoil(p, rnd(4.0f, 6.5f), rnd(-2.8f, -1.6f));
        }
        const vec2_t heap = offset(p, dir, rnd(-4.0f, 4.0f), side, rnd(0.0f, 1.0f) < 0.5f ? -10.0f : 10.0f);
        add_spoil(heap, rnd(5.0f, 8.0f), rnd(1.0f, 2.0f));
        if (!shaft) {
            continue;
        }
        const vec2_t hut = offset(p, dir, 11.0f, side, rnd(-4.0f, 4.0f));
        builder_add(&(site_t){
            .b = {
                .type = BUILDING_SHED, .pos = flat(hut), .yaw = rnd(0.0f, 6.28f), .w = 6.0f, .d = 4.5f, .h = 2.2f
            },
            .margin = 0.8f, .road = 1.0f, .stream = 4.0f, .max_slope = 5.0f,
        });
        builder_prop(BUILDING_WOODPILE, offset(p, dir, -9.0f, side, 3.0f), rnd(0.0f, 6.0f), 3.6f, 1.2f, 1.4f);
        builder_prop(BUILDING_CART, offset(p, dir, -9.0f, side, -4.0f), rnd(0.0f, 6.0f), 3.6f, 1.8f, 1.2f);
    }
}

// charcoal burners in the forest, not too far away from a path
void settlement_init_kilns(void) {
    const path_point_t* points = paths_points();
    for (int i = 0; i < paths_num(); i++) {
        const path_t* path = paths_get(i);
        for (int j = path->first + 40; j < path->first + path->num - 20; j += 90) {
            const vec2_t p = points[j].pos;
            const float a = rnd(0.0f, 6.28f), r = rnd(25.0f, 60.0f);
            const vec2_t pos = vec2(p.x + r * cosf(a), p.y + r * sinf(a));
            if (settlement_farmland(pos.x, pos.y).place >= 0) {
                continue;
            }
            const building_t* b = builder_add(&(site_t){
                .b = { .type = BUILDING_KILN, .pos = flat(pos), .yaw = a, .w = 8.0f, .d = 8.0f, .h = 3.4f },
                .margin = 3.0f, .road = 4.0f, .stream = 8.0f, .max_slope = 6.0f,
            });
            if (b) {
                builder_prop(BUILDING_WOODPILE, vec2(pos.x + 8.0f, pos.y + 2.0f), a, 4.0f, 1.2f, 1.5f);
                builder_prop(BUILDING_WOODPILE, vec2(pos.x + 3.0f, pos.y - 8.0f), a + 1.0f, 4.0f, 1.2f, 1.5f);
            }
        }
    }
    // these were the last buildings
    builder_finish();
}

void settlement_init_bridges(void) {
    for (int i = 0; i < paths_num_bridges(); i++) {
        const bridge_t* br = paths_bridge(i);
        building_t* b = builder_add(&(site_t){
            .b = {
                .type = BUILDING_BRIDGE, .pos = flat(br->pos), .yaw = yaw_from_dir(vec2(-br->dir.y, br->dir.x)),
                .w = br->span, .d = br->width, .h = 1.0f,
            },
            .no_pad = true, .force = true,
        });
        if (b) {
            b->pos.y = br->height;
        }
    }
}

void settlement_init_buildings(int place) {
    const place_t* p = &state.places[place];
    const vec2_t* axis = state.axes[place].points;
    const int num = state.axes[place].num;
    builder_begin(hash_u32((uint32_t)place + 1000));
    switch (p->type) {
        case PLACE_TOWN:
            towns_init(p);
            if (p->mill.e > 0) {
                add_mill(world_from_utm_m(p->mill), 160.0f, false);
            }
            break;
        case PLACE_VILLAGE: init_village(p, axis, num); break;
        case PLACE_MONASTERY: towns_init_monastery(); break;
        case PLACE_FARM: init_castle_farm(p); break;
        case PLACE_DESERTED: init_deserted(axis, num); break;
        case PLACE_HAMMER: add_mill(p->pos, 400.0f, true); break;
        case PLACE_MINE: init_mine(axis, num); break;
        case PLACE_MOUNTAIN: break;
    }
}

//=== farm land ================================================================
static int farmland_index(float v) {
    return clampi((int)((v + WORLD_HALF) / FARMLAND_CELL), 0, FARMLAND_SIZE - 1);
}

static float farmland_pos(int i) {
    return ((float)i + 0.5f) * FARMLAND_CELL - WORLD_HALF;
}

// The strips of a village are parallel, also where the street has bends, and they end with the last farm. This is still
// visible in the parcels of today, see docs/spec/places.md
#define STREET_STEP (8.0f)
#define MAX_STREET (512)
#define FAR_AWAY (1e6f)
typedef struct {
    vec2_t origin, u, v;            // general direction of the street, and at right angles to it
    float first, length;            // of the street, along u
    float street[MAX_STREET];       // position of the street along v
    int num_street;
    float lean[2];                  // for both sides: how much the strips turn along the street
    float reach;
    int seed;
} strips_t;

static void init_street(strips_t* s, const vec2_t* axis, int num) {
    float lo = FAR_AWAY, hi = -FAR_AWAY;
    for (int i = 0; i < num; i++) {
        const float u = vm_dot(vm_sub(axis[i], s->origin), s->u);
        lo = fminf(lo, u);
        hi = fmaxf(hi, u);
    }
    s->first = lo;
    s->length = hi - lo;
    s->num_street = clampi((int)(s->length / STREET_STEP) + 1, 1, MAX_STREET);
    float sum[MAX_STREET] = { 0 };
    int count[MAX_STREET] = { 0 };
    for (int i = 0; i < num - 1; i++) {
        const int steps = (int)(vm_distance(axis[i], axis[i + 1]) / 2.0f) + 1;
        for (int k = 0; k < steps; k++) {
            const vec2_t p = vm_sub(vm_lerp(axis[i], axis[i + 1], (float)k / (float)steps), s->origin);
            const int j = clampi((int)((vm_dot(p, s->u) - lo) / STREET_STEP), 0, s->num_street - 1);
            sum[j] += vm_dot(p, s->v);
            count[j]++;
        }
    }
    // without small bends
    for (int j = 0; j < s->num_street; j++) {
        float all = 0.0f;
        int n = 0;
        for (int k = j - 4; k <= j + 4 || n == 0; k++) {
            const int i = clampi(k, 0, s->num_street - 1);
            all += sum[i];
            n += count[i];
        }
        s->street[j] = all / (float)n;
    }
}

static float street_at(const strips_t* s, float u) {
    const float x = vm_clamp((u - s->first) / STREET_STEP - 0.5f, 0.0f, (float)(s->num_street - 1));
    const int i = (int)x, k = i + 1 < s->num_street ? i + 1 : i;
    return mix(s->street[i], s->street[k], x - (float)i);
}

// the farmers divided the land from the valley to the ridge, so the strips turn uphill
static float find_lean(const strips_t* s, float side) {
    float along = 0.0f, away = 0.0f;
    for (int i = 0; i < s->num_street; i += 4) {
        const float u = s->first + (float)i * STREET_STEP, v = s->street[i] + side * 0.5f * s->reach;
        const vec2_t p = mad2(mad2(s->origin, s->u, u), s->v, v), du = vm_mul(s->u, 40.0f);
        const vec2_t dv = vm_mul(s->v, side * 0.4f * s->reach);
        along += (heightmap_sample(p.x + du.x, p.y + du.y) - heightmap_sample(p.x - du.x, p.y - du.y)) / 80.0f;
        away += (heightmap_sample(p.x + dv.x, p.y + dv.y) - heightmap_sample(p.x - dv.x, p.y - dv.y)) /
                (0.8f * s->reach);
    }
    const float lean = along / fmaxf(fabsf(away), 0.01f);
    // never completely straight
    const float least = hash2(s->seed, (int)side) & 1 ? 0.15f : -0.15f;
    return vm_clamp(fabsf(lean) < 0.15f ? least : lean, -0.45f, 0.45f);
}

// all strips on one side have the same curve
static float bend(const strips_t* s, float v, int side) {
    const float t = fmaxf(v, 0.0f);
    return 0.5f * s->lean[side] * t * t / s->reach + 6.0f * noise2(0.006f * t, 0.5f, s->seed + side);
}

// distance to the street, only where it's smaller than 'reach'
static const float* street_distance(const vec2_t* axis, int num, float reach, int x0, int x1, int z0, int z1) {
    static float res[FARMLAND_SIZE * FARMLAND_SIZE];
    for (int z = z0; z <= z1; z++) {
        for (int x = x0; x <= x1; x++) {
            res[z * FARMLAND_SIZE + x] = FAR_AWAY;
        }
    }
    for (int i = 0; i < num - 1; i++) {
        const vec2_t a = axis[i], b = axis[i + 1];
        const float len2 = vm_dot(vm_sub(b, a), vm_sub(b, a));
        const int sx0 = clampi(farmland_index(fminf(a.x, b.x) - reach), x0, x1);
        const int sx1 = clampi(farmland_index(fmaxf(a.x, b.x) + reach), x0, x1);
        const int sz0 = clampi(farmland_index(fminf(a.y, b.y) - reach), z0, z1);
        const int sz1 = clampi(farmland_index(fmaxf(a.y, b.y) + reach), z0, z1);
        for (int z = sz0; z <= sz1; z++) {
            for (int x = sx0; x <= sx1; x++) {
                const vec2_t p = vec2(farmland_pos(x) - a.x, farmland_pos(z) - a.y);
                const float t = sat((p.x * (b.x - a.x) + p.y * (b.y - a.y)) / fmaxf(len2, 1e-4f));
                const float ex = p.x - t * (b.x - a.x), ez = p.y - t * (b.y - a.y);
                float* dist = &res[z * FARMLAND_SIZE + x];
                *dist = fminf(*dist, ex * ex + ez * ez);
            }
        }
    }
    return res;
}

void settlement_init_farmland(int k) {
    if (k == 0) {
        state.farmland = malloc(FARMLAND_SIZE * FARMLAND_SIZE * sizeof(farm_cell_t));
        for (int i = 0; i < FARMLAND_SIZE * FARMLAND_SIZE; i++) {
            state.farmland[i] = (farm_cell_t){ .place = -1, .dist = FAR_AWAY };
        }
    }
    const vec2_t* axis = state.axes[k].points;
    const int num = state.axes[k].num;
    const place_t* place = &state.places[k];
    if (place->type > PLACE_DESERTED || num < 2) {
        return;
    }
    const bool village = place->type == PLACE_VILLAGE || place->type == PLACE_DESERTED;
    const float normal = place->type == PLACE_VILLAGE ? FARMLAND_DEPTH : TOWN_FARMLAND_DEPTH;
    // the fields of the castle are large blocks, not all of them are at the same distance
    const float size = place->fields > 0.0f ? place->fields : normal;
    strips_t s = {
        .origin = axis[0], .reach = place->type == PLACE_FARM ? 1.6f * size : size, .seed = 900 + 2 * k,
    };
    const vec2_t chord = vm_sub(axis[num - 1], axis[0]);
    s.u = vm_length(chord) > 1.0f ? vm_normalize(chord) : vec2(1.0f, 0.0f);
    s.v = vec2(s.u.y, -s.u.x);
    init_street(&s, axis, num);
    s.lean[0] = find_lean(&s, -1.0f);
    s.lean[1] = find_lean(&s, 1.0f);
    // a whole number of strips, a town has fields on all sides
    const int num_strips = (int)ceilf(s.length / FARM_WIDTH) + 1;
    const float all = (float)num_strips * FARM_WIDTH, start = s.first - 0.5f * (all - s.length);
    state.num_strips[k] = village ? num_strips : 0;

    vec2_t lo = axis[0], hi = axis[0];
    for (int i = 1; i < num; i++) {
        lo = vm_min(lo, axis[i]);
        hi = vm_max(hi, axis[i]);
    }
    const int x0 = farmland_index(lo.x - s.reach), x1 = farmland_index(hi.x + s.reach);
    const int z0 = farmland_index(lo.y - s.reach), z1 = farmland_index(hi.y + s.reach);
    const float* near = street_distance(axis, num, s.reach, x0, x1, z0, z1);
    for (int z = z0; z <= z1; z++) {
        for (int x = x0; x <= x1; x++) {
            const float dist = sqrtf(near[z * FARMLAND_SIZE + x]);
            if (dist >= s.reach) {
                continue;
            }
            const vec2_t p = vm_sub(vec2(farmland_pos(x), farmland_pos(z)), s.origin);
            const float u = vm_dot(p, s.u), v = vm_dot(p, s.v), from_street = v - street_at(&s, u);
            const int side = from_street > 0.0f ? 1 : 0;
            const float sign = side ? 1.0f : -1.0f;
            // the curves start at the straight line between the ends of the street
            const float b = bend(&s, sign * v, side), turn = bend(&s, sign * v + 1.0f, side) - b;
            farm_cell_t cell = {
                .place = (int8_t)k,
                .along = u - b - start,
                .dist = village ? fmaxf(dist, fabsf(from_street)) : dist,
                .across = fabsf(from_street),
                .depth = size,
                .side = side ? 1 : -1,
                .dir = vm_normalize(vm_add(vm_mul(s.v, sign), vm_mul(s.u, turn))),
            };
            cell.outside = village && (cell.along < -0.5f * FARM_WIDTH || cell.along > all);
            const bool used = !cell.outside || (cell.along > -1.5f * FARM_WIDTH && cell.along < all + FARM_WIDTH);
            farm_cell_t* c = &state.farmland[z * FARMLAND_SIZE + x];
            const bool closer = cell.outside == c->outside ? cell.dist < c->dist : c->outside;
            if (used && cell.dist < s.reach && (c->place < 0 || closer)) {
                *c = cell;
            }
        }
    }
}

farmland_t settlement_farmland(float x, float z) {
    const float fx = (x + WORLD_HALF) / FARMLAND_CELL - 0.5f, fz = (z + WORLD_HALF) / FARMLAND_CELL - 0.5f;
    const int ix = (int)floorf(fx), iz = (int)floorf(fz);
    if (ix < 0 || iz < 0 || ix >= FARMLAND_SIZE - 1 || iz >= FARMLAND_SIZE - 1) {
        return (farmland_t){ .place = -1 };
    }
    const float tx = fx - (float)ix, tz = fz - (float)iz;
    const farm_cell_t* cells = &state.farmland[iz * FARMLAND_SIZE + ix];
    const farm_cell_t* c = &cells[(tz > 0.5f ? FARMLAND_SIZE : 0) + (tx > 0.5f ? 1 : 0)];
    farmland_t res = {
        .place = c->place, .along = c->along, .dist = c->dist, .across = c->across, .depth = c->depth,
        .side = c->side, .dir = c->dir,
    };
    if (res.place < 0) {
        return res;
    }
    res.num_strips = state.num_strips[res.place];
    // only interpolate within the same strip system
    float along = 0.0f, dist = 0.0f, across = 0.0f;
    for (int i = 0; i < 4; i++) {
        const farm_cell_t* n = &cells[(i & 2 ? FARMLAND_SIZE : 0) + (i & 1)];
        if (n->place != c->place || n->side != c->side || fabsf(n->along - c->along) > 40.0f) {
            return res;
        }
        const float w = ((i & 1) ? tx : 1.0f - tx) * ((i & 2) ? tz : 1.0f - tz);
        along += w * n->along;
        dist += w * n->dist;
        across += w * n->across;
    }
    res.along = along;
    res.dist = dist;
    res.across = across;
    return res;
}

void settlement_free_temp(void) {
    free(state.farmland);
    state.farmland = 0;
}

int settlement_num_places(void) {
    return state.num_places;
}

const place_t* settlement_place(int index) {
    return &state.places[index];
}
