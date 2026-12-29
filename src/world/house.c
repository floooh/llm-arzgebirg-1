// LLM maintained
#include "world/house.h"
#include "world/internal/house_internal.h"
#include "world/building.h"
#include "world/internal/building_internal.h"
#include "base/noise.h"
#include "base/rng.h"

static struct { rng_t rng; } state;

static float rnd(float lo, float hi) {
    return rng_range(&state.rng, lo, hi);
}

static bool chance(float p) {
    return rng_float(&state.rng) < p;
}

static void add_zone(house_t* h, float width, room_t room, wall_type_t wall) {
    const float x = h->num_zones > 0 ? h->zones[h->num_zones - 1].x1 : h->x0;
    h->zones[h->num_zones++] = (zone_t){ .x0 = x, .x1 = x + width, .room = room, .wall = wall };
}

// the rest of the length
static void add_last_zone(house_t* h, room_t room, wall_type_t wall) {
    const float x = h->num_zones > 0 ? h->zones[h->num_zones - 1].x1 : h->x0;
    add_zone(h, h->x1 - x, room, wall);
}

static void mirror(house_t* h) {
    for (int i = 0; i < h->num_zones; i++) {
        zone_t* z = &h->zones[i];
        *z = (zone_t){ .x0 = -z->x1, .x1 = -z->x0, .room = z->room, .wall = z->wall };
    }
    for (int i = 0; i < h->num_zones / 2; i++) {
        const zone_t tmp = h->zones[i];
        h->zones[i] = h->zones[h->num_zones - 1 - i];
        h->zones[h->num_zones - 1 - i] = tmp;
    }
    const float hip = h->hip0, x = h->aisle_x0;
    h->hip0 = h->hip1;
    h->hip1 = hip;
    h->aisle_x0 = -h->aisle_x1;
    h->aisle_x1 = -x;
}

// the house gets narrower, so that the aisle is still inside of the area of the building
static void add_aisle(house_t* h, float depth, float x0, float x1, wall_type_t wall) {
    h->z0 += depth;
    h->aisle = depth;
    h->aisle_x0 = x0;
    h->aisle_x1 = x1;
    h->aisle_wall = wall;
}

static void random_hips(house_t* h, float lo, float hi) {
    const float hip = rnd(lo, hi);
    h->hip0 = h->hip1 = hip;
    if (chance(0.25f)) {
        h->hip1 = 0.0f;
    }
}

