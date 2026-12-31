// LLM maintained
//
// Builds the farms of a village, one after the other. Each farm is random, but follows the same plan: the house is near
// the street, the yard is beside or behind it, and the barn is behind the house or on the other side of the yard. No
// building is exactly parallel to another one.
//
// This happens in two parts, see farms.h for the reason:
//
// 1. farms_add() places the buildings of a farm: house, barn, vegetable garden, granary, sheds, oven, and small things
//    like a dung heap or a well. The important ones come first, because each one needs free space. Without a house
//    there's no farm, but everything else can be missing.
// 2. farms_add_yards() adds the rest to all farms, when all of their buildings are known: the way from the street to
//    the yard, the fence around it, and the trees.
//
// A farm has its own coordinates: along the street, and away from it. The first one is reversed for half of the farms,
// so they are mirrored. farm_t remembers how much space the buildings use (.lo and .hi), the fence is built around it.
//
#include "world/impl/farms.h"
#include "world/heightmap.h"
#include "world/ground.h"
#include "procgen/building.h"
#include "world/impl/builder.h"
#include "world/impl/ground_internal.h"
#include "world/impl/settlement_internal.h"

#define MAX_FARMS (64)              // in one village
#define MAX_DEPTH (41.0f)           // the fence of the village is behind it

// Positions are (along the street, away from it). The house is always at the negative side of the yard.
typedef struct {
    vec2_t street, dir, side;
    float width;
    bool rich;
    placed_building_t house;
    vec2_t lo, hi;                  // of all buildings
    vec2_t yard;                    // middle of the free space
} farm_t;

static struct {
    farm_t farms[MAX_FARMS];
    int num_farms;
} state;

// A short name, because it's needed so often.
static float rnd(float lo, float hi) {
    return builder_rnd(lo, hi);
}

// True with this probability.
static bool chance(float p) {
    return rnd(0.0f, 1.0f) < p;
}

// From the coordinates of a farm to world space.
static vec2_t farm_pos(const farm_t* f, float along, float across) {
    return offset(f->street, f->dir, along, f->side, across);
}

// Makes the used area of a farm larger, so that it contains a circle.
static void extend(farm_t* f, vec2_t pos, float r) {
    const vec2_t d = vm_sub(pos, f->street), p = vec2(vm_dot(d, f->dir), vm_dot(d, f->side));
    f->lo = vec2(fminf(f->lo.x, p.x - r), fminf(f->lo.y, p.y - r));
    f->hi = vec2(fmaxf(f->hi.x, p.x + r), fmaxf(f->hi.y, p.y + r));
}

// a building or a thing which belongs to a farm, for place_part()
typedef struct {
    building_t b;                   // type, style and size
    vec2_t pos;
    vec2_t front;                   // direction of the front, also (along, across)
    float spread;                   // how far it may be from this position
    float slope;                    // largest difference in height
    bool prop;                      // a small thing, needs less space and no leveled ground
} part_t;

// Adds a building to a farm. If there's no space, it tries other positions, further and further away up to .spread.
// Returns 0 if none is free. Nobody measured the angles, so every building has another direction.
static placed_building_t* place_part(farm_t* f, const part_t* p) {
    const vec2_t front = offset(vec2(0.0f, 0.0f), f->dir, p->front.x, f->side, p->front.y);
    const float yaw = yaw_from_dir(front) + rnd(-0.16f, 0.16f);
    const int tries = p->spread > 0.0f ? 14 : 1;
    for (int i = 0; i < tries; i++) {
        const float r = p->spread * step01(i, tries > 1 ? tries : 2);
        const building_t* b = &p->b;
        const vec2_t pos = farm_pos(f, p->pos.x + rnd(-r, r), p->pos.y + rnd(-r, r));
        placed_building_t* res = builder_add(&(site_t){
            .pos = pos, .yaw = yaw, .b = *b,
            .margin = p->prop ? 0.3f : 0.9f, .road = p->prop ? 0.5f : 1.6f, .stream = p->prop ? 1.0f : 3.0f,
            .max_slope = p->slope, .no_pad = p->prop,
        });
        if (res) {
            extend(f, pos, p->prop ? 1.5f : 0.45f * fminf(b->w, b->d) + 0.12f * fmaxf(b->w, b->d));
            return res;
        }
    }
    return 0;
}

