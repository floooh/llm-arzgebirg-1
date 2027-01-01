// LLM maintained
//
// Builds the towns, the castle of Schwarzenberg, and the monastery in Grünhain. All three are called by settlement.c,
// first for the streets, and later for the buildings.
//
// Towns follow their plan in layout.c (town_t): real streets, walls, rows of houses, church and market. The houses in a
// row are random, and each one is only built if there's enough space. There are two kinds:
//
// - With a wall: closed rows of houses, sheds behind them, and gardens along the wall, see place_house_row() and
//   place_wall_gardens().
// - Small towns without a wall: the burghers are also farmers, so each house has its own plot with a yard, a barn, a
//   garden and a fence, see place_plots().
//
// The order in towns_init() matters, because the first ones get the space: castle, wall, church, market and town hall,
// then the houses, and at last the graveyard and the gardens along the wall.
//
// The castle and the monastery are lists of parts with fixed positions, nothing checks if they overlap. The positions
// are in meters in a local coordinate system (frame_t), which is turned like the real building. So they can be read
// from a plan.
//
// towns_area() and towns_monastery_area() tell landcover.c what the ground looks like: worn, green, or a garden.
//
#include <string.h>
#include "world/impl/towns.h"
#include "world/heightmap.h"
#include "world/ground.h"
#include "procgen/building.h"
#include "world/impl/builder.h"
#include "world/impl/church.h"
#include "world/impl/coords.h"
#include "world/impl/ground_internal.h"
#include "world/impl/layout.h"
#include "world/impl/paths_internal.h"
#include "world/impl/settlement_internal.h"

#define MAX_LINE (64)
#define GATE_GAP (4.0f)         // half of the width of a gate
#define COTTAGE_DIST (21.0f)

// a line in world space
typedef struct { vec2_t points[MAX_LINE]; int num; } line_t;

// a local coordinate system: x is along the building, z is on the right side of it
typedef struct {
    vec2_t center, x, z;
    float yaw;
} frame_t;

// A building with a fixed position in a frame. 'turn' is its rotation there, 1 is half a turn.
typedef struct { building_type_t type; building_style_t style; float x, z, turn, w, d, h; } part_t;

// Converts a line from layout.c to world space.
static line_t make_line(const utm_line_t* line) {
    line_t res;
    res.num = line_from_utm(line, res.points, MAX_LINE);
    return res;
}

// Creates a local coordinate system, 'x' is the direction of its x axis.
static frame_t make_frame(vec2_t center, vec2_t x) {
    const vec2_t z = vec2(-x.y, x.x);
    return (frame_t){ .center = center, .x = x, .z = z, .yaw = yaw_from_dir(z) };
}

// From local coordinates to world space.
static vec2_t frame_pos(const frame_t* f, float x, float z) {
    return offset(f->center, f->x, x, f->z, z);
}

// The same for a whole line.
static line_t frame_line(const frame_t* f, const vec2_t* points, int num) {
    line_t res = { .num = num };
    for (int i = 0; i < num; i++) {
        res.points[i] = frame_pos(f, points[i].x, points[i].y);
    }
    return res;
}

// Distance to the border of a convex area, negative outside. The points must be clockwise on the map.
static float distance_inside(const line_t* border, vec2_t p) {
    float res = 1e6f;
    for (int i = 0; i < border->num - 1; i++) {
        const vec2_t a = border->points[i], dir = vm_normalize(vm_sub(border->points[i + 1], a)), d = vm_sub(p, a);
        res = fminf(res, dir.x * d.y - dir.y * d.x);
    }
    return res;
}

// Adds a list of buildings, without checking for free space. 'no_pad': the ground below them isn't leveled.
static void place_parts(const frame_t* f, const part_t* parts, int num, bool no_pad) {
    for (int i = 0; i < num; i++) {
        const part_t* p = &parts[i];
        builder_add(&(site_t){
            .pos = frame_pos(f, p->x, p->z), .yaw = f->yaw + p->turn * VECMATH_PI,
            .b = { .type = p->type, .style = p->style, .w = p->w, .d = p->d, .h = p->h },
            .no_pad = no_pad, .force = true,
        });
    }
}

// Adds a gate tower. 'out' is the direction to the outside, 'h' its height.
static void place_gate(vec2_t pos, vec2_t out, float h) {
    builder_add(&(site_t){
        .pos = pos, .yaw = yaw_from_dir(out),
        .b = { .type = BUILDING_GATE, .w = 8.5f, .d = 6.5f, .h = h },
        .no_pad = true, .force = true,
    });
}

// Levels a rectangle from a to b to the height 'h'. The original terrain is reached at the distance 'falloff' from it.
static void level_ground(vec2_t a, vec2_t b, float h, float radius, float falloff) {
    ground_add(&(ground_feature_t){
        .type = GROUND_PAD, .a = a, .b = b, .ha = h, .hb = h, .radius = radius, .falloff = falloff,
    });
}

// Digs a ditch along a line, or makes a bank when the height is positive.
static void dig(const vec2_t* points, int num, float height, float radius, float falloff) {
    for (int i = 0; i < num - 1; i++) {
        // short pieces, because overlapping ones would be too deep
        const vec2_t dir = vm_normalize(vm_sub(points[i + 1], points[i]));
        const float len = vm_distance(points[i], points[i + 1]);
        const float cut = fminf(0.5f * (radius + 0.5f * falloff), 0.4f * len);
        ground_add(&(ground_feature_t){
            .type = GROUND_DIG,
            .a = offset(points[i], dir, cut, dir, 0.0f), .b = offset(points[i + 1], dir, -cut, dir, 0.0f),
            .ha = height, .hb = height, .radius = radius, .falloff = falloff,
        });
    }
}