// Parlour, hall and stable are below the same roof. In the mountains the parlour is always made of logs.
static void plan_farmhouse(const building_t* b, house_t* h) {
    const bool rich = b->style == STYLE_TIMBER, small = b->style == STYLE_PLAIN;
    const float kind = rnd(0.0f, 1.0f);
    const float hall = small ? rnd(2.4f, 3.0f) : rnd(3.0f, 4.2f);
    const float parlour = small ? 0.5f * b->w : fminf(rnd(5.0f, 6.2f), 0.45f * b->w);
    h->rise = b->d * rnd(0.54f, 0.64f);
    h->thatch = !rich && chance(0.25f);
    h->eave = h->thatch ? 0.60f : 0.50f;
    h->gable = WALL_BOARDS;
    h->smoke_holes = small ? 1 : 1 + (int)rnd(0.0f, 2.4f);
    h->chimney = rich || chance(0.18f);
    random_hips(h, 0.30f, 0.55f);
    if (rich) {
        // like the farm of the judge: a second storey, and stone walls with an arch
        const wall_type_t wall = chance(0.75f) ? WALL_STONE : WALL_LOGS;
        h->storeys = 1;
        h->storey = 0.5f * b->h - 0.05f;
        h->top = b->h - h->storey;
        h->upper = chance(0.75f) ? WALL_FRAME : WALL_LOGS;
        h->jetty = h->upper == WALL_FRAME ? 0.22f : 0.0f;
        h->gable = h->upper == WALL_FRAME ? WALL_FRAME : WALL_BOARDS;
        h->whitewash = true;
        add_zone(h, parlour, ROOM_PARLOUR, wall);
        add_zone(h, hall, ROOM_HALL, wall);
        add_last_zone(h, ROOM_STABLE, wall);
        return;
    }
    if (small) {
        const wall_type_t wall = kind < 0.55f ? WALL_LOGS : (kind < 0.8f ? WALL_CLAY : WALL_BOARDS);
        add_zone(h, parlour, ROOM_PARLOUR, kind < 0.8f ? WALL_LOGS : WALL_CLAY);
        add_zone(h, hall, ROOM_HALL, wall);
        add_last_zone(h, ROOM_STABLE, wall);
        h->whitewash = chance(0.3f);
        return;
    }
    if (kind < 0.12f) {
        // how the settlers built in Franconia: the thatched roof nearly goes down to the ground
        h->thatch = true;
        h->top = 2.15f;
        h->rise = b->d * rnd(0.62f, 0.68f);
        h->hip0 = h->hip1 = 0.92f;
        h->eave = 0.65f;
        h->whitewash = chance(0.4f);
        add_zone(h, parlour, ROOM_PARLOUR, WALL_LOGS);
        add_zone(h, hall, ROOM_HALL, WALL_FRAME);
        add_last_zone(h, ROOM_STABLE, WALL_FRAME);
        return;
    }
    const bool logs = kind < 0.50f, stone = kind > 0.72f;
    const wall_type_t wall = logs ? WALL_LOGS : (stone ? WALL_STONE : WALL_CLAY);
    h->whitewash = chance(0.6f);
    h->umgebinde = !h->thatch && chance(0.25f);
    add_zone(h, parlour, ROOM_PARLOUR, WALL_LOGS);
    add_zone(h, hall, ROOM_HALL, wall);
    if (b->w - parlour - hall > 6.5f && chance(0.6f)) {
        add_zone(h, rnd(3.0f, 4.0f), ROOM_STABLE, wall);
        add_last_zone(h, ROOM_CHAMBER, WALL_BOARDS);
    } else {
        add_last_zone(h, ROOM_STABLE, wall);
    }
    if (b->d > 8.2f && chance(0.65f)) {
        // small rooms or a woodshed behind the hall and the stable
        add_aisle(h, rnd(1.5f, 2.0f), h->zones[1].x0 + (chance(0.5f) ? 0.0f : hall), h->x1, WALL_BOARDS);
        h->rise = (h->z1 - h->z0) * rnd(0.58f, 0.66f);
    }
}

// Carts drive through the threshing floor, the sheaves are at both sides of it and in the roof.
static void plan_barn(const building_t* b, house_t* h) {
    const float kind = rnd(0.0f, 1.0f), floor = rnd(3.6f, 4.2f);
    const wall_type_t wall = kind < 0.62f ? WALL_BOARDS : (kind < 0.88f ? WALL_LOGS : WALL_FRAME);
    const int bays = b->w > 24.0f ? 4 : (b->w > 15.5f ? 3 : 2);
    const float bay = (b->w - floor * (float)(bays > 3 ? 2 : 1)) / (float)bays;
    h->thatch = chance(0.35f);
    h->rise = b->d * rnd(0.58f, 0.68f);
    h->eave = h->thatch ? 0.60f : 0.45f;
    h->gable = WALL_BOARDS;
    random_hips(h, 0.35f, 0.95f);
    add_zone(h, bay, ROOM_BAY, wall);
    add_zone(h, floor, ROOM_FLOOR, wall);
    for (int i = 1; i < bays - 1; i++) {
        add_zone(h, bay, ROOM_BAY, wall);
        if (i == 1 && bays > 3) {
            add_zone(h, floor, ROOM_FLOOR, wall);
        }
    }
    add_last_zone(h, ROOM_BAY, wall);
    if (b->d > 8.2f && b->w < 24.0f && chance(0.4f)) {
        add_aisle(h, 1.8f, h->x0, h->zones[0].x1, WALL_BOARDS);
        h->rise = (h->z1 - h->z0) * rnd(0.62f, 0.70f);
    }
}