// Adds the house and decides where the yard is. Its size depends on the kind of the farm, and either its long side or
// its gable is at the street. If there's no space, it tries positions further back, and also the other direction.
static placed_building_t* place_house(farm_t* f, farm_kind_t kind) {
    building_t b = { .type = BUILDING_FARMHOUSE };
    if (kind == FARM_RICH) {
        b.style = STYLE_TIMBER;
        b.w = rnd(16.0f, 18.5f);
        b.d = rnd(8.8f, 9.8f);
        b.h = rnd(5.1f, 5.5f);
    } else if (kind == FARM_SMALL) {
        b.style = STYLE_PLAIN;
        b.w = rnd(8.8f, 11.0f);
        b.d = rnd(5.8f, 6.8f);
        b.h = rnd(2.3f, 2.6f);
    } else {
        b.w = rnd(12.5f, 16.5f);
        b.d = rnd(7.4f, 9.0f);
        b.h = rnd(2.5f, 2.9f);
    }
    const float setback = rnd(7.0f, 12.0f), hw = 0.5f * b.w, hd = 0.5f * b.d, edge = -0.5f * f->width + 4.0f;
    const bool gable = chance(0.5f);
    for (int i = 0; i < 9; i++) {
        // On a steep slope it has to be parallel to the street. The windows of the parlour look at the street.
        const bool turned = i < 4 ? gable : i % 2 == 0;
        const float back = setback + 4.0f * (float)(i / 2), slope = i < 4 ? 3.2f : 4.6f;
        const part_t part = {
            .b = b, .pos = turned ? vec2(edge + hd, back + hw) : vec2(edge + hw, back + hd),
            .front = turned ? vec2(1.0f, 0.0f) : vec2(0.0f, -1.0f), .slope = slope,
        };
        placed_building_t* res = place_part(f, &part);
        if (res) {
            const vec2_t x = vec2(cosf(res->yaw), -sinf(res->yaw));
            res->building.mirrored = turned ? vm_dot(x, f->side) < 0.0f : vm_dot(x, f->dir) < 0.0f;
            f->yard = turned ? vec2(edge + b.d + 6.5f, back + 0.6f * b.w) : vec2(edge + 0.6f * b.w, back + b.d + 7.0f);
            return res;
        }
    }
    return 0;
}

// Adds the kitchen garden. It's next to the house: in front of it, behind it, or at one of the gables. If there's no
// space, it gets smaller, and may be steeper.
static void place_garden(farm_t* f, const placed_building_t* house, bool small) {
    const building_t* b = &house->building;
    const float w = small ? rnd(5.0f, 6.5f) : rnd(6.5f, 9.0f), d = small ? rnd(3.6f, 4.2f) : rnd(4.2f, 6.4f);
    const float hw = 0.5f * b->w, hd = 0.5f * b->d, end = b->mirrored ? 1.0f : -1.0f;
    for (int i = 0; i < 24; i++) {
        const int place = i % 4;
        // smaller ones fit almost everywhere
        const float size = 1.0f - 0.10f * (float)(i / 8), gw = w * size, gd = d * size;
        const float out = 1.7f + 0.8f * (float)(i / 4);
        const bool gable = place == 1 || place == 3;
        const float side = place == 1 ? end : (place == 3 ? -end : (place == 0 ? 1.0f : -1.0f));
        const float along = rnd(-0.35f, 0.35f) * b->w;
        const vec2_t local = gable ? vec2(side * (hw + out + 0.5f * gd), rnd(-1.5f, 1.5f))
                                   : vec2(along, side * (hd + out + 0.5f * gd));
        const float turn = gable ? 0.5f * VECMATH_PI : 0.0f;
        const placed_building_t* res = builder_add(&(site_t){
            .pos = placed_to_world(house, local.x, local.y), .yaw = house->yaw + turn + rnd(-0.06f, 0.06f),
            .b = { .type = BUILDING_GARDEN, .w = gw, .d = gd, .h = rnd(0.85f, 1.05f) },
            .margin = 0.5f, .road = 1.2f, .stream = 2.5f, .max_slope = i < 12 ? 1.6f : 2.4f,
        });
        if (res) {
            extend(f, vec2(res->pos.x, res->pos.z), 0.4f * gd);
            return;
        }
    }
}