//=== the castle of Schwarzenberg ==============================================
// The castle in the 15th century. The lines are in its own coordinate system, in meters. The outer bailey is between
// the town and the castle, and a ditch separates it from the castle.
static const utm_t castle_center = { 343218, 5600710 };
static const vec2_t castle_dir = { 0.9744f, 0.2250f };
static const vec2_t castle_wall[] = {
    { -20, -3 }, { -27.7f, -1.6f }, { -28, 10.8f }, { 9, 13.7f }, { 19.3f, 15 }, { 28.3f, -2 }, { 20, -9 },
    { -1.7f, -15.3f }, { -17.7f, -15.2f }, { -19, -7.6f }, { -20, -3 },
};
// Open where the drawbridge starts. The north side is on the edge of the rock, below it is the way to the river.
static const vec2_t bailey_wall[] = {
    { -34, -9.3f }, { -33.3f, -13.6f }, { -28.4f, -21.6f }, { -30.7f, -28.5f }, { -56, -39 }, { -63.5f, -32 },
    { -70, -34 }, { -76, -14 }, { -76, 15 }, { -38.4f, 14.8f }, { -36, 1.7f }, { -35, -4.9f },
};
static const vec2_t castle_ditch[] = { { -22.5f, -24 }, { -27, -8 }, { -32, 1 }, { -33, 18 } };
#define CASTLE_GATE vec2(-19.5f, -5.3f)
#define BAILEY_GATE vec2(-76.0f, -8.0f)
#define BAILEY_NORTH_GATE vec2(-59.7f, -35.5f)
#define BAILEY_CORNER vec2(-70.0f, -34.0f)      // the wall of the town ends here

// the only real bridge of the town
static const utm_t stone_bridge = { 343468, 5600768 };

// The local coordinate system of the castle, x goes from the town to the castle.
static frame_t castle_frame(void) {
    return make_frame(coords_from_utm(castle_center), castle_dir);
}

// Height of the ground at the northern gate of the bailey. The rock is lower there than the yard.
static float north_gate_height(const frame_t* f) {
    const vec2_t p = frame_pos(f, -57.5f, -25.0f);
    return heightmap_sample(p.x, p.y) - 1.2f;
}

// Builds the castle and its outer bailey: first the ground is leveled and the ditch is dug, then the buildings, walls
// and gates are added, and at last the drawbridge between both parts.
static void init_castle(void) {
    const frame_t f = castle_frame();
    // both parts have the same height, because of the drawbridge
    const vec2_t c = frame_pos(&f, 2, 0), d = frame_pos(&f, -58, -3);
    const float h = 0.5f * (ground_height(c.x, c.y) + ground_height(d.x, d.y));
    level_ground(frame_pos(&f, -19, -1), frame_pos(&f, 22, 1), h, 13.5f, 9.0f);
    level_ground(frame_pos(&f, -72, -1), frame_pos(&f, -44, -3), h, 11.0f, 9.0f);
    level_ground(frame_pos(&f, -46, -7.5f), frame_pos(&f, -35, -7), h, 2.4f, 2.0f);
    level_ground(frame_pos(&f, -57.8f, -33.4f), frame_pos(&f, -61.6f, -37.6f), north_gate_height(&f), 3.6f, 5.0f);
    // from the yard down to the street
    const vec2_t street = frame_pos(&f, -93, -8);
    ground_add(&(ground_feature_t){
        .type = GROUND_PAD, .a = frame_pos(&f, -72, -7.5f), .b = street, .ha = h,
        .hb = heightmap_sample(street.x, street.y), .radius = 2.4f, .falloff = 4.0f,
    });
    // and to the northern gate
    ground_add(&(ground_feature_t){
        .type = GROUND_PAD, .a = frame_pos(&f, -56, -12), .b = frame_pos(&f, -57.6f, -32), .ha = h,
        .hb = north_gate_height(&f), .radius = 2.6f, .falloff = 5.0f,
    });
    const line_t ditch = frame_line(&f, castle_ditch, COUNTOF(castle_ditch));
    dig(ditch.points, ditch.num, -5.5f, 1.6f, 4.2f);
    static const part_t castle[] = {
        { BUILDING_KEEP, 0, -9, 4.8f, 0, 9.2f, 9.2f, 17.5f },
        // the hall in the east, and lower buildings around the court. They are parallel to the closest wall
        { BUILDING_HALL, 0, 18.2f, 3.6f, -0.655f, 16.4f, 9.5f, 9.5f },
        { BUILDING_HALL, STYLE_TIMBER, 1.8f, 9.0f, 0.975f, 11, 5.5f, 6 },
        { BUILDING_HALL, STYLE_TIMBER, -18.2f, 5.5f, 0.5f, 8.6f, 8, 6 },
        { BUILDING_HALL, STYLE_TIMBER, -12.4f, -11.2f, 0, 6.5f, 5, 5.5f },
        { BUILDING_WELL, 0, 4, -4, 0, 2.2f, 2.2f, 1 },
    };
    static const part_t bailey[] = {
        { BUILDING_HALL, STYLE_TIMBER, -65.7f, 5.5f, 0.5f, 17, 7.5f, 5.5f },
        { BUILDING_BARN, 0, -51, 9.5f, 1.0f, 17, 7, 3.6f },
        { BUILDING_BARN, 0, -39.5f, -21, 0, 11, 7, 3.4f },
        { BUILDING_SHED, 0, -45.5f, -29.0f, -0.05f, 9, 5.5f, 2.8f },
        { BUILDING_WELL, 0, -52, -1, 0, 2, 2, 1 },
        { BUILDING_CART, 0, -63, -15, 0.2f, 3.6f, 1.8f, 1.2f },
        { BUILDING_WOODPILE, 0, -45, 3.5f, 0, 5, 1.2f, 1.6f },
    };
    place_parts(&f, castle, COUNTOF(castle), true);
    place_parts(&f, bailey, COUNTOF(bailey), true);
    const vec2_t gate = frame_pos(&f, CASTLE_GATE.x, CASTLE_GATE.y);
    const vec2_t gates[2] = {
        frame_pos(&f, BAILEY_GATE.x, BAILEY_GATE.y), frame_pos(&f, BAILEY_NORTH_GATE.x, BAILEY_NORTH_GATE.y)
    };
    const line_t inner = frame_line(&f, castle_wall, COUNTOF(castle_wall));
    const line_t outer = frame_line(&f, bailey_wall, COUNTOF(bailey_wall));
    builder_wall(inner.points, inner.num, &(wall_t){
        .height = 5.5f, .thickness = 1.6f, .gaps = &gate, .num_gaps = 1, .gap = GATE_GAP,
    });
    builder_wall(outer.points, outer.num, &(wall_t){
        .height = 4.5f, .thickness = 1.3f, .gaps = gates, .num_gaps = 2, .gap = GATE_GAP,
    });
    const vec2_t west = vm_mul(f.x, -1.0f);
    place_gate(gate, west, 8.5f);
    place_gate(gates[0], west, 7.5f);
    place_gate(gates[1], offset(vec2(0, 0), f.x, -0.68f, f.z, -0.73f), 6.5f);
    // the drawbridge
    const vec2_t end = frame_pos(&f, -35.5f, -7.0f);
    const vec2_t dir = vm_normalize(vm_sub(gate, end)), mid = offset(end, dir, 7.2f, dir, 0.0f);
    placed_building_t* bridge = builder_add(&(site_t){
        .pos = mid, .yaw = yaw_from_dir(vec2(-dir.y, dir.x)),
        .b = { .type = BUILDING_BRIDGE, .w = 14.0f, .d = 3.4f, .h = 1.0f, .drop = 5.0f },
        .no_pad = true, .force = true,
    });
    if (bridge) {
        const vec2_t a = offset(end, dir, -1.0f, dir, 0.0f), b = offset(gate, dir, 1.0f, dir, 0.0f);
        bridge->pos.y = fmaxf(ground_height(a.x, a.y), ground_height(b.x, b.y)) + 0.1f;
    }
}