// a stable, or a roof for carts and tools
static void plan_shed(const building_t* b, house_t* h) {
    const wall_type_t wall = chance(0.45f) ? WALL_LOGS : WALL_BOARDS;
    const bool open = b->w > 6.5f && chance(0.4f);
    h->thatch = chance(0.3f);
    h->rise = b->d * rnd(0.50f, 0.60f);
    h->eave = 0.40f;
    h->gable = WALL_BOARDS;
    random_hips(h, 0.0f, 0.6f);
    add_zone(h, rnd(0.45f, 0.55f) * b->w, open ? ROOM_OPEN : ROOM_STABLE, open ? WALL_NONE : wall);
    add_last_zone(h, ROOM_STABLE, wall);
}

// The most valuable things of a farm are in a small house of logs, away from the fire. Posts keep the mice out.
static void plan_granary(const building_t* b, house_t* h) {
    h->posts = chance(0.6f);
    h->base = h->posts ? rnd(0.7f, 1.0f) : HOUSE_BASE;
    h->rise = b->d * rnd(0.62f, 0.75f);
    h->eave = 0.45f;
    h->gable = WALL_BOARDS;
    random_hips(h, 0.3f, 1.0f);
    if (b->h > 3.6f) {
        h->storeys = 1;
        h->storey = 1.9f;
        h->top = b->h - h->storey;
        h->upper = WALL_LOGS;
        h->jetty = 0.35f;
    }
    add_last_zone(h, ROOM_CHAMBER, WALL_LOGS);
}

static void plan_smithy(const building_t* b, house_t* h) {
    h->rise = b->d * 0.6f;
    h->eave = 0.5f;
    h->gable = WALL_BOARDS;
    h->hip0 = 0.0f;
    h->hip1 = 0.4f;
    h->chimney = true;
    add_zone(h, 0.52f * b->w, ROOM_OPEN, WALL_NONE);
    add_last_zone(h, ROOM_HALL, WALL_STONE);
}

// At the gable or at the long side of the house is the street. The parlour is in the first storey. Until 1709 the
// houses in Schwarzenberg had a ground floor of logs, only a few people could pay for stone.
static void plan_townhouse(const building_t* b, house_t* h) {
    const bool gable = b->style != STYLE_PLAIN;
    const int storeys = townhouse_storeys(b);
    const float kind = rnd(0.0f, 1.0f);
    const wall_type_t wall = kind < 0.55f ? WALL_LOGS : (kind < 0.78f ? WALL_FRAME : WALL_STONE);
    h->front = gable ? 3 : 0;
    h->storeys = storeys - 1;
    h->storey = STOREY_HEIGHT;
    h->top = STOREY_HEIGHT + 0.2f;
    h->upper = storeys == 2 && chance(0.2f) ? WALL_LOGS : WALL_FRAME;
    h->jetty = h->upper == WALL_FRAME ? rnd(0.18f, 0.34f) : 0.0f;
    h->gable = h->upper == WALL_FRAME && chance(0.65f) ? WALL_FRAME : WALL_BOARDS;
    h->whitewash = chance(0.75f);
    // steeper than in the villages
    h->rise = b->d * (gable ? rnd(0.74f, 0.90f) : rnd(0.62f, 0.78f));
    h->eave = gable ? 0.15f : 0.35f;
    h->hip0 = h->hip1 = chance(0.3f) ? rnd(0.2f, 0.4f) : 0.0f;
    h->smoke_holes = gable ? 0 : 1 + (int)rnd(0.0f, 2.2f);
    h->chimney = chance(0.6f);
    if (gable) {
        const bool shop = chance(0.5f);
        add_zone(h, 0.45f * b->w, shop ? ROOM_SHOP : ROOM_HALL, wall);
        add_last_zone(h, ROOM_CHAMBER, wall);
    } else {
        add_zone(h, 0.36f * b->w, chance(0.5f) ? ROOM_SHOP : ROOM_PARLOUR, wall);
        add_zone(h, 0.32f * b->w, ROOM_HALL, wall);
        add_last_zone(h, ROOM_CHAMBER, wall);
    }
}

