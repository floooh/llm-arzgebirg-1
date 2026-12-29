// LLM maintained
#include "world/internal/hammer.h"
#include "world/ground.h"
#include "world/streams.h"
#include "world/building.h"
#include "world/internal/builder.h"
#include "world/internal/coords.h"
#include "world/internal/farms.h"
#include "world/internal/ground_internal.h"
#include "world/internal/settlement_internal.h"
#include "world/internal/streams_internal.h"

#define WALL_DIST (1.45f)           // from the middle of the ditch to the wall with the wheel

static float rnd(float lo, float hi) {
    return builder_rnd(lo, hi);
}

// 's' is the distance to the last point of the ditch before the water falls down. The front looks away from the water.
static building_t* add_hut(const weir_t* weir, float s, float w, float d) {
    const stream_point_t* p = streams_points();
    const stream_t* ditch = streams_get(weir->ditch);
    int i = weir->tail;
    for (float dist = 0.0f; dist < s && i < ditch->first + ditch->num - 2; i++) {
        dist += vm_distance(p[i].pos, p[i + 1].pos);
    }
    // the wall is parallel to the whole part of the ditch in front of it
    const int a = i - 2 > weir->tail ? i - 2 : weir->tail;
    const vec2_t dir = vm_normalize(vm_sub(p[i + 3].pos, p[a].pos)), side = vec2(dir.y, -dir.x);
    building_t* b = builder_add(&(site_t){
        .b = {
            .type = BUILDING_MILL, .style = STYLE_TIMBER,
            .pos = flat(offset(p[i].pos, dir, 0.15f * w, side, WALL_DIST + 0.5f * d)), .yaw = yaw_from_dir(side),
            .w = w, .d = d, .h = 4.2f,
        },
        .force = true,
    });
    if (b) {
        b->drop = b->pos.y - p[i].level;
    }
    return b;
}

static void add_black_ground(vec2_t a, vec2_t b, float radius) {
    ground_add(&(ground_feature_t){
        .type = GROUND_SPOIL, .a = a, .b = b, .ha = 0.12f, .hb = 0.12f, .radius = radius, .falloff = 5.0f,
        .spoil = SPOIL_COAL,
    });
}

static void add_heap(vec2_t pos, float radius, float height, spoil_t type) {
    ground_add(&(ground_feature_t){
        .type = GROUND_SPOIL, .a = pos, .b = vec2(pos.x + 3.0f, pos.y - 1.0f), .ha = height, .hb = height,
        .radius = 0.25f * radius, .falloff = 0.9f * radius, .spoil = type,
    });
}