//=== towns ====================================================================
// If this is Schwarzenberg, it's the first place in layout.c.
static bool has_castle(const place_plan_t* place) {
    return settlement_plan(0) == place;
}

// Adds the streets of a town. In Schwarzenberg, also the way through the bailey and down to the river. At the end, the
// area inside of the town wall is blocked, so that the roads which are added later only use the streets and gates.
void towns_init_streets(const place_plan_t* place) {
    const town_t* town = place->town;
    for (int i = 0; i < town->num_streets; i++) {
        line_t line = make_line(&town->streets[i].line);
        if (i == 0 && has_castle(place)) {
            // into the outer bailey
            const frame_t f = castle_frame();
            line.points[line.num++] = frame_pos(&f, BAILEY_GATE.x, BAILEY_GATE.y);
            line.points[line.num++] = frame_pos(&f, -56, -8);
            line.points[line.num++] = frame_pos(&f, -37, -7.2f);
        }
        paths_add_street(line.points, line.num, town->streets[i].width);
    }
    if (has_castle(place)) {
        // from the northern gate along the foot of the town wall, straight down the rock it would be too steep
        const frame_t f = castle_frame();
        const vec2_t p[] = {
            { -56, -8 }, { -56.6f, -20 }, { -57.4f, -31 }, BAILEY_NORTH_GATE, { -62.8f, -38.9f }, { -69, -39.6f },
            { -84, -34.8f }, { -105, -34.2f }, { -127.5f, -43.6f }, { -142, -49 }, { -159, -58.3f },
        };
        const line_t line = frame_line(&f, p, COUNTOF(p));
        paths_add_street(line.points, line.num, 2.2f);
        paths_stone_bridge(coords_from_utm(stone_bridge));
        paths_set_height(frame_pos(&f, BAILEY_NORTH_GATE.x, BAILEY_NORTH_GATE.y), north_gate_height(&f));
    }
    line_t border = { 0 };
    for (int i = 0; i < town->num_walls; i++) {
        const line_t wall = make_line(&town->walls[i]);
        memcpy(&border.points[border.num], wall.points, (size_t)(wall.num - 1) * sizeof(vec2_t));
        border.num += wall.num - 1;
    }
    if (border.num > 0) {
        paths_block(border.points, border.num);
    }
}

// Direction of the closest street, so that it goes straight through the gate.
static vec2_t street_dir(const town_t* town, vec2_t pos) {
    float best = 1e6f;
    vec2_t res = vec2(1, 0);
    for (int i = 0; i < town->num_streets; i++) {
        const line_t line = make_line(&town->streets[i].line);
        const float s = line_closest(line.points, line.num, pos);
        const float d = vm_distance(line_at(line.points, line.num, s, 0), pos);
        if (d < best) {
            best = d;
            const vec2_t a = line_at(line.points, line.num, s - 5.0f, 0);
            const vec2_t b = line_at(line.points, line.num, s + 5.0f, 0);
            res = vm_normalize(vm_sub(b, a));
        }
    }
    return res;
}

// Builds the wall of a town, with a gate where two of its parts meet, and a ditch with a bank outside. In
// Schwarzenberg, the wall starts at the corner of the bailey.
static void init_town_wall(const town_t* town, bool castle) {
    vec2_t gates[4];
    int num = 0;
    for (int i = 0; i < town->num_walls - 1 && num < COUNTOF(gates); i++) {
        const utm_line_t* line = &town->walls[i];
        gates[num++] = coords_from_utm(line->points[line->num - 1]);
    }
    for (int i = 0; i < town->num_walls; i++) {
        line_t line = make_line(&town->walls[i]);
        if (i == 0 && castle) {
            const frame_t f = castle_frame();
            line.points[0] = frame_pos(&f, BAILEY_CORNER.x, BAILEY_CORNER.y);
        }
        builder_wall(line.points, line.num, &(wall_t){
            .height = 4.5f, .thickness = 1.4f, .gaps = gates, .num_gaps = num, .gap = GATE_GAP,
        });
    }
    const vec2_t center = coords_from_utm(town->market);
    for (int i = 0; i < num; i++) {
        const vec2_t dir = street_dir(town, gates[i]);
        const bool flip = vm_dot(dir, vm_sub(gates[i], center)) < 0.0f;
        place_gate(gates[i], flip ? vm_mul(dir, -1.0f) : dir, 10.0f);
    }
    if (town->ditch.num > 0) {
        const line_t ditch = make_line(&town->ditch);
        dig(ditch.points, ditch.num, -2.6f, 1.2f, 3.0f);
        line_t bank = ditch;
        for (int i = 0; i < bank.num; i++) {
            const vec2_t a = ditch.points[i > 0 ? i - 1 : 0], b = ditch.points[i + 1 < ditch.num ? i + 1 : i];
            const vec2_t dir = vm_normalize(vm_sub(b, a));
            // the outside is on the right
            bank.points[i] = offset(ditch.points[i], dir, 0.0f, vec2(-dir.y, dir.x), 6.5f);
        }
        dig(bank.points, bank.num, 1.4f, 0.6f, 3.2f);
    }
}