// A burgher of a small town is also a farmer. The house is made of logs and boards, few have a second storey, and
// nobody paints the timber. See "Elterlein" in docs/spec/places.md.
static void plan_simple_townhouse(const building_t* b, house_t* h) {
    const bool gable = b->style != STYLE_PLAIN;
    const float kind = rnd(0.0f, 1.0f);
    const wall_type_t other = kind < 0.85f ? WALL_CLAY : (kind < 0.95f ? WALL_FRAME : WALL_STONE);
    const wall_type_t wall = kind < 0.60f ? WALL_LOGS : other;
    h->front = gable ? 3 : 0;
    h->storeys = townhouse_storeys(b) - 1;
    h->storey = rnd(2.15f, 2.45f);
    h->top = rnd(2.35f, 2.75f);
    h->upper = chance(0.35f) ? WALL_LOGS : (chance(0.35f) ? WALL_BOARDS : WALL_FRAME);
    h->jetty = h->upper == WALL_FRAME ? rnd(0.0f, 0.28f) : 0.0f;
    h->gable = h->storeys > 0 && h->upper == WALL_FRAME && chance(0.3f) ? WALL_FRAME : WALL_BOARDS;
    h->whitewash = chance(0.22f);
    h->rise = b->d * rnd(0.58f, 0.82f);
    h->thatch = chance(0.10f);
    h->eave = h->thatch ? 0.5f : (gable ? 0.25f : 0.4f);
    h->hip0 = h->hip1 = chance(0.35f) ? rnd(0.2f, 0.5f) : 0.0f;
    h->sag *= 1.6f;
    h->smoke_holes = 1;
    h->chimney = chance(0.12f);
    if (gable) {
        // parlour at the street, behind it the hall with the hearth, and often the stable at the end
        const bool shop = chance(0.25f);
        add_zone(h, rnd(0.34f, 0.44f) * b->w, shop ? ROOM_SHOP : ROOM_HALL, chance(0.7f) ? WALL_LOGS : wall);
        add_zone(h, rnd(0.24f, 0.30f) * b->w, ROOM_CHAMBER, wall);
        add_last_zone(h, chance(0.5f) ? ROOM_STABLE : ROOM_CHAMBER, chance(0.5f) ? WALL_BOARDS : wall);
        return;
    }
    add_zone(h, rnd(0.36f, 0.44f) * b->w, chance(0.2f) ? ROOM_SHOP : ROOM_PARLOUR, chance(0.7f) ? WALL_LOGS : wall);
    add_zone(h, rnd(0.24f, 0.30f) * b->w, ROOM_HALL, wall);
    add_last_zone(h, chance(0.6f) ? ROOM_STABLE : ROOM_CHAMBER, wall);
}

// STYLE_TIMBER is a hammer
static void plan_mill(const building_t* b, house_t* h) {
    h->eave = 0.45f;
    h->chimney = true;
    h->front = 0;
    if (b->style == STYLE_TIMBER) {
        // one large room for the hearths, the hammer and the bellows
        h->rise = 0.66f * b->d;
        h->hip0 = 0.0f;
        h->hip1 = 0.35f;
        h->gable = WALL_BOARDS;
        h->smoke_holes = 4;
        add_zone(h, 0.42f * b->w, ROOM_STABLE, WALL_STONE);
        add_zone(h, 4.0f, ROOM_FLOOR, WALL_BOARDS);
        add_last_zone(h, ROOM_BAY, WALL_BOARDS);
        return;
    }
    h->storeys = 1;
    h->storey = 0.48f * b->h;
    h->top = b->h - h->storey;
    h->upper = chance(0.5f) ? WALL_LOGS : WALL_FRAME;
    h->gable = WALL_BOARDS;
    h->rise = b->d * rnd(0.58f, 0.66f);
    h->smoke_holes = 1;
    random_hips(h, 0.3f, 0.5f);
    add_zone(h, 0.40f * b->w, ROOM_CHAMBER, WALL_STONE);
    add_zone(h, 3.4f, ROOM_HALL, WALL_STONE);
    add_last_zone(h, ROOM_PARLOUR, WALL_STONE);
}