// Adds the buildings of a farm. 'street' is a position on the street, in the middle of the farm. If there's no space
// for the house, nothing is added.
void farms_add(farm_kind_t kind, vec2_t street, vec2_t dir, vec2_t side, float width) {
    if (state.num_farms == MAX_FARMS) {
        return;
    }
    farm_t* f = &state.farms[state.num_farms];
    *f = (farm_t){
        .street = street, .dir = chance(0.5f) ? dir : vm_mul(dir, -1.0f), .side = side,
        .width = vm_clamp(width, 34.0f, FARM_WIDTH), .lo = vec2(1e6f, 1e6f), .hi = vec2(-1e6f, -1e6f),
    };
    const placed_building_t* house = place_house(f, kind);
    if (!house) {
        return;
    }
    state.num_farms++;
    f->house = *house;
    f->rich = kind == FARM_RICH;
    const bool small = kind == FARM_SMALL, rich = kind == FARM_RICH;
    const float right = 0.5f * f->width - 3.0f, back = f->hi.y;
    const float bw = rich ? rnd(17.0f, 22.0f) : (small ? rnd(8.0f, 10.0f) : rnd(11.0f, 15.5f));
    const float bd = small ? rnd(6.0f, 7.0f) : rnd(7.5f, 9.2f);
    // The barn is behind the house because of the fire, or at the other side of the yard.
    building_t barn = { .type = BUILDING_BARN, .w = bw, .d = bd, .h = rnd(2.9f, 3.7f) };
    const part_t behind = {
        .b = barn, .front = vec2(0.0f, -1.0f), .spread = 5.0f, .slope = 4.0f,
        .pos = vec2(f->yard.x + rnd(-4.0f, 4.0f), fminf(back + 2.0f, MAX_DEPTH - bd - 1.0f) + 0.5f * bd),
    };
    const part_t opposite = {
        .b = barn, .pos = vec2(right - 0.5f * bd, 12.0f + 0.5f * bw), .front = vec2(-1.0f, 0.0f), .spread = 5.0f,
        .slope = 4.0f,
    };
    const bool first = chance(0.55f);
    if (!place_part(f, first ? &behind : &opposite)) {
        place_part(f, first ? &opposite : &behind);
    }
    if (rich) {
        barn.w *= 0.7f;
        place_part(f, &(part_t){
            .b = barn, .pos = first ? opposite.pos : behind.pos, .front = first ? opposite.front : behind.front,
            .spread = 7.0f, .slope = 4.5f,
        });
    }
    place_garden(f, house, small);
    if (chance(small ? 0.25f : 0.75f)) {
        // where the farmer can see its door from the parlour
        place_part(f, &(part_t){
            .b = { .type = BUILDING_GRANARY, .w = rnd(3.8f, 4.8f), .d = rnd(3.4f, 4.0f),
                   .h = chance(0.45f) ? rnd(4.1f, 4.4f) : rnd(2.2f, 2.5f) },
            .pos = vec2(f->yard.x + rnd(7.0f, 11.0f), rnd(9.0f, 15.0f)), .front = vec2(-1.0f, 0.0f), .spread = 6.0f,
            .slope = 2.0f,
        });
    }
    const int sheds = rich ? 2 : (chance(0.6f) ? 1 : 0);
    for (int i = 0; i < sheds; i++) {
        const bool at_side = chance(0.5f);
        const float away = rnd(0.0f, 18.0f);
        place_part(f, &(part_t){
            .b = { .type = BUILDING_SHED, .w = rnd(5.5f, 9.5f), .d = rnd(4.2f, 5.4f), .h = rnd(2.1f, 2.5f) },
            .pos = at_side ? vec2(right - 3.0f, 12.0f + away) : vec2(f->yard.x + 0.5f * away, 27.0f + 0.5f * away),
            .front = at_side ? vec2(-1.0f, 0.0f) : vec2(0.0f, -1.0f), .spread = 9.0f, .slope = 3.0f,
        });
    }
    if (chance(small ? 0.3f : 0.7f)) {
        // in the garden, the houses would burn otherwise
        place_part(f, &(part_t){
            .b = { .type = BUILDING_OVEN, .w = rnd(2.7f, 3.2f), .d = rnd(3.0f, 3.5f), .h = rnd(1.9f, 2.2f) },
            .pos = vec2(rnd(-0.3f, 0.4f) * f->width, rnd(30.0f, 37.0f)), .front = vec2(0.0f, -1.0f), .spread = 8.0f,
            .slope = 1.6f, .prop = true,
        });
    }
    // next to the stable, which is at the other end of the house than the parlour
    const building_t* b = &house->building;
    const float stable = (b->mirrored ? -0.34f : 0.34f) * b->w, d = 0.5f * b->d;
    const float heap = small ? rnd(1.8f, 2.4f) : rnd(2.4f, 3.8f);
    const vec2_t at_stable = placed_to_world(house, stable, d + 2.2f + 0.5f * heap);
    builder_prop(BUILDING_DUNGHEAP, at_stable, rnd(0.0f, 6.0f), heap, heap, rnd(0.6f, 1.1f));
    if (chance(0.75f)) {
        const float w = rnd(2.5f, 5.0f);
        const vec2_t pos = placed_to_world(house, rnd(-0.2f, 0.2f) * b->w, -d - 1.1f);
        builder_prop(BUILDING_WOODPILE, pos, house->yaw, w, 1.1f, 1.4f);
    }
    if (chance(0.5f)) {
        place_part(f, &(part_t){
            .b = { .type = BUILDING_WELL, .w = 1.8f, .d = 1.8f, .h = 1.0f }, .pos = f->yard, .front = vec2(0.0f, 1.0f),
            .spread = 5.0f, .slope = 1.0f, .prop = true,
        });
    }
    if (chance(0.45f)) {
        const float a = rnd(0.0f, 6.0f);
        place_part(f, &(part_t){
            .b = { .type = BUILDING_CART, .w = 3.6f, .d = 1.8f, .h = 1.2f }, .pos = f->yard,
            .front = vec2(cosf(a), sinf(a)), .spread = 7.0f, .slope = 1.0f, .prop = true,
        });
    }
    if (chance(0.45f)) {
        place_part(f, &(part_t){
            .b = { .type = BUILDING_HAYSTACK, .w = 3.2f, .d = 3.2f, .h = rnd(2.8f, 3.5f) },
            .pos = vec2(rnd(-0.4f, 0.4f) * f->width, rnd(33.0f, 38.0f)), .front = vec2(0.0f, 1.0f), .spread = 4.0f,
            .slope = 1.6f, .prop = true,
        });
    }
}