// A closed row of houses, most of them with the gable to the street. Their sizes are random. Some have a dung heap in
// front or a shed behind them. Where there's no space, it goes on a bit further.
static void place_house_row(const house_row_t* row) {
    const line_t line = make_line(&row->line);
    for (int i = 0; i < line.num - 1; i++) {
        const vec2_t a = line.points[i], b = line.points[i + 1];
        const vec2_t dir = vm_normalize(vm_sub(b, a)), side = vec2(-dir.y, dir.x);
        const float length = vm_distance(a, b);
        float s = 0.0f;
        while (s < length - 3.0f) {
            float front = builder_rnd(6.5f, 9.0f), depth = row->depth * builder_rnd(0.88f, 1.12f);
            const float back = builder_rnd(0.0f, 0.5f);
            // Usually the gable is at the street. A house with its long side at the street is wider and not as deep.
            const bool wide = builder_rnd(0.0f, 1.0f) < 0.35f && s + front + 3.0f < length;
            front += wide ? builder_rnd(1.5f, 3.0f) : 0.0f;
            depth = wide ? fminf(depth, builder_rnd(8.0f, 9.5f)) : depth;
            const placed_building_t* h = builder_add(&(site_t){
                .pos = offset(a, dir, s + 0.5f * front, side, back + 0.5f * depth),
                .yaw = wide ? yaw_from_dir(vm_mul(side, -1.0f)) : atan2f(-side.y, side.x),
                .b = {
                    .type = BUILDING_TOWNHOUSE, .style = wide ? STYLE_PLAIN : STYLE_DEFAULT, .w = wide ? front : depth,
                    .d = wide ? depth : front, .h = builder_rnd(1.0f, 2.8f),
                },
                .margin = 0.05f, .road = 0.4f, .stream = 3.0f, .max_slope = 7.5f,
            });
            if (h && builder_rnd(0.0f, 1.0f) < 0.3f) {
                // also in a town there are dung heaps in front of the houses
                const float size = builder_rnd(1.5f, 2.2f), x = s + builder_rnd(0.25f, 0.4f) * front;
                const vec2_t p = offset(a, dir, x, side, back - 0.8f - 0.5f * size);
                builder_prop(BUILDING_DUNGHEAP, p, 0.0f, size, size, 0.6f);
            }
            if (h && builder_rnd(0.0f, 1.0f) < 0.4f) {
                // a small stable or barn behind the house
                builder_add(&(site_t){
                    .pos = offset(a, dir, s + 0.5f * front, side, depth + 5.5f), .yaw = yaw_from_dir(side),
                    .b = { .type = BUILDING_SHED, .w = 5.5f, .d = 4.0f, .h = 2.2f },
                    .margin = 0.4f, .road = 1.0f, .stream = 3.0f, .max_slope = 3.0f,
                });
            }
            s += h ? front + (builder_rnd(0.0f, 1.0f) < 0.18f ? builder_rnd(1.5f, 3.5f) : 0.15f) : 2.0f;
        }
    }
}

// A vegetable garden, smaller if there isn't enough space. 'dir' is where its gate is.
static bool place_vegetables(vec2_t pos, vec2_t dir, float w, float d) {
    for (int i = 0; i < 3; i++) {
        const float size = 1.0f - 0.18f * (float)i;
        if (builder_add(&(site_t){
            .pos = pos, .yaw = yaw_from_dir(dir) + builder_rnd(-0.07f, 0.07f),
            .b = { .type = BUILDING_GARDEN, .w = w * size, .d = d * size, .h = builder_rnd(0.85f, 1.05f) },
            .margin = 0.4f, .road = 1.2f, .stream = 2.0f, .max_slope = 2.4f,
        })) {
            return true;
        }
    }
    return false;
}

// True with this probability.
static bool chance(float p) {
    return builder_rnd(0.0f, 1.0f) < p;
}

// The house of a burgher who is also a farmer, with its yard and garden. 'pos' is in the middle of the front, and the
// result is the width of the house, or 0 if there is no space. 'dir' is along the street, 'side' away from it. 'width'
// is the one of the plot, and 'space' the largest depth of the house.
static float place_burgher(vec2_t pos, vec2_t dir, vec2_t side, float width, float space) {
    const bool wide = chance(0.38f);
    const float front = wide ? fminf(width, builder_rnd(10.0f, 14.0f)) : fminf(width, builder_rnd(6.8f, 8.6f));
    const float depth = wide ? fminf(space, builder_rnd(7.2f, 8.8f)) : fminf(space, builder_rnd(10.0f, 14.0f));
    // not even the fronts are in a straight line
    const float back = builder_rnd(0.0f, 1.9f), turn = builder_rnd(-0.07f, 0.07f);
    const placed_building_t* h = builder_add(&(site_t){
        .pos = offset(pos, dir, 0.0f, side, back + 0.5f * depth),
        .yaw = (wide ? yaw_from_dir(vm_mul(side, -1.0f)) : atan2f(-side.y, side.x)) + turn,
        .b = {
            .type = BUILDING_TOWNHOUSE, .style = wide ? STYLE_PLAIN : STYLE_DEFAULT, .simple = true,
            .w = wide ? front : depth, .d = wide ? depth : front, .h = chance(0.58f) ? 1.0f : 2.0f,
            .mirrored = wide && chance(0.5f),
        },
        .margin = 0.05f, .road = 0.4f, .stream = 3.0f, .max_slope = 5.0f,
    });
    if (!h) {
        return 0.0f;
    }
    if (chance(0.35f)) {
        const float size = builder_rnd(1.4f, 2.2f), x = (chance(0.5f) ? 0.3f : -0.3f) * front;
        builder_prop(BUILDING_DUNGHEAP, offset(pos, dir, x, side, back - 0.8f - 0.5f * size), 0.0f, size, size, 0.6f);
    }
    if (chance(0.3f)) {
        const float x = (chance(0.5f) ? 0.28f : -0.28f) * front;
        builder_prop(BUILDING_WOODPILE, offset(pos, dir, x, side, back - 0.8f), h->yaw, 2.4f, 0.9f, 1.3f);
    }
    // the stable or barn is behind the yard, along its back or at one side
    const float yard = back + depth + builder_rnd(3.0f, 6.0f);
    float end = yard;
    if (chance(0.75f)) {
        const bool barn = chance(0.45f), across = chance(0.5f);
        const float w = barn ? builder_rnd(8.0f, 11.0f) : builder_rnd(5.0f, 7.0f);
        const float d = barn ? builder_rnd(5.8f, 7.0f) : builder_rnd(3.8f, 4.6f);
        const vec2_t out = across ? dir : vm_mul(side, -1.0f);
        const float x = across ? -0.5f * width + 0.5f * d : builder_rnd(-0.15f, 0.15f) * width;
        const float z = yard + 0.5f * (across ? w : d);
        if (builder_add(&(site_t){
            .pos = offset(pos, dir, x, side, z), .yaw = yaw_from_dir(out) + builder_rnd(-0.1f, 0.1f),
            .b = {
                .type = barn ? BUILDING_BARN : BUILDING_SHED, .w = w, .d = d,
                .h = barn ? builder_rnd(2.6f, 3.2f) : builder_rnd(2.0f, 2.4f),
            },
            .margin = 0.3f, .road = 1.0f, .stream = 3.0f, .max_slope = 3.6f,
        })) {
            end = across ? yard + 0.4f * w : yard + d;
        }
    }
    if (chance(0.7f)) {
        const float w = fminf(width - 1.5f, builder_rnd(6.0f, 9.0f)), d = builder_rnd(4.0f, 6.0f);
        const vec2_t p = offset(pos, dir, builder_rnd(-1.0f, 1.0f), side, end + 2.0f + 0.5f * d);
        place_vegetables(p, vm_mul(side, -1.0f), w, d);
    }
    const int trees = (int)builder_rnd(0.6f, 3.4f);
    for (int i = 0; i < trees; i++) {
        const float x = builder_rnd(-0.45f, 0.45f) * width, z = builder_rnd(yard, yard + 20.0f);
        builder_tree(offset(pos, dir, x, side, z), builder_rnd(0.6f, 1.05f), true);
    }
    return front;
}