bool house_has_plan(building_type_t type) {
    switch (type) {
        case BUILDING_FARMHOUSE: case BUILDING_BARN: case BUILDING_SHED: case BUILDING_GRANARY: case BUILDING_SMITHY:
        case BUILDING_TOWNHOUSE: case BUILDING_MILL:
            return true;
        default:
            return false;
    }
}

void house_plan(const building_t* b, house_t* h) {
    state.rng = rng_init(hash_u32(b->seed + 7919));
    // rows of town houses touch each other
    const float gap = b->type == BUILDING_TOWNHOUSE ? 0.03f : 0.0f;
    const bool gable = b->type == BUILDING_TOWNHOUSE && b->style != STYLE_PLAIN;
    *h = (house_t){
        .x0 = -0.5f * b->w + (gable ? 0.0f : gap), .x1 = 0.5f * b->w - (gable ? 0.0f : gap),
        .z0 = -0.5f * b->d + (gable ? gap : 0.0f), .z1 = 0.5f * b->d - (gable ? gap : 0.0f),
        .base = HOUSE_BASE, .top = b->h, .braces = (int)rnd(0.0f, 2.99f), .sag = rnd(0.0f, 0.012f) * b->w,
    };
    switch (b->type) {
        case BUILDING_BARN: plan_barn(b, h); break;
        case BUILDING_SHED: plan_shed(b, h); break;
        case BUILDING_GRANARY: plan_granary(b, h); break;
        case BUILDING_SMITHY: plan_smithy(b, h); break;
        case BUILDING_TOWNHOUSE:
            if (b->simple) {
                plan_simple_townhouse(b, h);
            } else {
                plan_townhouse(b, h);
            }
            break;
        case BUILDING_MILL: plan_mill(b, h); break;
        default: plan_farmhouse(b, h); break;
    }
    if (b->mirrored) {
        mirror(h);
    }
}

int house_boxes(const building_t* b, building_box_t* boxes) {
    house_t h;
    house_plan(b, &h);
    int num = 0;
    const float t = 0.25f;
    for (int i = 0; i < h.num_zones; i++) {
        const zone_t* z = &h.zones[i];
        if (z->wall != WALL_NONE) {
            if (i > 0 && h.zones[i - 1].wall != WALL_NONE) {
                // one box for both, otherwise they push somebody at their border back and forth
                boxes[num - 1].hi.x = z->x1;
            } else {
                boxes[num++] = (building_box_t){ .lo = vec2(z->x0, h.z0), .hi = vec2(z->x1, h.z1) };
            }
            continue;
        }
        // open at the front
        boxes[num++] = (building_box_t){ .lo = vec2(z->x0, h.z0), .hi = vec2(z->x1, h.z0 + t) };
        if (i == 0) {
            boxes[num++] = (building_box_t){ .lo = vec2(z->x0, h.z0), .hi = vec2(z->x0 + t, h.z1) };
        }
        if (i == h.num_zones - 1) {
            boxes[num++] = (building_box_t){ .lo = vec2(z->x1 - t, h.z0), .hi = vec2(z->x1, h.z1) };
        }
    }
    if (h.aisle > 0.0f) {
        boxes[num++] = (building_box_t){ .lo = vec2(h.aisle_x0, h.z0 - h.aisle), .hi = vec2(h.aisle_x1, h.z0) };
    }
    return num;
}