// Ore, charcoal and iron: everything arrives here on carts.
static void add_work_yard(const weir_t* weir) {
    building_t* hammer = add_hut(weir, 8.0f, 16.0f, 9.5f);
    building_t* smelter = add_hut(weir, 32.0f, 15.0f, 9.0f);
    if (!hammer || !smelter) {
        return;
    }
    static const struct { building_type_t type; building_style_t style; float x, z, turn, w, d, h; } parts[] = {
        // the charcoal has to be dry, but not too close to the fire
        { BUILDING_BARN, STYLE_DEFAULT, 2.0f, 25.0f, 1.0f, 17.0f, 8.5f, 3.6f },
        { BUILDING_BARN, STYLE_DEFAULT, 22.5f, 24.0f, 1.0f, 15.0f, 8.0f, 3.4f },
        { BUILDING_SHED, STYLE_DEFAULT, -14.0f, 12.0f, 0.5f, 9.0f, 5.0f, 2.5f },
        { BUILDING_ORE, STYLE_DEFAULT, -4.0f, 9.5f, 0.0f, 4.2f, 3.4f, 1.5f },
        { BUILDING_ORE, STYLE_DEFAULT, 1.5f, 11.5f, 0.3f, 3.6f, 3.0f, 1.3f },
        { BUILDING_ORE, STYLE_DEFAULT, 6.0f, 9.0f, 0.7f, 3.0f, 2.6f, 1.0f },
        { BUILDING_WOODPILE, STYLE_DEFAULT, 13.0f, 15.5f, 0.0f, 6.0f, 1.2f, 1.7f },
        { BUILDING_WOODPILE, STYLE_DEFAULT, -8.0f, 21.0f, 0.5f, 5.0f, 1.2f, 1.6f },
        { BUILDING_WOODPILE, STYLE_DEFAULT, -11.0f, 26.0f, 0.4f, 6.0f, 1.2f, 1.7f },
        { BUILDING_CART, STYLE_DEFAULT, 9.0f, 13.5f, 0.2f, 3.6f, 1.8f, 1.2f },
        { BUILDING_CART, STYLE_DEFAULT, 27.0f, 14.0f, 0.9f, 3.6f, 1.8f, 1.2f },
    };
    // Coal dust and slag everywhere, only the edges have some grass.
    static const struct { float x0, z0, x1, z1, radius; } black[] = {
        { -7.0f, 10.0f, 31.0f, 11.0f, 8.5f },
        { 12.0f, 16.0f, 12.0f, 34.0f, 4.0f },
        { 31.0f, 11.0f, 46.0f, 13.0f, 2.5f },
    };
    for (int i = 0; i < COUNTOF(black); i++) {
        const vec2_t a = building_to_world(smelter, black[i].x0, black[i].z0);
        const vec2_t b = building_to_world(smelter, black[i].x1, black[i].z1);
        add_black_ground(a, b, black[i].radius);
    }
    for (int i = 0; i < COUNTOF(parts); i++) {
        const bool prop = parts[i].type == BUILDING_ORE || parts[i].type == BUILDING_WOODPILE ||
            parts[i].type == BUILDING_CART;
        builder_add(&(site_t){
            .b = {
                .type = parts[i].type, .style = parts[i].style,
                .pos = flat(building_to_world(smelter, parts[i].x, parts[i].z)),
                .yaw = smelter->yaw + parts[i].turn * VECMATH_PI + rnd(-0.08f, 0.08f), .w = parts[i].w,
                .d = parts[i].d, .h = parts[i].h,
            },
            .margin = 0.3f, .road = prop ? 0.0f : 1.0f, .stream = 1.5f, .max_slope = 5.0f, .no_pad = prop,
        });
    }
    // nobody carried the slag further than necessary
    add_heap(building_to_world(smelter, 11.5f, -11.5f), 6.5f, 1.5f, SPOIL_SLAG);
    add_heap(building_to_world(smelter, -14.0f, -9.0f), 5.0f, 1.0f, SPOIL_SLAG);
}

static void add_weir(const weir_t* weir) {
    const stream_point_t* p = &streams_points()[weir->point];
    const vec2_t down = vm_normalize(vm_sub(p[-1].pos, p[1].pos));
    building_t* b = builder_add(&(site_t){
        .b = {
            .type = BUILDING_WEIR, .pos = flat(p->pos), .yaw = yaw_from_dir(down), .w = p->width + 2.4f, .d = 3.4f,
            .h = weir->drop,
        },
        .no_pad = true, .force = true,
    });
    if (b) {
        b->pos.y = p->level;
    }
}

void hammer_init(const place_plan_t* place) {
    const weir_t* weir = 0;
    for (int i = 0; i < streams_num_weirs(); i++) {
        const weir_t* w = streams_weir(i);
        weir = vm_distance(streams_points()[w->point].pos, place->pos) < 250.0f ? w : weir;
    }
    if (!weir) {
        return;
    }
    add_weir(weir);
    add_work_yard(weir);
    // the farm of the owner is on the other side of the road to Crandorf
    static const utm_t farm[2] = { { 343057, 5598655 }, { 343066, 5598715 } };
    const vec2_t a = coords_from_utm(farm[0]), b = coords_from_utm(farm[1]), dir = vm_normalize(vm_sub(b, a));
    farms_add(FARM_RICH, vm_lerp(a, b, 0.5f), dir, vec2(-dir.y, dir.x), FARM_WIDTH);
    farms_add_yards();
    static const utm_t orchard = { 343150, 5598728 };
    const vec2_t center = coords_from_utm(orchard);
    for (int i = 0; i < 60; i++) {
        const float r = 0.5f * (float)i;
        const vec2_t p = vec2(center.x + rnd(-r, r), center.y + rnd(-r, r));
        if (builder_orchard(p, vm_normalize(vec2(-0.83f, 0.55f)), i < 40 ? 24.0f : 18.0f, i < 40 ? 32.0f : 26.0f)) {
            break;
        }
    }
    // the workers lived at the road along the river
    static const utm_t road[] = { { 343160, 5598780 }, { 343225, 5598852 }, { 343249, 5598920 }, { 343250, 5599010 } };
    vec2_t line[COUNTOF(road)];
    for (int i = 0; i < COUNTOF(road); i++) {
        line[i] = coords_from_utm(road[i]);
    }
    builder_cottages(line, COUNTOF(line), 30.0f);
}