// Fence behind the gardens and between two neighbours, as in the drawing from 1630. 'corner' is the start of the plot
// at the street.
static void place_plot_fences(vec2_t corner, vec2_t dir, vec2_t side, float width, float depth) {
    const float len = 4.6f;
    const building_style_t style = chance(0.4f) ? STYLE_TIMBER : STYLE_DEFAULT;
    vec2_t p[12];
    int num = 0;
    for (float z = depth - 3.0f * len; z < depth - 0.1f; z += len) {
        p[num++] = offset(corner, dir, builder_rnd(-0.25f, 0.25f), side, z);
    }
    const int parts = clampi((int)(width / len + 0.5f), 1, COUNTOF(p) - num - 1);
    for (int i = 0; i <= parts; i++) {
        p[num++] = offset(corner, dir, width * (float)i / (float)parts, side, depth + builder_rnd(-0.4f, 0.4f));
    }
    builder_enclosure(p, num, &(enclosure_t){
        .type = BUILDING_FENCE, .style = style, .height = builder_rnd(1.0f, 1.25f), .thickness = 0.3f,
        .gate = offset(corner, dir, builder_rnd(0.3f, 0.7f) * width, side, depth), .gap = 0.9f,
    });
}

// A row in a small town without a wall. Each house has its own yard and garden, and the distances are different.
static void place_plots(const house_row_t* row) {
    const line_t line = make_line(&row->line);
    for (int i = 0; i < line.num - 1; i++) {
        const vec2_t a = line.points[i], b = line.points[i + 1];
        const vec2_t dir = vm_normalize(vm_sub(b, a)), side = vec2(-dir.y, dir.x);
        const float length = vm_distance(a, b);
        float s = 0.0f;
        while (s < length - 5.0f) {
            const float width = fminf(length - s, builder_rnd(8.5f, 14.5f));
            const vec2_t pos = offset(a, dir, s + 0.5f * width, side, 0.0f);
            // not in the middle of the market
            const bool empty = row->depth > 11.5f && chance(0.07f);
            const float front = empty ? 0.0f : place_burgher(pos, dir, side, width, row->depth);
            if (empty) {
                // the house burnt down, now there's a garden
                place_vegetables(offset(pos, dir, 0.0f, side, 4.5f), vm_mul(side, -1.0f), width - 1.5f, 6.0f);
                builder_tree(offset(pos, dir, 0.2f * width, side, 10.0f), 0.9f, true);
            }
            if (front > 0.0f || empty) {
                const float depth = row->depth + builder_rnd(17.0f, 23.0f);
                place_plot_fences(offset(a, dir, s, side, 0.0f), dir, side, width, depth);
            }
            // a narrow gap for the rain from the roofs, sometimes one for a cart
            s += (front > 0.0f ? 0.5f * (width + front) : (empty ? width : 2.0f)) +
                 (chance(0.28f) ? builder_rnd(2.6f, 4.2f) : builder_rnd(0.5f, 1.1f));
        }
    }
}

// Inside of the town wall, all the space between the houses and the wall is used: vegetable gardens, fruit trees and
// stacks of wood, in four rows along the wall. The ones without enough space are left out.
static void place_wall_gardens(const utm_line_t* wall) {
    const line_t line = make_line(wall);
    const float length = line_length(line.points, line.num);
    for (int row = 0; row < 4; row++) {
        for (float s = 4.0f; s < length - 3.0f; s += builder_rnd(4.0f, 6.5f)) {
            vec2_t dir;
            const vec2_t p = line_at(line.points, line.num, s, &dir), in = vec2(dir.y, -dir.x);
            const float w = builder_rnd(4.5f, 11.0f), d = builder_rnd(3.4f, 6.4f);
            const float away = 4.8f + 7.0f * (float)row + builder_rnd(-1.0f, 3.0f);
            const vec2_t pos = offset(p, dir, 0.0f, in, away);
            const float kind = builder_rnd(0.0f, 1.0f);
            if (kind < 0.42f) {
                place_vegetables(pos, in, w, d);
            } else if (kind < 0.86f) {
                builder_tree(pos, builder_rnd(0.6f, 0.95f), true);
            } else {
                builder_prop(BUILDING_WOODPILE, pos, yaw_from_dir(in), 2.8f, 1.0f, 1.4f);
            }
        }
    }
}