// A position in front of the yard, at this distance from the edge of the road. The street isn't straight, so this
// searches first the street, and then its edge.
static vec2_t front_pos(const farm_t* f, float along, float dist) {
    const float step = 0.25f;
    float street = 0.0f, best = GROUND_FAR;
    for (float across = -8.0f; across < 5.0f; across += step) {
        const vec2_t p = farm_pos(f, along, across);
        const float road = ground_info(p.x, p.y).road;
        if (road < best) {
            best = road;
            street = across;
        }
    }
    for (float across = street; best < 0.0f && across < street + 8.0f; across += step) {
        const vec2_t p = farm_pos(f, along, across);
        if (ground_info(p.x, p.y).road > dist) {
            return p;
        }
    }
    // there's no road
    return farm_pos(f, along, dist + 1.5f);
}

// Adds everything which has to wait for the buildings of the neighbours: the way to the yard, the fence with its gate,
// apple trees, sometimes an orchard behind the farm, and a tree in front of the house. High up in the mountains there
// are fewer fruit trees.
static void place_yard(farm_t* f) {
    // The fence follows the road, this must be known before the way to the yard is added.
    enum { PARTS = 8, FRONT_PARTS = 14 };
    const float half = 0.5f * f->width - 0.8f;
    const float x0 = fmaxf(f->lo.x - rnd(2.0f, 5.0f), -half), x1 = fminf(f->hi.x + rnd(2.0f, 6.0f), half);
    const float verge = rnd(1.1f, 1.9f), z1 = fminf(f->hi.y + rnd(3.0f, 6.0f), MAX_DEPTH);
    vec2_t line[FRONT_PARTS + 3 * PARTS + 1];
    for (int i = 0; i <= FRONT_PARTS; i++) {
        line[i] = front_pos(f, mix(x0, x1, (float)i / FRONT_PARTS), verge + rnd(-0.12f, 0.12f));
    }
    const vec2_t opening = front_pos(f, f->yard.x, verge);
    // carts and animals leave no grass on the way
    const vec2_t gate = farm_pos(f, f->yard.x + rnd(-1.0f, 1.0f), 1.5f), yard = farm_pos(f, f->yard.x, f->yard.y);
    ground_add(&(ground_feature_t){
        .type = GROUND_ROAD, .a = gate, .b = yard, .ha = ground_height(gate.x, gate.y),
        .hb = ground_height(yard.x, yard.y), .radius = 1.3f, .falloff = 2.5f,
    });
    const float kind = rnd(0.0f, 1.0f);
    if (kind < 0.88f) {
        // The other sides are straight, but nobody measured them. The parts are short enough to follow the ground.
        const vec2_t p[4] = {
            line[FRONT_PARTS], farm_pos(f, x1 + rnd(-1.0f, 1.0f), z1 + rnd(-1.0f, 1.0f)),
            farm_pos(f, x0 + rnd(-1.0f, 1.0f), z1 + rnd(-1.0f, 1.0f)), line[0],
        };
        for (int i = 1; i <= 3 * PARTS; i++) {
            const int k = (i - 1) / PARTS;
            line[FRONT_PARTS + i] = vm_lerp(p[k], p[k + 1], (float)(i - k * PARTS) / PARTS);
        }
        const bool stone = kind > 0.66f, pales = kind > 0.42f;
        const building_style_t fence = pales ? STYLE_PLAIN : STYLE_TIMBER;
        builder_enclosure(line, COUNTOF(line), &(enclosure_t){
            .type = stone ? BUILDING_WALL : BUILDING_FENCE, .style = stone ? STYLE_ROUGH : fence,
            .height = stone ? rnd(0.75f, 1.05f) : (pales ? rnd(1.0f, 1.3f) : rnd(0.95f, 1.2f)),
            .thickness = stone ? 0.65f : 0.3f, .gate = opening, .gap = 2.3f,
        });
    }
    // At least one apple tree close to the house. There were only a few more in the mountains, and hardly any orchards,
    // because of the frost. See "Gardens and orchards" in docs/spec/places.md.
    const vec2_t house = vec2(f->house.pos.x, f->house.pos.z);
    const float altitude = heightmap_altitude(ground_height(house.x, house.y));
    const float mild = smooth(680.0f, 480.0f, altitude);
    for (int i = 0; i < 40; i++) {
        const float a = rnd(0.0f, 6.28f), r = 0.5f * f->house.building.d + 4.0f + 0.25f * (float)i;
        const vec2_t p = placed_to_world(&f->house, (r + 0.25f * f->house.building.w) * cosf(a), r * sinf(a));
        if (builder_tree(p, rnd(0.75f, 1.1f), true)) {
            break;
        }
    }
    const int num = (int)rnd(0.0f, 2.0f + 4.0f * mild);
    for (int i = 0; i < num; i++) {
        const vec2_t p = vec2(rnd(-0.48f, 0.48f) * f->width, rnd(0.45f, 1.0f) * MAX_DEPTH);
        if (vm_distance(p, f->yard) > 8.0f) {
            builder_tree(farm_pos(f, p.x, p.y), rnd(0.7f, 1.15f), true);
        }
    }
    if (chance((f->rich ? 1.0f : 0.40f) * mild)) {
        const float depth = rnd(20.0f, 28.0f);
        const vec2_t center = farm_pos(f, 0.0f, MAX_DEPTH + 5.0f + 0.5f * depth);
        builder_orchard(center, vm_mul(f->side, -1.0f), f->width - 4.0f, depth);
    }
    if (chance(0.35f)) {
        builder_tree(farm_pos(f, rnd(-0.45f, 0.45f) * f->width, rnd(5.0f, 7.0f)), rnd(0.8f, 1.1f), false);
    }
}