// The market: the main street is wider here, with a well and stalls. In small towns, most of the stalls are gone.
static void init_market(const town_t* town) {
    const line_t street = make_line(&town->streets[0].line);
    const float r = town->market_size, half = 1.1f * r;
    const vec2_t center = coords_from_utm(town->market);
    const float s = line_closest(street.points, street.num, center);
    vec2_t dir;
    line_at(street.points, street.num, s, &dir);
    const vec2_t a = offset(center, dir, -half, dir, 0.0f), b = offset(center, dir, half, dir, 0.0f);
    ground_add(&(ground_feature_t){
        .type = GROUND_ROAD, .a = a, .b = b, .ha = ground_height(a.x, a.y), .hb = ground_height(b.x, b.y),
        .radius = r, .falloff = 6.0f,
    });
    const frame_t f = make_frame(center, dir);
    // behind the last stalls
    const part_t well = { BUILDING_WELL, 0, half + 4.0f, 0.4f * r, 0, 2.6f, 2.6f, 1 };
    place_parts(&f, &well, 1, true);
    if (town->num_walls == 0) {
        // it's only full on a market day, the rest of the week a few boards are left
        for (int i = 0; i < 5; i++) {
            const bool right = i & 1, cart = i > 2;
            const part_t part = {
                cart ? BUILDING_CART : BUILDING_STALL, 0, -half + 5.0f * (float)i + builder_rnd(-1.2f, 1.2f),
                (right ? 1.0f : -1.0f) * builder_rnd(0.45f, 0.8f) * r, (right ? 1.0f : 0.0f) + builder_rnd(-0.1f, 0.1f),
                3.2f, cart ? 1.8f : 2.0f, 2.1f,
            };
            place_parts(&f, &part, 1, true);
        }
        return;
    }
    for (int i = 0; i < 9; i++) {
        const float x = -half + 5.2f * (float)(i % 5) + builder_rnd(-0.5f, 0.5f);
        const float z = (i < 5 ? -0.55f : 0.55f) * r + builder_rnd(-0.4f, 0.4f);
        const part_t stall = {
            i == 8 ? BUILDING_CART : BUILDING_STALL, 0, x, z, (i < 5 ? 0 : 1.0f) + builder_rnd(-0.03f, 0.03f),
            3.4f, 2.0f, 2.2f,
        };
        if (x < half + 1.0f) {
            place_parts(&f, &stall, 1, true);
        }
    }
}

// Builds a town: everything except for the streets, which already exist. See the start of this file for the order.
void towns_init(const place_plan_t* place) {
    const town_t* town = place->town;
    if (has_castle(place)) {
        init_castle();
    }
    init_town_wall(town, has_castle(place));
    const vec2_t church = coords_from_utm(town->church);
    // the entrance of the church is at the side of the closest street
    vec2_t street = place->pos;
    for (int i = 0; i < town->num_streets; i++) {
        const line_t line = make_line(&town->streets[i].line);
        const vec2_t p = line_at(line.points, line.num, line_closest(line.points, line.num, church), 0);
        street = vm_distance(p, church) < vm_distance(street, church) ? p : street;
    }
    church_add(&(church_t){
        .pos = church, .street = street, .size = town->church_size, .yard = town->churchyard,
        .tower = town->church_tower,
    });
    init_market(town);
    if (town->hall.e > 0) {
        const vec2_t d = town->hall_dir;
        builder_add(&(site_t){
            .pos = coords_from_utm(town->hall), .yaw = atan2f(-d.y, d.x),
            .b = { .type = BUILDING_HALL, .style = STYLE_TIMBER, .w = 13.0f, .d = 8.5f, .h = 6.4f },
            .force = true,
        });
    }
    const bool small = town->num_walls == 0;
    for (int i = 0; i < town->num_rows; i++) {
        if (small) {
            place_plots(&town->rows[i]);
        } else {
            place_house_row(&town->rows[i]);
        }
    }
    for (int i = 0; i < town->num_streets; i++) {
        if (town->streets[i].cottages) {
            const line_t line = make_line(&town->streets[i].line);
            builder_cottages(line.points, line.num, COTTAGE_DIST);
        }
    }
    // the houses at the streets are more important than its size
    church_add_graveyard();
    for (int i = 0; i < town->num_walls; i++) {
        place_wall_gardens(&town->walls[i]);
    }
}

// If a position is inside of the town wall. This also works for areas which aren't convex.
bool towns_is_inside(const town_t* town, vec2_t p) {
    bool res = false;
    for (int i = 0; i < town->num_walls; i++) {
        // the walls are connected, the last point of one is the first point of the next one
        const line_t line = make_line(&town->walls[i]);
        const line_t next = make_line(&town->walls[(i + 1) % town->num_walls]);
        for (int j = 0; j < line.num; j++) {
            const vec2_t a = line.points[j], b = j + 1 < line.num ? line.points[j + 1] : next.points[0];
            if ((a.y > p.y) != (b.y > p.y) && p.x < a.x + (b.x - a.x) * (p.y - a.y) / (b.y - a.y)) {
                res = !res;
            }
        }
    }
    return res;
}

// What the ground looks like at a position in a town. This depends on the distance to the rows of houses and to the
// streets with cottages: first the yards, then gardens, then a green. Inside of a wall, everything else is a garden.
town_area_t towns_area(const place_plan_t* place, vec2_t p, float spread) {
    const town_t* town = place->town;
    town_area_t res = towns_is_inside(town, p) ? TOWN_GARDEN : TOWN_OUTSIDE;
    for (int i = 0; i < town->num_rows; i++) {
        const line_t line = make_line(&town->rows[i].line);
        vec2_t dir;
        const vec2_t q = line_at(line.points, line.num, line_closest(line.points, line.num, p), &dir);
        const vec2_t d = vm_sub(p, q);
        // behind the front of the houses
        const float across = d.y * dir.x - d.x * dir.y, along = fabsf(vm_dot(d, dir));
        const float behind = across - town->rows[i].depth;
        if (across > -13.0f + spread && behind < 6.0f + spread && along < 7.0f + spread) {
            return TOWN_YARD;
        }
        if (across > -13.0f && behind < 24.0f + spread && along < 10.0f + spread) {
            res = TOWN_GARDEN;
        } else if (res == TOWN_OUTSIDE && vm_length(d) < 46.0f + 3.0f * spread) {
            res = TOWN_GREEN;
        }
    }
    for (int i = 0; i < town->num_streets; i++) {
        if (town->streets[i].cottages) {
            const line_t line = make_line(&town->streets[i].line);
            const vec2_t q = line_at(line.points, line.num, line_closest(line.points, line.num, p), 0);
            const float dist = vm_distance(p, q);
            if (dist < 9.0f + spread) {
                return TOWN_YARD;
            }
            res = dist < 30.0f + spread ? TOWN_GARDEN : res;
        }
    }
    return res;
}

//=== the monastery in Grünhain ================================================
// The entrance is in the west, a second wall with a gate tower separates the part of the monks in the east. Most of it
// follows the excavations, see "Grünhain monastery" in docs/spec/places.md.
static const utm_t monastery_center = { 345133, 5605317 };
static const vec2_t monastery_dir = { 0.9985f, -0.0550f };
#define MONASTERY_GATE vec2(-129.0f, -28.0f)
#define MONASTERY_TOWER vec2(-15.0f, -6.0f)
#define MONASTERY_CHURCH vec2(43.0f, -6.2f)     // where nave and transept meet
// the warmest place, on the slope below the northern wall
#define MONASTERY_HOPS vec2(4.0f, -35.0f)
#define MONASTERY_HOPS_SIZE vec2(19.0f, 15.0f)

// The local coordinate system of the monastery, x goes from its entrance to the east.
static frame_t monastery_frame(void) {
    return make_frame(coords_from_utm(monastery_center), monastery_dir);
}

// The one of the church and the cloister, it's turned by 4 degrees.
static frame_t convent_frame(const frame_t* f) {
    const vec2_t x = vec2(0.99756f, -0.06976f);
    return make_frame(frame_pos(f, MONASTERY_CHURCH.x, MONASTERY_CHURCH.y), offset(vec2(0, 0), f->x, x.x, f->z, x.y));
}

// What the ground looks like at a position in the monastery: the courts are worn, the hops have their own ground, and
// the rest is a garden.
town_area_t towns_monastery_area(vec2_t p, float spread) {
    const frame_t f = monastery_frame();
    const vec2_t d = vm_sub(p, f.center);
    if (vm_dot(d, d) > 170.0f * 170.0f) {
        return TOWN_OUTSIDE;
    }
    const line_t wall = make_line(layout_monastery_wall());
    if (distance_inside(&wall, p) < 0.0f) {
        return TOWN_OUTSIDE;
    }
    // carts and animals in the outer court, and everybody meets in front of the church
    const float x = vm_dot(d, f.x), z = vm_dot(d, f.z);
    const vec2_t h = vm_sub(vec2(x, z), MONASTERY_HOPS);
    if (fabsf(h.x) < 0.5f * MONASTERY_HOPS_SIZE.x + 1.5f && fabsf(h.y) < 0.5f * MONASTERY_HOPS_SIZE.y + 1.5f) {
        return TOWN_HOPS;
    }
    const bool court = x < -17.0f + spread && z > -7.0f + spread && z < 12.0f + spread;
    const bool entrance = vm_length(vec2(x + 110.0f, z + 20.0f)) < 15.0f + spread;
    const bool church = vm_length(vec2(x - 2.0f, z + 6.0f)) < 9.0f + spread;
    return court || entrance || church ? TOWN_YARD : TOWN_GARDEN;
}

// Adds the street through the outer court to the gate tower, and the small paths. New roads must go around the wall.
void towns_init_monastery_streets(void) {
    const frame_t f = monastery_frame();
    const vec2_t p[8] = {
        { -148, -33 }, MONASTERY_GATE, { -112, -25 }, { -97, -14 }, { -88, 0 }, { -60, 1 }, MONASTERY_TOWER,
        { 6, -4.5f }
    };
    line_t line = frame_line(&f, p, 8);
    paths_add_street(line.points, line.num, 3.6f);
    // small paths: to the cloister, around it to the infirmary, and to the gardens on the northern terrace
    static const struct { int num; vec2_t p[12]; } paths[] = {
        { 4, { { 5, -4.5f }, { 7.5f, 6 }, { 10.5f, 15.9f }, { 20.5f, 15.2f } } },
        { 9, {
            { 7.5f, 6 }, { 8, 22 }, { 11, 37 }, { 24, 40.5f }, { 54, 41.5f }, { 75, 36 }, { 83, 20 }, { 85, 4 },
            { 115, -3 }
        } },
        { 6, { { -28, -2 }, { -28, -25 }, { -60, -28.5f }, { -84, -29 }, { -98, -32 }, { -112, -27 } } },
    };
    for (int i = 0; i < COUNTOF(paths); i++) {
        line = frame_line(&f, paths[i].p, paths[i].num);
        paths_add_street(line.points, line.num, 1.5f);
    }
    line = make_line(layout_monastery_wall());
    paths_block(line.points, line.num);
}