// Finishes all farms since the last call, and forgets them. Must be called once after the farms of each place.
void farms_add_yards(void) {
    for (int i = 0; i < state.num_farms; i++) {
        place_yard(&state.farms[i]);
    }
    state.num_farms = 0;
}

// Adds a smithy with a cart and a stack of wood. 'start' is the distance along the street where the search begins, it
// tries both directions and both sides.
void farms_add_smithy(const vec2_t* axis, int num, float start) {
    const float length = line_length(axis, num);
    for (int i = 0; i < 40; i++) {
        const float s = start + 5.0f * (float)(i / 4) * ((i & 2) ? 1.0f : -1.0f), flip = (i & 1) ? 1.0f : -1.0f;
        if (s < 5.0f || s > length - 5.0f) {
            continue;
        }
        vec2_t dir;
        const vec2_t p = line_at(axis, num, s, &dir), side = vec2(dir.y * flip, -dir.x * flip);
        const placed_building_t* b = builder_add(&(site_t){
            .pos = offset(p, dir, 0.0f, side, 9.0f), .yaw = yaw_from_dir(vm_mul(side, -1.0f)) + rnd(-0.1f, 0.1f),
            .b = { .type = BUILDING_SMITHY, .w = 8.5f, .d = 6.0f, .h = 2.6f },
            .margin = 1.0f, .road = 1.8f, .stream = 3.0f, .max_slope = 2.8f,
        });
        if (b) {
            builder_prop(BUILDING_CART, offset(p, dir, -6.5f, side, 7.0f), rnd(0.0f, 6.0f), 3.6f, 1.8f, 1.2f);
            builder_prop(BUILDING_WOODPILE, placed_to_world(b, 5.8f, 0.0f), b->yaw + 1.57f, 3.5f, 1.1f, 1.5f);
            return;
        }
    }
}