// Builds the monastery: the church with the cloister on leveled ground, the other buildings, hops and trees, and at
// last both walls with their gates.
void towns_init_monastery(void) {
    const frame_t f = monastery_frame(), g = convent_frame(&f);
    // The halls end inside of each other where they meet, so that their roofs have no gap. The cloister is between the
    // nave and the three of them, its door in the west is at the passage through the western one.
    static const part_t convent[] = {
        { BUILDING_ABBEY, 0, 0, 0, 0, 66, 15, 13 },
        { BUILDING_CLOISTER, 0, -14.05f, 19.75f, 0, 20, 24.5f, 3.05f },
        { BUILDING_HALL, STYLE_PASSAGE, -28.3f, 24.5f, 0.5f, 34, 8.5f, 7 },
        { BUILDING_HALL, STYLE_RANGE, 0.75f, 28.25f, -0.5f, 34, 9.6f, 7.5f },
        { BUILDING_HALL, STYLE_RANGE, -13.8f, 36.3f, 0, 29, 8.6f, 6.8f },
        { BUILDING_HALL, STYLE_RANGE, 12.4f, 37.5f, 0, 23.3f, 7.5f, 6.4f },
        { BUILDING_WELL, 0, -14.05f, 17.0f, 0, 2.2f, 2.2f, 1 },
    };
    // The first ones are at the street from the west to the east.
    static const part_t others[] = {
        // the porter, and for guests and the poor
        { BUILDING_HALL, STYLE_TIMBER, -118, -36, 0.9f, 8.5f, 6.5f, 5.6f },
        { BUILDING_HALL, 0, -126, -4, 0.429f, 30, 9, 6.5f },
        { BUILDING_HALL, STYLE_TIMBER, -109, -9, 0, 12, 7, 5.6f },
        // outside, at the road to the town
        { BUILDING_SMITHY, 0, -150, -43, 0.25f, 10, 7, 2.6f },
        { BUILDING_BARN, 0, -97, -41, 0.02f, 22, 10.5f, 4.8f },
        { BUILDING_BARN, 0, -92, 18, 1.0f, 22, 10, 4.5f },
        // the long granary
        { BUILDING_BARN, 0, -71, -11.5f, -0.01f, 32, 11, 5.5f },
        { BUILDING_HALL, 0, -61, 21, 1.0f, 26, 10, 6 },
        { BUILDING_BREWHOUSE, 0, -30, 26, 1.0f, 22, 10, 5.4f },
        // west of the church, the use of this house isn't known: the abbot
        { BUILDING_HALL, 0, 0, 9, 0.5f, 13, 8.5f, 6.4f },
        // for the ill monks, away from the others and next to the herbs
        { BUILDING_HALL, 0, 104, -10, 0.5f, 20, 9, 6 },
        { BUILDING_GARDEN, STYLE_PLAIN, 117.5f, -12, 1.5f, 14, 14, 1.0f },
        { BUILDING_BEEHIVES, 0, 119, 2, 0, 4.4f, 0.9f, 1.9f },
        // vegetables: for the kitchen, and on the terrace behind the barns
        { BUILDING_GARDEN, 0, -1.5f, 25, 0.5f, 11, 8.5f, 0.95f },
        { BUILDING_GARDEN, 0, -1, 38, 0.5f, 11, 8.5f, 0.95f },
        { BUILDING_GARDEN, 0, -38, -34, 0, 17, 9, 0.95f },
        { BUILDING_GARDEN, 0, -57, -35.5f, 0, 17, 9, 0.95f },
        { BUILDING_GARDEN, 0, -76, -37, 0, 17, 9, 0.95f },
    };
    static const part_t props[] = {
        { BUILDING_BARRELS, 0, -25.5f, 19.6f, 1.0f, 4.4f, 1.0f, 1.2f },
        { BUILDING_BARRELS, 0, -37.5f, 18.8f, 1.0f, 3.6f, 2.2f, 1.2f },
        { BUILDING_CART, 0, -20.5f, 11, 0.15f, 3.2f, 1.7f, 1 },
        { BUILDING_WELL, 0, -30, 12.5f, 0, 2.2f, 2.2f, 1 },
        // the kettle and the oven need a lot of wood
        { BUILDING_WOODPILE, 0, -30, 35, 0, 7, 1.2f, 1.7f },
        { BUILDING_WOODPILE, 0, -38, 35.4f, 0, 6, 1.2f, 1.6f },
        { BUILDING_WOODPILE, 0, -45, 32, 0.5f, 5, 1.2f, 1.6f },
        { BUILDING_OVEN, 0, -44, 12, 1.0f, 3.2f, 3.4f, 2.2f },
        { BUILDING_WOODPILE, 0, -143.5f, -41, 0.25f, 4, 1.2f, 1.5f },
        { BUILDING_CART, 0, -104, -22, 0.6f, 3.2f, 1.7f, 1 },
        { BUILDING_CART, 0, -84, 7.5f, 1.02f, 3.4f, 1.8f, 1 },
        { BUILDING_DUNGHEAP, 0, -101, 9, 0.1f, 3.6f, 3, 1 },
        { BUILDING_DUNGHEAP, 0, -84, -44, 0.1f, 3, 2.6f, 0.9f },
        { BUILDING_HAYSTACK, 0, -77, 30, 0, 3, 3, 3 },
        { BUILDING_HAYSTACK, 0, -84, 29, 0, 2.6f, 2.6f, 2.6f },
        { BUILDING_WELL, 0, -112, 2, 0, 2, 2, 1 },
        { BUILDING_CROSS, STYLE_TIMBER, 90, -3.5f, 0.5f, 1.8f, 0.3f, 3.2f },
        { BUILDING_WOODPILE, 0, 104, 11.5f, 0, 4, 1.2f, 1.5f },
    };
    const vec2_t center = frame_pos(&g, -4, 12);
    level_ground(frame_pos(&g, -36, 16), frame_pos(&g, 36, 16), ground_height(center.x, center.y), 29.0f, 9.0f);
    place_parts(&g, convent, COUNTOF(convent), true);
    place_parts(&f, others, COUNTOF(others), false);
    const vec2_t hops = frame_pos(&f, MONASTERY_HOPS.x, MONASTERY_HOPS.y);
    builder_hops(hops, f.z, MONASTERY_HOPS_SIZE.x, MONASTERY_HOPS_SIZE.y);
    place_parts(&f, props, COUNTOF(props), true);
    // behind the choir, between fruit trees
    church_add_graves_of_monks(frame_pos(&f, 90, -13), f.yaw, 4.5f, 8.0f);
    for (int i = 0; i < 6; i++) {
        builder_tree(frame_pos(&f, 86.8f + 6.4f * (float)(i & 1), -20.0f + 6.5f * (float)(i / 2)), 0.8f, true);
    }
    // a linden in each court
    builder_tree(frame_pos(&f, -50, 9), 1.0f, false);
    builder_tree(frame_pos(&f, -2, -17), 0.85f, false);
    const line_t wall = make_line(layout_monastery_wall());
    for (int i = 0; i < 35; i++) {
        const vec2_t p = frame_pos(&f, 91.0f + 7.0f * (float)(i % 7), 8.0f + 7.0f * (float)(i / 7));
        // the wall is diagonal here
        if (distance_inside(&wall, p) > 4.0f) {
            builder_tree(p, builder_rnd(0.8f, 1.1f), true);
        }
    }
    const vec2_t gate = frame_pos(&f, MONASTERY_GATE.x, MONASTERY_GATE.y);
    builder_wall(wall.points, wall.num, &(wall_t){
        .height = 3.8f, .thickness = 1.1f, .style = STYLE_PLAIN, .gaps = &gate, .num_gaps = 1, .gap = GATE_GAP,
    });
    const vec2_t inner[4] = {
        frame_pos(&f, -15, -57), frame_pos(&f, -15, 8), frame_pos(&f, -12, 30), frame_pos(&f, -10, 48)
    };
    const vec2_t tower = frame_pos(&f, MONASTERY_TOWER.x, MONASTERY_TOWER.y);
    builder_wall(inner, 4, &(wall_t){
        .height = 3.4f, .thickness = 1.0f, .style = STYLE_PLAIN, .gaps = &tower, .num_gaps = 1, .gap = GATE_GAP,
    });
    // the western wall isn't at a right angle to the other ones
    place_gate(gate, offset(vec2(0, 0), f.x, -0.96f, f.z, -0.28f), 7.5f);
    place_gate(tower, vm_mul(f.x, -1.0f), 12.5f);
}
