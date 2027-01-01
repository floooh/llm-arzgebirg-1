// LLM maintained
//
// Builds everything which was made by people, from the plans of the places in layout.c. It decides what belongs to a
// place and roughly where. builder.c then checks if there's enough space for a building, so some of them are left out
// or tried again at another position. The large and special things have their own files: towns.c, farms.c, church.c and
// hammer.c.
//
// The steps, called by worldgen.c in this order:
//
// 1. settlement_init_places(): copies the plans, and converts their lines to world space. The line of a place is its
//    axis: the street of a village, or the vein of a mine.
// 2. settlement_init_streets() and settlement_init_road(): the streets of a place, and the roads between them. paths.c
//    finds their way over the terrain. The axis of a village is its real street from now on.
// 3. settlement_init_farmland(): divides the land around each place into strips, see below.
// 4. settlement_init_bridges() and settlement_init_buildings(): everything at a place, depending on its type.
// 5. settlement_init_landmarks() and settlement_init_kilns(): single things, most of them outside of the places. They
//    come last and use the space which is still free.
//
// The farm land is a grid with cells of 10 m. Each cell knows its place, and its position in the strips of this place:
// how far along the street, and how far away from it. A strip belongs to one farm. All strips on one side of a street
// are parallel and have the same curve, so the position along the street is enough to know the strip
// (farmland_strip()). landcover.c makes fields, gardens and hedges from this, and scatter.c puts small things into the
// fields. Where the land of two places overlaps, the closer one gets it.
//
// Random numbers start again for each place (builder_begin()), so a change at one place doesn't move the buildings of
// the others.
//
#include <assert.h>
#include <stdlib.h>
#include <string.h>
#include "world/settlement.h"
#include "world/impl/settlement_internal.h"
#include "world/world.h"
#include "world/heightmap.h"
#include "world/ground.h"
#include "world/streams.h"
#include "world/paths.h"
#include "procgen/building.h"
#include "world/impl/builder.h"
#include "world/impl/church.h"
#include "world/impl/coords.h"
#include "world/impl/farms.h"
#include "world/impl/ground_internal.h"
#include "world/impl/hammer.h"
#include "world/impl/layout.h"
#include "world/impl/paths_internal.h"
#include "world/impl/towns.h"
#include "base/noise.h"

#define MAX_PLACES (SETTLEMENT_MAX_PLACES)
#define MAX_AXIS (512)
#define MAX_LANDMARKS (32)
#define SHAFT_DIST (26.0f)          // between two pits of a mine
#define MAX_VEIN_PARTS (64)         // of all large mines together
#define VEIN_BORDER (17.0f)         // around the pits of a vein there are fewer trees
#define OLD_BEDS (3)                // in each strip of a deserted village
#define BANK_SHARE (0.7f)           // borders between two strips with a bank of stones
#define BANK_START (52.0f)          // distance to the street, behind the gardens
#define FARMLAND_SIZE (1024)
#define FARMLAND_CELL (WORLD_SIZE / FARMLAND_SIZE)
#define FARMLAND_DEPTH (430.0f)
#define TOWN_FARMLAND_DEPTH (330.0f)

// a cell of the farm land, see farmland_t for the values
typedef struct {
    float along, dist, across, depth;
    int8_t place, side;
    bool outside;               // next to the last strip, only for the interpolation
    vec2_t dir;
} farm_cell_t;

static struct {
    place_plan_t places[MAX_PLACES];
    place_t results[MAX_PLACES];
    int num_places;
    // street of a village, vein of a mine, ...
    struct { vec2_t points[MAX_AXIS]; int num; } axes[MAX_PLACES];
    farm_cell_t* farmland;
    float* street_dist;     // squared, only while the farmland is created
    int num_strips[MAX_PLACES];             // on each side of the street, 0 for towns
    struct { vec2_t a, b; float width; bool is_worked; } veins[MAX_VEIN_PARTS];     // straight parts of them
    int num_veins;
    struct { int place, first, num; } mines[MAX_PLACES];    // the ones with a large mining field, and their veins
    int num_mines;
    landmark_t landmarks[MAX_LANDMARKS];
    int num_landmarks;
} state;

//=== roads ====================================================================
// Sets the position of a place, also in the result for the other subsystems.
static void set_place_pos(int index, vec2_t pos) {
    place_plan_t* p = &state.places[index];
    p->pos = pos;
    state.results[index] = (place_t){ .name = p->name, .type = p->type, .pos = pos };
}

// Adds the straight parts of a vein to the list for settlement_mining().
static void add_vein(const vec2_t* axis, int num, float width, bool is_worked) {
    for (int i = 0; i < num - 1; i++) {
        assert(state.num_veins < MAX_VEIN_PARTS);
        state.veins[state.num_veins].a = axis[i];
        state.veins[state.num_veins].b = axis[i + 1];
        state.veins[state.num_veins].width = width;
        state.veins[state.num_veins++].is_worked = is_worked;
    }
}

// Remembers a mine with a large mining field, and its veins. Small mines only have pits beside each other.
static void init_mining(int place) {
    const place_plan_t* p = &state.places[place];
    if (p->type != PLACE_MINE || (p->fields == 0.0f && p->num_veins == 0)) {
        return;
    }
    const int first = state.num_veins;
    if (p->fields > 0.0f) {
        add_vein(state.axes[place].points, state.axes[place].num, p->fields, true);
    }
    for (int i = 0; i < p->num_veins; i++) {
        const vein_t* v = &p->veins[i];
        vec2_t axis[MAX_VEIN_PARTS];
        add_vein(axis, line_from_utm(&v->line, axis, COUNTOF(axis)), v->width + VEIN_BORDER, v->is_worked);
    }
    state.mines[state.num_mines].place = place;
    state.mines[state.num_mines].first = first;
    state.mines[state.num_mines++].num = state.num_veins - first;
}

// Prepares all places: their axis, and a first position. The one of a village changes when its street is known.
void settlement_init_places(void) {
    state.num_places = layout_num_places();
    assert(state.num_places <= MAX_PLACES);
    for (int i = 0; i < state.num_places; i++) {
        place_plan_t* p = &state.places[i];
        *p = *layout_place(i);
        vec2_t* axis = state.axes[i].points;
        state.axes[i].num = line_from_utm(&p->line, axis, MAX_AXIS);
        const vec2_t middle = line_at(axis, state.axes[i].num, 0.5f * line_length(axis, state.axes[i].num), 0);
        set_place_pos(i, p->type == PLACE_TOWN ? coords_from_utm(p->town->market) : middle);
        init_mining(i);
    }
}

// Creates the streets of a place. All streets are created before the first road, so that the roads use them.
void settlement_init_streets(int place) {
    static vec2_t points[PATHS_MAX_POINTS];
    place_plan_t* p = &state.places[place];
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
        set_place_pos(place, points[num / 2]);
    }
}

// Creates a road between the places. They are in the order of the table, the most important ones are first.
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
// A short name, because it's needed so often.
static float rnd(float lo, float hi) {
    return builder_rnd(lo, hi);
}

// From a point in the middle of a stream to the shore. The wheel of a mill must stand in the water, so this is the real
// shore and not the straight edge of the stream.
static float shore_dist(vec2_t p, vec2_t side) {
    float dist = 0.0f;
    while (dist < 20.0f && ground_info(p.x + side.x * dist, p.y + side.y * dist).shore < 0.0f) {
        dist += 0.1f;
    }
    return dist;
}

// Puts a mill at a stream, as close as possible to 'center'. Very small streams are only used when there's no larger
// one near. It tries positions up and down the stream, at both banks, until one is free. A hammer is a larger mill,
// with sheds and stacks of wood around it.
static void place_mill(vec2_t center, float max_dist, bool hammer) {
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
        // the wheel is here, and the wall stands right behind the shore
        const float wall = shore_dist(p[k].pos, side) + 0.5f;
        if (wall < MILL_WHEEL_DIST) {
            continue;
        }
        const vec2_t along = vec2(side.y, -side.x);
        placed_building_t* b = builder_add(&(site_t){
            .pos = offset(p[k].pos, along, -MILL_WHEEL_X * w, side, wall + 0.5f * d), .yaw = yaw_from_dir(side),
            .b = {
                .type = BUILDING_MILL, .style = hammer ? STYLE_TIMBER : STYLE_DEFAULT, .w = w, .d = d,
                .h = hammer ? 4.2f : 5.0f,
            },
            .road = 1.5f, .max_slope = 5.0f,
        });
        if (!b) {
            continue;
        }
        // the wheel needs to know where the water is
        b->building.drop = b->pos.y - p[k].level;
        if (hammer) {
            for (int j = 0; j < 14; j++) {
                const vec2_t q = offset(p[k].pos, dir, rnd(-60.0f, 60.0f), side, rnd(24.0f, 60.0f));
                const bool shed = j < 5;
                const float sw = shed ? rnd(9.0f, 14.0f) : rnd(3.0f, 6.0f);
                if (shed) {
                    builder_add(&(site_t){
                        .pos = q, .yaw = yaw_from_dir(side) + rnd(-0.3f, 0.3f),
                        .b = { .type = j == 0 ? BUILDING_FARMHOUSE : BUILDING_SHED, .w = sw, .d = 6.5f, .h = 2.8f },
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

// A fence along both sides of a village, or only the left one, between the gardens and the fields, against the animals.
static void place_village_fence(const vec2_t* axis, int num, int num_sides) {
    const float length = line_length(axis, num), step = 9.0f, dist = 43.0f;
    for (int i = 0; i < num_sides; i++) {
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
                    .pos = vm_lerp(prev, pos, 0.5f), .yaw = yaw_from_dir(vec2(-d.y / len, d.x / len)),
                    .b = { .type = BUILDING_FENCE, .style = STYLE_PLAIN, .w = len, .d = 0.3f, .h = 1.25f },
                    // the segments touch each other
                    .margin = -0.15f, .road = 0.4f, .stream = 1.0f, .max_slope = 6.0f, .no_pad = true,
                });
            }
            prev = pos;
        }
    }
}

// A village: church, mill and smithy get their place first, then the farms on both sides of the street share the rest,
// or the ones on its left side if the village has only one row.
// One of them is the large farm of the judge. The fences come last, and there's a cross at the end of the street.
static void init_village(const place_plan_t* place, const vec2_t* axis, int num) {
    const float length = line_length(axis, num);
    if (place->church.e > 0) {
        const vec2_t pos = coords_from_utm(place->church);
        church_add(&(church_t){
            .pos = pos, .street = line_at(axis, num, line_closest(axis, num, pos), 0),
            .size = place->church_size, .yard = place->churchyard, .fortified = place->churchyard > 0.0f,
        });
        church_add_graveyard();
    }
    place_mill(place->mill.e > 0 ? coords_from_utm(place->mill) : line_at(axis, num, 0.3f * length, 0), 160.0f, false);
    // some farms don't find enough space
    const int num_sides = place->sides == SIDES_BOTH ? 2 : 1;
    const float spacing = fmaxf(FARM_WIDTH, 0.925f * (float)num_sides * length / (float)place->farms);
    farms_add_smithy(axis, num, rnd(0.25f, 0.45f) * length);
    vec2_t dir;
    bool has_judge = false;
    for (int i = 0; i < num_sides; i++) {
        const float flip = i == 0 ? 1.0f : -1.0f;
        for (float s = 10.0f + 0.5f * spacing * (float)i; s < length;) {
            const float width = spacing * rnd(0.85f, 1.2f);
            const vec2_t p = line_at(axis, num, s, &dir);
            const bool judge = !has_judge && s > 0.45f * length;
            has_judge = has_judge || judge;
            farms_add(judge ? FARM_RICH : (rnd(0.0f, 1.0f) < 0.25f ? FARM_SMALL : FARM_DEFAULT), p, dir,
                vec2(dir.y * flip, -dir.x * flip), 0.92f * width);
            s += width;
        }
    }
    farms_add_yards();
    place_village_fence(axis, num, num_sides);
    const vec2_t end = line_at(axis, num, 2.0f, &dir);
    builder_prop(BUILDING_CROSS, offset(end, dir, 0.0f, vec2(dir.y, -dir.x), 4.0f), rnd(0.0f, 6.0f), 0.8f, 0.8f, 1.9f);
}

// The farm of the castle: buildings around a large yard, open to the path in the north. Their positions are fixed.
static void init_castle_farm(const place_plan_t* place) {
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
            .pos = vec2(place->pos.x + parts[i].x, place->pos.y + parts[i].z), .yaw = parts[i].turn * VECMATH_PI,
            .b = { .type = parts[i].type, .w = parts[i].w, .d = parts[i].d, .h = parts[i].h },
            .no_pad = i > 3, .force = true,
        });
    }
    for (int i = 0; i < 12; i++) {
        const float x = -21.0f + 8.0f * (float)(i % 6), z = 35.0f + 8.0f * (float)(i / 6);
        const vec2_t p = vec2(place->pos.x + x + rnd(-1.5f, 1.5f), place->pos.y + z + rnd(-1.5f, 1.5f));
        builder_tree(p, rnd(0.75f, 1.1f), true);
    }
}

//=== old farm land ============================================================
// Raises the ground along a line through the farm land, which goes away from the street in the direction of the strips.
// 'strip' is its position in strips, see farmland_strip(). 'lo' and 'hi' are the distances to the street where it
// starts and ends. 'border' is the bank of stones which it belongs to, or NO_BANK.
#define NO_BANK (-1)
static void add_field_line(int place, vec2_t start, float strip, int border, float lo, float hi, float height) {
    vec2_t p = start, prev = start;
    float prev_height = 0.0f;
    bool has_prev = false;
    for (int i = 0; i < 80; i++) {
        farmland_t f = settlement_farmland(p.x, p.y);
        if (f.place != place) {
            return;
        }
        // back to the line, see find_in_row() in scatter.c
        const float s = f.side > 0 ? 1.0f : -1.0f, d = (strip - farmland_strip(&f, p.x, p.y)) * FARM_WIDTH;
        if (fabsf(d) > 20.0f) {
            return;
        }
        p = vec2(p.x - s * f.dir.y * d, p.y + s * f.dir.x * d);
        if (f.across > hi) {
            return;
        }
        if (f.across > lo) {
            const float h = height * (border == NO_BANK ? 1.0f : farmland_bank(&f, border));
            if (has_prev && (h > 0.0f || prev_height > 0.0f)) {
                ground_add(&(ground_feature_t){
                    .type = GROUND_RIDGE, .a = prev, .b = p, .ha = prev_height, .hb = h, .radius = 0.3f,
                    .falloff = border == NO_BANK ? 7.2f : 2.6f,
                });
            }
            prev = p;
            prev_height = h;
            has_prev = true;
        }
        p = mad2(p, f.dir, 14.0f);
    }
}

// The stones from the fields are in long banks between the strips. In a deserted village the ground also has waves,
// because the fields were plowed in narrow beds, always towards the middle. This walks along both sides of the street,
// and starts a line where the next strip or bed begins.
static void add_field_lines(int place, const vec2_t* axis, int num) {
    const place_plan_t* plan = &state.places[place];
    const bool deserted = plan->type == PLACE_DESERTED;
    const int beds = deserted ? OLD_BEDS : 1;
    const float length = line_length(axis, num), reach = plan->fields > 0.0f ? plan->fields : FARMLAND_DEPTH;
    for (int k = -1; k <= 1; k += 2) {
        int last = INT32_MIN;
        for (float s = 0.0f; s < length; s += 1.0f) {
            vec2_t dir;
            const vec2_t p = line_at(axis, num, s, &dir);
            const vec2_t start = offset(p, dir, 0.0f, vec2(dir.y, -dir.x), 30.0f * (float)k);
            const farmland_t f = settlement_farmland(start.x, start.y);
            if (f.place != place) {
                continue;
            }
            const float strip = farmland_strip(&f, start.x, start.y);
            const int bed = (int)floorf(strip * (float)beds);
            if (last != INT32_MIN && bed != last) {
                const int line = bed > last ? bed : last;
                const float at = (float)line / (float)beds;
                if (line % beds == 0) {
                    add_field_line(place, start, at, line / beds, 26.0f, 0.95f * reach, 0.90f);
                }
                if (deserted) {
                    // the bed is between two furrows
                    const float len = reach * (0.55f + 0.25f * hash_float(hash2((int)floorf(at), k)));
                    add_field_line(place, start, at + 0.5f / (float)beds, NO_BANK, 48.0f, len, 0.55f);
                }
            }
            last = bed;
        }
    }
}

// How high the bank of stones is on a border between two strips, 0 to 1. The place, the side and the number of the
// border decide if there's one at all, and where it has gaps.
float farmland_bank(const farmland_t* farm, int border) {
    const place_plan_t* place = &state.places[farm->place];
    if (place->type == PLACE_DESERTED) {
        return smooth(24.0f, 27.0f, farm->across);
    }
    const uint32_t h = hash3(border, farm->place, farm->side + 89);
    if (place->type != PLACE_VILLAGE || hash_float(h) > BANK_SHARE) {
        return 0.0f;
    }
    // not in the yards and gardens, and it ends in the pasture behind the fields
    const float end = farm->depth * (0.55f + 0.30f * hash_float(hash_u32(h)));
    const float gaps = noise2((float)border * 5.3f + (float)farm->place, farm->across * 0.013f, 74);
    return smooth(BANK_START, BANK_START + 14.0f, farm->across) * smooth(end, end - 20.0f, farm->across) *
        smooth(-0.32f, -0.12f, gaps) * (0.65f + 0.35f * hash_float(hash_u32(h + 1)));
}

//=== deserted villages ========================================================
// Nobody lives here anymore: walls, wells and old fruit trees are left.
static void init_deserted(int place, const vec2_t* axis, int num) {
    const float length = line_length(axis, num);
    int index = 0;
    for (float s = 26.0f; s < length - 10.0f; s += rnd(32.0f, 46.0f), index++) {
        vec2_t dir;
        const vec2_t p = line_at(axis, num, s, &dir);
        const float flip = index % 2 == 0 ? 1.0f : -1.0f;
        const vec2_t side = vec2(dir.y * flip, -dir.x * flip);
        const float w = rnd(13.0f, 17.0f), d = rnd(7.5f, 9.0f), kind = rnd(0.0f, 1.0f);
        const placed_building_t* house = 0;
        float back = 0.0f;
        for (int i = 0; i < 4 && !house; i++) {
            back = rnd(9.0f, 14.0f) + 6.0f * (float)i;
            house = builder_add(&(site_t){
                .pos = offset(p, dir, 0.0f, side, back + 0.5f * d),
                .yaw = yaw_from_dir(vm_mul(side, -1.0f)) + rnd(-0.1f, 0.1f),
                .b = {
                    .type = BUILDING_RUIN, .style = kind < 0.75f ? STYLE_DEFAULT : STYLE_PLAIN, .w = w, .d = d,
                    .h = kind < 0.75f ? rnd(1.7f, 2.7f) : 0.55f,
                },
                .margin = 1.5f, .road = 2.0f, .stream = 3.0f, .max_slope = 4.8f,
            });
        }
        if (house && rnd(0.0f, 1.0f) < 0.65f) {
            // the barn was made of wood
            builder_add(&(site_t){
                .pos = offset(p, dir, rnd(-4.0f, 4.0f), side, back + d + 9.0f),
                .yaw = yaw_from_dir(dir) + rnd(-0.1f, 0.1f),
                .b = {
                    .type = BUILDING_RUIN, .style = STYLE_PLAIN, .w = rnd(7.0f, 8.5f), .d = rnd(11.0f, 14.0f),
                    .h = 0.5f,
                },
                .margin = 1.0f, .road = 2.0f, .stream = 3.0f, .max_slope = 4.5f,
            });
        }
        for (int i = 0; i < 6; i++) {
            const vec2_t q = offset(p, dir, rnd(-17.0f, 17.0f), side, rnd(back + 6.0f, 46.0f));
            builder_tree(q, rnd(0.85f, 1.25f), true);
        }
        if (rnd(0.0f, 1.0f) < 0.4f) {
            builder_prop(BUILDING_WELL, offset(p, dir, 0.6f * w, side, 9.0f), rnd(0.0f, 6.0f), 1.8f, 1.8f, 1.0f);
        }
    }
    add_field_lines(place, axis, num);
    vec2_t dir;
    const vec2_t end = line_at(axis, num, 2.0f, &dir);
    builder_prop(BUILDING_CROSS, offset(end, dir, 0.0f, vec2(dir.y, -dir.x), 4.0f), rnd(0.0f, 6.0f), 0.8f, 0.8f, 1.9f);
}

//=== mines ====================================================================
// a round area which is already used
typedef struct { vec2_t pos; float radius; } spot_t;

#define MAX_SPOTS (800)
// the large mining field while it's created, the axis is the vein
typedef struct {
    const vec2_t* axis;
    int num;
    float width;                // half of it
    spoil_t spoil;
    spot_t spots[MAX_SPOTS];    // everything which needs space, see take_spot()
    int num_spots;
} field_t;

// A heap of stones, or a pit when the height is negative.
static void add_spoil(vec2_t pos, float radius, float height, spoil_t type) {
    ground_add(&(ground_feature_t){
        .type = GROUND_SPOIL, .a = pos, .b = vec2(pos.x + rnd(-2.0f, 2.0f), pos.y + rnd(-2.0f, 2.0f)),
        .ha = height, .hb = height, .radius = 0.25f * radius, .falloff = 0.9f * radius, .spoil = type,
    });
}

// Direction in which the ground falls.
static vec2_t downhill(vec2_t p) {
    const vec3_t n = ground_normal(p.x, p.y, 12.0f);
    const vec2_t d = vec2(n.x, n.z);
    return vm_length(d) > 0.01f ? vm_normalize(d) : vec2(1.0f, 0.0f);
}

// A shaft: a heap of stones with the hut on top of it. The altar in Annaberg shows both kinds of huts, see
// docs/spec/places.md. Returns false if there's a road, a stream or a building in the way.
static bool place_shaft(vec2_t p, float radius, float height, spoil_t type) {
    const ground_info_t g = ground_info(p.x, p.y);
    if (g.road < 7.0f || g.stream < 6.0f || g.pad < 6.0f) {
        return false;
    }
    add_spoil(p, radius, height, type);
    const float kind = rnd(0.0f, 1.0f);
    const building_style_t style = kind < 0.38f ? STYLE_TIMBER : (kind < 0.70f ? STYLE_TOWER : STYLE_DEFAULT);
    const float w = style == STYLE_TOWER ? 4.8f : (style == STYLE_TIMBER ? 5.2f : 4.4f);
    const vec2_t down = downhill(p);
    builder_add(&(site_t){
        .pos = p, .yaw = yaw_from_dir(down) + rnd(-0.8f, 0.8f),
        .b = {
            .type = BUILDING_MINE, .style = style, .w = w, .d = style == STYLE_TIMBER ? 4.2f : w,
            .h = style == STYLE_TOWER ? 4.4f : 2.2f,
        },
        .margin = 0.4f, .force = true,
    });
    return true;
}

// Puts ore, wood and a cart around a shaft or a house of the miners, but not all of them everywhere. 'ore' is the style
// of BUILDING_ORE.
static void place_mine_props(vec2_t p, float dist, building_style_t ore) {
    static const struct { building_type_t type; float w, d, h, chance; } props[] = {
        { BUILDING_ORE, 3.6f, 3.0f, 1.3f, 0.75f }, { BUILDING_WOODPILE, 4.0f, 1.2f, 1.4f, 0.65f },
        { BUILDING_CART, 3.6f, 1.8f, 1.2f, 0.35f },
    };
    const float start = rnd(0.0f, 6.28f);
    for (int i = 0; i < COUNTOF(props); i++) {
        const float a = start + 2.1f * (float)i + rnd(-0.5f, 0.5f);
        if (rnd(0.0f, 1.0f) < props[i].chance) {
            builder_add(&(site_t){
                .pos = vec2(p.x + dist * cosf(a), p.y + dist * sinf(a)), .yaw = rnd(0.0f, 6.28f),
                .b = {
                    .type = props[i].type, .style = props[i].type == BUILDING_ORE ? ore : STYLE_DEFAULT,
                    .w = props[i].w, .d = props[i].d, .h = props[i].h,
                },
                .margin = 0.3f, .road = 0.4f, .stream = 1.0f, .max_slope = 1.5f, .no_pad = true,
            });
        }
    }
}

// A small mine, for small groups of miners: a few pits with their heaps in a row, some with a hut.
static void init_mine(const vec2_t* axis, int num) {
    const float length = line_length(axis, num);
    int index = 0;
    for (float s = 5.0f; s < length; s += SHAFT_DIST * rnd(0.7f, 1.3f), index++) {
        vec2_t dir;
        const vec2_t c = line_at(axis, num, s, &dir);
        const vec2_t side = vec2(dir.y, -dir.x);
        const vec2_t p = offset(c, dir, 0.0f, side, rnd(-16.0f, 16.0f));
        if (index % 2 == 0 && place_shaft(p, rnd(8.0f, 10.0f), rnd(1.2f, 2.0f), SPOIL_STONE)) {
            place_mine_props(p, 11.0f, STYLE_DEFAULT);
            continue;
        }
        const ground_info_t g = ground_info(p.x, p.y);
        if (g.road > 7.0f && g.stream > 6.0f && g.pad > 6.0f) {
            add_spoil(p, rnd(5.0f, 7.5f), rnd(-3.0f, -1.8f), SPOIL_STONE);
        }
        const vec2_t heap = offset(p, dir, rnd(-4.0f, 4.0f), side, rnd(0.0f, 1.0f) < 0.5f ? -10.0f : 10.0f);
        add_spoil(heap, rnd(6.0f, 9.0f), rnd(1.2f, 2.2f), SPOIL_STONE);
    }
}

// Distance to the closest vein of a large mine, divided by half of the width of its field. MINING_FAR if there's none
// near.
float settlement_mining(float x, float z) {
    float res = MINING_FAR;
    const vec2_t p = vec2(x, z);
    for (int i = 0; i < state.num_mines; i++) {
        if (vm_distancesq(p, state.places[state.mines[i].place].pos) > 1e6f) {
            continue;
        }
        for (int k = state.mines[i].first; k < state.mines[i].first + state.mines[i].num; k++) {
            const vec2_t a = state.veins[k].a, b = state.veins[k].b, d = vm_sub(b, a);
            const float t = sat(vm_dot(vm_sub(p, a), d) / fmaxf(vm_dot(d, d), 1e-3f));
            const float dist = vm_distance(p, vm_lerp(a, b, t)) / state.veins[k].width;
            res = fminf(res, state.veins[k].is_worked ? dist : fmaxf(dist, OLD_MINING));
        }
    }
    return res;
}

// Remembers an area as used, for find_spot().
static void take_spot(field_t* f, vec2_t pos, float radius) {
    if (f->num_spots < MAX_SPOTS) {
        f->spots[f->num_spots++] = (spot_t){ pos, radius };
    }
}

// If nothing else uses this area, 'part' is how much of both must stay free.
static bool is_spot_free(const field_t* f, vec2_t pos, float radius, float part) {
    for (int i = 0; i < f->num_spots; i++) {
        if (vm_distance(pos, f->spots[i].pos) < part * (radius + f->spots[i].radius)) {
            return false;
        }
    }
    return true;
}

// Looks for free space in the mining field, at random positions. 'lo' and 'hi' are distances to the vein like in
// settlement_mining(). Returns false if nothing was found.
static bool find_spot(field_t* f, float radius, float lo, float hi, vec2_t* pos) {
    const float length = line_length(f->axis, f->num);
    for (int i = 0; i < 80; i++) {
        vec2_t dir;
        const float s = rnd(-0.7f * f->width, length + 0.7f * f->width);
        const vec2_t c = line_at(f->axis, f->num, vm_clamp(s, 0.0f, length), &dir);
        // also behind the two ends
        const float over = s - vm_clamp(s, 0.0f, length);
        const vec2_t p = offset(c, dir, over, vec2(dir.y, -dir.x), rnd(-hi, hi) * f->width);
        const float m = settlement_mining(p.x, p.y) + 0.15f * noise2(p.x * 0.02f, p.y * 0.02f, 640);
        const ground_info_t g = ground_info(p.x, p.y);
        const bool is_free = m > lo && m < hi && g.road > fminf(0.55f * radius + 2.5f, 0.95f * GROUND_FAR) &&
                             g.stream > 10.0f && g.pad > fminf(radius, 0.95f * GROUND_FAR);
        if (is_free && is_spot_free(f, p, radius, 0.80f)) {
            *pos = p;
            return true;
        }
    }
    return false;
}

// A long and deep trench. The vein reaches the surface, so it was dug out from above. The stones are on both sides.
static void add_open_cut(field_t* f, float start, float length, spoil_t spoil) {
    vec2_t dir;
    const vec2_t a = line_at(f->axis, f->num, start, &dir), side = vec2(dir.y, -dir.x);
    const vec2_t b = offset(a, dir, length, side, rnd(-9.0f, 9.0f));
    const float depth = rnd(6.0f, 8.5f);
    ground_add(&(ground_feature_t){
        .type = GROUND_SPOIL, .a = a, .b = b, .ha = -depth, .hb = -0.75f * depth, .radius = 2.6f, .falloff = 8.5f,
        .spoil = spoil,
    });
    for (float t = -0.1f; t < 1.15f; t += 13.0f / length) {
        take_spot(f, vm_lerp(a, b, t), 11.0f);
        for (int k = -1; k <= 1; k += 2) {
            if (rnd(0.0f, 1.0f) < 0.75f) {
                const float r = rnd(8.0f, 12.0f);
                const vec2_t p = offset(vm_lerp(a, b, t), dir, 0.0f, side, (float)k * (11.0f + 0.75f * r));
                if (ground_info(p.x, p.y).road > 0.6f * r) {
                    add_spoil(p, r, rnd(1.8f, 3.6f), spoil);
                    take_spot(f, p, 0.8f * r);
                }
            }
        }
    }
}

// The mine at the Roter Berg was by far the largest one: a whole hill, dug up by many generations. But in 1450 only one
// or two hammers needed its ore. So most pits and heaps are old and overgrown, and only a small part is bare, see "The
// large mine" in docs/spec/places.md. The large things are placed first, because they need the most space: open cuts,
// large heaps, shafts, houses, and then small pits in the gaps.
static void init_mining_field(const place_plan_t* place, const vec2_t* axis, int num) {
    static field_t field;
    field = (field_t){ .axis = axis, .num = num, .width = place->fields, .spoil = SPOIL_RED };
    field_t* f = &field;
    const float length = line_length(axis, num);
    for (int i = 0; i < 3; i++) {
        add_open_cut(f, length * (0.04f + 0.34f * (float)i), rnd(48.0f, 65.0f), i == 2 ? SPOIL_OLD : f->spoil);
    }
    vec2_t p;
    // the largest heaps are at the lower side
    for (int i = 0; i < 7; i++) {
        const float r = rnd(19.0f, 27.0f);
        if (find_spot(f, r, i < 2 ? 0.2f : 0.4f, i < 2 ? 0.4f : 0.95f, &p)) {
            const vec2_t d = downhill(p);
            const spoil_t type = i < 2 ? f->spoil : SPOIL_OLD;
            add_spoil(p, r, rnd(5.0f, 7.5f), type);
            add_spoil(offset(p, d, 0.7f * r, vec2(d.y, -d.x), rnd(-6.0f, 6.0f)), 0.7f * r, rnd(1.8f, 3.0f), type);
            take_spot(f, p, r);
        }
    }
    for (int i = 0; i < 14; i++) {
        const float r = rnd(9.5f, 13.0f);
        if (find_spot(f, r + 1.0f, 0.0f, i < 10 ? 0.45f : 0.85f, &p) && place_shaft(p, r, rnd(2.4f, 4.0f), f->spoil)) {
            take_spot(f, p, r + 1.0f);
            place_mine_props(p, r + 1.0f, STYLE_DEFAULT);
        }
    }
    // the houses of the miners were made of wood
    for (int i = 0; i < 9; i++) {
        const bool house = i < 3;
        if (find_spot(f, 9.0f, 0.4f, 1.15f, &p)) {
            builder_add(&(site_t){
                .pos = p, .yaw = yaw_from_dir(downhill(p)) + rnd(-0.2f, 0.2f),
                .b = {
                    .type = house ? BUILDING_FARMHOUSE : BUILDING_SHED, .w = house ? rnd(8.5f, 10.5f) : 6.5f,
                    .d = house ? 6.0f : 4.6f, .h = 2.3f,
                },
                .margin = 0.8f, .road = 1.5f, .stream = 4.0f, .max_slope = 5.0f,
            });
            place_mine_props(p, 9.0f, STYLE_DEFAULT);
            take_spot(f, p, 9.0f);
        }
    }
    // Old pits next to each other became long trenches in the direction of the vein. Their stones are in long banks
    // beside them. Only a few are round, many small ones would look like holes in a cheese.
    for (int i = 0; i < 46; i++) {
        const float r = rnd(5.0f, 8.5f), len = i % 5 == 0 ? 0.0f : rnd(8.0f, 26.0f);
        if (!find_spot(f, r + 0.35f * len, 0.0f, 0.90f, &p)) {
            continue;
        }
        vec2_t dir;
        line_at(f->axis, f->num, line_closest(f->axis, f->num, p), &dir);
        const float turn = rnd(-0.35f, 0.35f);
        dir = vm_normalize(vec2(dir.x + turn * dir.y, dir.y - turn * dir.x));
        const vec2_t side = vec2(dir.y, -dir.x), a = offset(p, dir, -0.5f * len, side, 0.0f);
        const vec2_t b = offset(p, dir, 0.5f * len, side, 0.0f);
        const float depth = r * rnd(0.22f, 0.40f);
        const spoil_t spoil = settlement_mining(p.x, p.y) < 0.25f ? f->spoil : SPOIL_OLD;
        ground_add(&(ground_feature_t){
            .type = GROUND_SPOIL, .a = a, .b = b, .ha = -depth, .hb = -depth * rnd(0.4f, 1.0f), .radius = 0.2f * r,
            .falloff = 0.9f * r, .spoil = spoil,
        });
        take_spot(f, a, r);
        take_spot(f, b, r);
        const float down = vm_dot(downhill(p), side) > 0.0f ? 1.0f : -1.0f, w = r * rnd(0.9f, 1.4f);
        const vec2_t q0 = offset(a, dir, rnd(-3.0f, 3.0f), side, down * (0.9f * r + 0.6f * w));
        const vec2_t q1 = offset(b, dir, rnd(-3.0f, 3.0f), side, down * (0.9f * r + 0.6f * w));
        if (ground_info(q0.x, q0.y).road > w && ground_info(q1.x, q1.y).road > w) {
            ground_add(&(ground_feature_t){
                .type = GROUND_SPOIL, .a = q0, .b = q1, .ha = 0.6f * depth, .hb = 0.8f * depth, .radius = 0.2f * w,
                .falloff = 1.1f * w, .spoil = spoil,
            });
        }
    }
}

// A pit with a ring of stones around it, as they still look in the forests of today.
static void add_ring_pit(vec2_t pos, float r, float depth, spoil_t spoil) {
    const float ring = 0.35f * depth;
    ground_add(&(ground_feature_t){
        .type = GROUND_SPOIL, .a = pos, .b = pos, .ha = ring, .hb = ring, .radius = 0.9f * r, .falloff = 0.9f * r,
        .spoil = spoil,
    });
    ground_add(&(ground_feature_t){
        .type = GROUND_SPOIL, .a = pos, .b = pos, .ha = -depth - ring, .hb = -depth - ring, .radius = 0.1f * r,
        .falloff = 0.95f * r, .spoil = spoil,
    });
}

// A field where many small groups of miners dug one pit beside the other, along several veins. Each pit was given up
// when the water came in. A few shafts with huts are still in use, everything else is old. The positions of the veins
// are known, but not the ones of the single pits.
static void init_vein_field(const place_plan_t* place) {
    static field_t field;
    field.num_spots = 0;
    // the huts need the most space
    for (int i = 0; i < place->num_veins; i++) {
        const vein_t* v = &place->veins[i];
        vec2_t axis[MAX_VEIN_PARTS];
        const int num = line_from_utm(&v->line, axis, COUNTOF(axis));
        // waste rock lies everywhere between the pits, otherwise the ground would be as red as at the Roter Berg
        for (int k = 0; k < num - 1 && v->is_worked; k++) {
            ground_add(&(ground_feature_t){
                .type = GROUND_SPOIL, .a = axis[k], .b = axis[k + 1], .ha = 0.1f, .hb = 0.1f,
                .radius = 0.25f * (v->width + VEIN_BORDER), .falloff = 5.0f, .spoil = SPOIL_GREY,
            });
        }
        for (float s = rnd(8.0f, 20.0f); v->is_worked && s < line_length(axis, num); s += rnd(45.0f, 70.0f)) {
            vec2_t dir;
            const vec2_t c = line_at(axis, num, s, &dir);
            const vec2_t p = offset(c, dir, 0.0f, vec2(dir.y, -dir.x), rnd(-0.5f, 0.5f) * v->width);
            if (is_spot_free(&field, p, 9.0f, 1.0f) && place_shaft(p, 8.0f, rnd(1.1f, 1.7f), SPOIL_GREY)) {
                take_spot(&field, p, 9.0f);
                place_mine_props(p, 9.5f, STYLE_PLAIN);
            }
        }
    }
    for (int i = 0; i < place->num_veins; i++) {
        const vein_t* v = &place->veins[i];
        vec2_t axis[MAX_VEIN_PARTS];
        const int num = line_from_utm(&v->line, axis, COUNTOF(axis));
        const float length = line_length(axis, num);
        // enough attempts to fill the whole area
        const int tries = (int)(0.12f * (length + 2.0f * v->width) * (2.0f * v->width + 4.0f));
        for (int k = 0; k < tries; k++) {
            const float s = rnd(-v->width, length + v->width), over = s - vm_clamp(s, 0.0f, length);
            vec2_t dir;
            const vec2_t c = line_at(axis, num, s - over, &dir);
            // the ends are round
            const float half = sqrtf(fmaxf(v->width * v->width - over * over, 0.0f));
            const vec2_t p = offset(c, dir, over, vec2(dir.y, -dir.x), rnd(-half, half));
            const float r = rnd(2.4f, 4.3f);
            const ground_info_t g = ground_info(p.x, p.y);
            if (g.road > 2.0f * r && g.stream > 6.0f && g.pad > r && is_spot_free(&field, p, r, 1.05f)) {
                const bool is_new = v->is_worked && rnd(0.0f, 1.0f) < 0.45f;
                const float depth = r * (is_new ? rnd(0.40f, 0.55f) : rnd(0.30f, 0.46f));
                add_ring_pit(p, r, depth, is_new ? SPOIL_GREY : SPOIL_OLD);
                take_spot(&field, p, r);
            }
        }
    }
}

//=== charcoal =================================================================
// A charcoal kiln with the hut of the charcoal burners and stacks of wood. The place of a kiln was used again and
// again, so the ground is black. See "Charcoal" in docs/spec/places.md. Returns false if there's no space.
static bool place_kiln(vec2_t pos) {
    const float a = rnd(0.0f, 6.28f), size = rnd(7.8f, 9.0f), kind = rnd(0.0f, 1.0f);
    const placed_building_t* b = builder_add(&(site_t){
        .pos = pos, .yaw = a,
        .b = {
            .type = BUILDING_KILN, .style = kind < 0.72f ? STYLE_DEFAULT : STYLE_TIMBER, .w = size, .d = size,
            .h = 0.46f * size,
        },
        .margin = 3.0f, .road = 4.0f, .stream = 8.0f, .max_slope = 6.0f,
    });
    if (!b) {
        return false;
    }
    ground_add(&(ground_feature_t){
        .type = GROUND_SPOIL, .a = pos, .b = pos, .radius = 0.5f * size + 1.5f, .falloff = 7.5f, .spoil = SPOIL_COAL,
    });
    // they had to watch the fire day and night, so they lived next to it
    const vec2_t dir = vec2(cosf(a), sinf(a)), side = vec2(dir.y, -dir.x);
    builder_add(&(site_t){
        .pos = offset(pos, dir, size + 1.5f, side, rnd(-3.0f, 3.0f)), .yaw = yaw_from_dir(vm_mul(dir, -1.0f)),
        .b = { .type = BUILDING_CONE_HUT, .w = 4.2f, .d = 4.2f, .h = 3.7f },
        .margin = 0.5f, .road = 1.5f, .stream = 3.0f, .max_slope = 4.0f,
    });
    for (int i = 0; i < 3; i++) {
        const vec2_t p = offset(pos, dir, -5.0f + 5.0f * (float)i, side, size - 0.5f + rnd(0.0f, 1.5f));
        builder_prop(BUILDING_WOODPILE, p, yaw_from_dir(side) + rnd(-0.15f, 0.15f), 4.2f, 1.1f, 1.5f);
    }
    return true;
}

//=== landmarks ================================================================
// The closest point of a stream which is at least this wide.
static vec2_t closest_water(vec2_t pos, float min_width) {
    const stream_point_t* p = streams_points();
    float best = 1e30f;
    vec2_t res = pos;
    for (int i = 0; i < streams_num_points(); i++) {
        const float d = vm_distance(p[i].pos, pos);
        if (d < best && p[i].width >= min_width) {
            best = d;
            res = p[i].pos;
        }
    }
    return res;
}

// Adds a building at this position, or at the next one with enough space, on a spiral around it. Returns where it is.
static vec2_t place_landmark(const site_t* site, vec2_t pos) {
    for (int i = 0; i < 60; i++) {
        const float a = 2.4f * (float)i, r = 4.0f * sqrtf((float)i);
        site_t s = *site;
        s.pos = vec2(pos.x + r * cosf(a), pos.y + r * sinf(a));
        if (builder_add(&s)) {
            return s.pos;
        }
    }
    return pos;
}

// Gallows, wheels, and a place for the court, on the highest point. The town and the roads in the east can see them,
// see clear_view() in landcover.c.
static void place_court(vec2_t pos) {
    const float yaw = 1.75f;
    const placed_building_t* gallows = builder_add(&(site_t){
        .pos = pos, .yaw = yaw,
        .b = { .type = BUILDING_GALLOWS, .w = 4.8f, .d = 4.6f, .h = 4.3f },
        .margin = 2.0f, .no_pad = true, .force = true,
    });
    if (!gallows) {
        return;
    }
    static const vec3_t wheels[] = { { -6.5f, 4.1f, -2.5f }, { 7.2f, 3.5f, -4.0f } };
    for (int i = 0; i < COUNTOF(wheels); i++) {
        const vec2_t p = placed_to_world(gallows, wheels[i].x, wheels[i].z);
        builder_add(&(site_t){
            .pos = p, .yaw = 2.0f * (float)i,
            .b = { .type = BUILDING_GALLOWS, .style = STYLE_TIMBER, .w = 1.35f, .d = 1.35f, .h = wheels[i].y },
            .margin = 0.5f, .no_pad = true, .force = true,
        });
    }
    const vec2_t court = placed_to_world(gallows, 1.5f, 13.0f);
    builder_add(&(site_t){
        .pos = court, .yaw = yaw + VECMATH_PI,
        .b = { .type = BUILDING_GALLOWS, .style = STYLE_PLAIN, .w = 4.3f, .d = 2.9f, .h = 0.8f },
        .margin = 1.0f, .no_pad = true, .force = true,
    });
}

// The closest bridge, or the position itself if none is near.
static vec2_t closest_bridge(vec2_t pos) {
    vec2_t res = pos;
    float best = 200.0f;
    for (int i = 0; i < paths_num_bridges(); i++) {
        const float dist = vm_distance(paths_bridge(i)->pos, pos);
        if (dist < best) {
            best = dist;
            res = paths_bridge(i)->pos;
        }
    }
    return res;
}

// Builds a landmark, depending on its type. If it needs a free place, water or a bridge, its position moves there, so
// that the symbol on the map is right.
static void init_landmark(landmark_t* l) {
    switch (l->type) {
        case LANDMARK_TREE:
            // 25 m high today
            builder_named_tree(l->pos, 1.25f, l->name);
            break;
        case LANDMARK_MONUMENT:
            l->pos = place_landmark(&(site_t){
                .yaw = 0.4f,
                .b = { .type = BUILDING_MONUMENT, .w = 1.3f, .d = 1.3f, .h = 2.9f },
                .margin = 1.0f, .road = 2.5f, .stream = 3.0f, .max_slope = 1.5f,
            }, l->pos);
            for (int i = 0; i < 4; i++) {
                const float a = 0.4f + 0.5f * VECMATH_PI * (float)i;
                builder_add(&(site_t){
                    .pos = vec2(l->pos.x + 1.9f * sinf(a), l->pos.y + 1.9f * cosf(a)), .yaw = a,
                    .b = { .type = BUILDING_FENCE, .style = STYLE_PLAIN, .w = 3.8f, .d = 0.2f, .h = 0.9f },
                    .no_pad = true, .force = true,
                });
            }
            break;
        case LANDMARK_CHAPEL:
            l->pos = place_landmark(&(site_t){
                .yaw = 0.15f,
                .b = { .type = BUILDING_RUIN, .style = STYLE_TOWER, .w = 19.0f, .d = 9.0f, .h = 5.6f },
                .margin = 1.0f, .road = 3.0f, .stream = 4.0f, .max_slope = 6.0f,
            }, l->pos);
            break;
        case LANDMARK_KILN:
            for (int i = 0; i < 80; i++) {
                const float a = 2.4f * (float)i, r = 5.0f * sqrtf((float)i);
                const vec2_t p = vec2(l->pos.x + r * cosf(a), l->pos.y + r * sinf(a));
                if (place_kiln(p)) {
                    l->pos = p;
                    break;
                }
            }
            break;
        case LANDMARK_SHAFT:
            for (int i = 0; i < 40; i++) {
                const float a = 2.4f * (float)i, r = 5.0f * sqrtf((float)i);
                const vec2_t p = vec2(l->pos.x + r * cosf(a), l->pos.y + r * sinf(a));
                if (place_shaft(p, 9.0f, 1.8f, SPOIL_STONE)) {
                    place_mine_props(p, 11.0f, STYLE_DEFAULT);
                    l->pos = p;
                    break;
                }
            }
            break;
        case LANDMARK_GALLOWS: place_court(l->pos); break;
        case LANDMARK_BRIDGE: l->pos = closest_bridge(l->pos); break;
        case LANDMARK_HEART:
            l->pos = closest_water(l->pos, 6.0f);
            builder_add(&(site_t){
                .pos = l->pos, .yaw = 0.7f,
                .b = { .type = BUILDING_HEART, .w = 2.6f, .d = 2.2f, .h = 1.7f },
                .no_pad = true, .force = true,
            });
            break;
        case LANDMARK_POOL: l->pos = closest_water(l->pos, 1.5f); break;
        case LANDMARK_LEGEND: break;
    }
}

// Creates all landmarks from the table in layout.c.
void settlement_init_landmarks(void) {
    builder_begin(hash_u32(77));
    state.num_landmarks = layout_num_landmarks();
    assert(state.num_landmarks <= MAX_LANDMARKS);
    for (int i = 0; i < state.num_landmarks; i++) {
        landmark_t* l = &state.landmarks[i];
        const landmark_plan_t* plan = layout_landmark(i);
        *l = (landmark_t){ .name = plan->name, .type = plan->type, .pos = coords_from_utm(plan->pos) };
        init_landmark(l);
    }
}

// Number of landmarks.
int settlement_num_landmarks(void) {
    return state.num_landmarks;
}

// One of the landmarks, with its final position.
const landmark_t* settlement_landmark(int index) {
    return &state.landmarks[index];
}

// Creates the kilns: one beside the large mine, and others in the forest, not too far away from a path. Removes the
// trees which are in the way of a building at the end, because no more buildings are added.
void settlement_init_kilns(void) {
    // today there are the remains of one beside the Roter Berg
    const place_plan_t* mine = 0;
    for (int i = 0; i < state.num_places; i++) {
        mine = state.places[i].type == PLACE_MINE && state.places[i].fields > 0.0f ? &state.places[i] : mine;
    }
    for (int i = 0; mine && i < 60; i++) {
        const float a = 2.4f * (float)i, r = (1.7f + 0.01f * (float)i) * mine->fields;
        const vec2_t p = vec2(mine->pos.x + r * cosf(a), mine->pos.y + r * sinf(a));
        if (settlement_mining(p.x, p.y) > 1.4f && place_kiln(p)) {
            break;
        }
    }
    const path_point_t* points = paths_points();
    for (int i = 0; i < paths_num(); i++) {
        const path_t* path = paths_get(i);
        for (int j = path->first + 40; j < path->first + path->num - 20; j += 90) {
            const vec2_t p = points[j].pos;
            const float a = rnd(0.0f, 6.28f), r = rnd(25.0f, 60.0f);
            const vec2_t pos = vec2(p.x + r * cosf(a), p.y + r * sinf(a));
            if (settlement_farmland(pos.x, pos.y).place < 0 && settlement_mining(pos.x, pos.y) > 1.3f) {
                place_kiln(pos);
            }
        }
    }
    // these were the last buildings
    builder_finish();
}

// Adds a building for each bridge which paths.c has found. This happens before all others, so that nothing is built
// there.
void settlement_init_bridges(void) {
    for (int i = 0; i < paths_num_bridges(); i++) {
        const bridge_t* br = paths_bridge(i);
        placed_building_t* b = builder_add(&(site_t){
            .pos = br->pos, .yaw = yaw_from_dir(vec2(-br->dir.y, br->dir.x)),
            .b = {
                .type = BUILDING_BRIDGE, .w = br->span, .d = br->width, .h = br->is_stone ? 0.25f : 1.0f,
                .style = br->is_stone ? STYLE_STONE : STYLE_DEFAULT, .drop = br->height - br->water,
                .mirrored = br->upstream < 0.0f,
            },
            .no_pad = true, .force = true,
        });
        if (b) {
            b->pos.y = br->height;
        }
    }
}

// Creates everything at a place, depending on its type.
void settlement_init_buildings(int place) {
    const place_plan_t* p = &state.places[place];
    const vec2_t* axis = state.axes[place].points;
    const int num = state.axes[place].num;
    builder_begin(hash_u32((uint32_t)place + 1000));
    switch (p->type) {
        case PLACE_TOWN:
            towns_init(p);
            if (p->mill.e > 0) {
                place_mill(coords_from_utm(p->mill), 160.0f, false);
            }
            break;
        case PLACE_VILLAGE:
            init_village(p, axis, num);
            add_field_lines(place, axis, num);
            break;
        case PLACE_MONASTERY: towns_init_monastery(); break;
        case PLACE_FARM: init_castle_farm(p); break;
        case PLACE_DESERTED: init_deserted(place, axis, num); break;
        case PLACE_HAMMER:
            if (settlement_is_estate(p)) {
                hammer_init(p);
            } else {
                place_mill(p->pos, 400.0f, true);
            }
            break;
        case PLACE_MINE:
            if (p->fields > 0.0f) {
                init_mining_field(p, axis, num);
            } else if (p->num_veins > 0) {
                init_vein_field(p);
            } else {
                init_mine(axis, num);
            }
            break;
        case PLACE_MOUNTAIN: break;
    }
}

//=== farm land ================================================================
// Row or column of the farm land for a coordinate.
static int farmland_index(float v) {
    return clampi((int)((v + WORLD_HALF) / FARMLAND_CELL), 0, FARMLAND_SIZE - 1);
}

// Center of a cell of the farm land, for a row or a column.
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

// Turns the street into a simple function: for each position along its general direction, how far it is away from the
// straight line. Small bends are averaged, the strips don't follow them.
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

// This function at any position, interpolated.
static float street_at(const strips_t* s, float u) {
    const float x = vm_clamp((u - s->first) / STREET_STEP - 0.5f, 0.0f, (float)(s->num_street - 1));
    const int i = (int)x, k = i + 1 < s->num_street ? i + 1 : i;
    return mix(s->street[i], s->street[k], x - (float)i);
}

// How much the strips on one side ('side' is -1 or 1) turn along the street with the distance. The farmers divided the
// land from the valley to the ridge, so the strips turn uphill.
static float find_lean(const strips_t* s, float side) {
    float along = 0.0f, away = 0.0f;
    for (int i = 0; i < s->num_street; i += 4) {
        const float u = s->first + (float)i * STREET_STEP, v = s->street[i] + side * 0.5f * s->reach;
        const vec2_t p = mad2(mad2(s->origin, s->u, u), s->v, v), du = vm_mul(s->u, 40.0f);
        const vec2_t dv = vm_mul(s->v, side * 0.4f * s->reach);
        along += (heightmap_sample(p.x + du.x, p.y + du.y) - heightmap_sample(p.x - du.x, p.y - du.y)) /
                 80.0f;
        away += (heightmap_sample(p.x + dv.x, p.y + dv.y) - heightmap_sample(p.x - dv.x, p.y - dv.y)) /
                (0.8f * s->reach);
    }
    const float lean = along / fmaxf(fabsf(away), 0.01f);
    // never completely straight
    const float least = hash2(s->seed, (int)side) & 1 ? 0.15f : -0.15f;
    return vm_clamp(fabsf(lean) < 0.15f ? least : lean, -0.45f, 0.45f);
}

// The curve of the strips: how far they have moved along the street at the distance 'v' from it. All strips on one side
// have the same curve.
static float bend(const strips_t* s, float v, int side) {
    const float t = fmaxf(v, 0.0f);
    return 0.5f * s->lean[side] * t * t / s->reach + 6.0f * noise2(0.006f * t, 0.5f, s->seed + side);
}

// Calculates the squared distance to the street for a part of the farm land, only where it's smaller than 'reach'. It
// goes through the segments of the street and the cells around them, this is faster than the other way round.
static void init_street_dist(const vec2_t* axis, int num, float reach, int x0, int x1, int z0, int z1) {
    float* res = state.street_dist;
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
}

// If this place has large fields of its own instead of strips: the farm of the castle, and a hammer with a farm.
bool settlement_is_estate(const place_plan_t* place) {
    return place->type == PLACE_FARM || (place->type == PLACE_HAMMER && place->fields > 0.0f);
}

// Adds the land around a place to the grid, 'k' is its index. This is done for each place one after the other, and a
// cell goes to the one with the closer street. Mines, mountains and the like have no farm land.
void settlement_init_farmland(int k) {
    if (k == 0) {
        state.farmland = malloc(FARMLAND_SIZE * FARMLAND_SIZE * sizeof(farm_cell_t));
        state.street_dist = malloc(FARMLAND_SIZE * FARMLAND_SIZE * sizeof(float));
        for (int i = 0; i < FARMLAND_SIZE * FARMLAND_SIZE; i++) {
            state.farmland[i] = (farm_cell_t){ .place = -1, .dist = FAR_AWAY };
        }
    }
    const vec2_t* axis = state.axes[k].points;
    const int num = state.axes[k].num;
    const place_plan_t* place = &state.places[k];
    if ((place->type > PLACE_DESERTED && !settlement_is_estate(place)) || num < 2) {
        return;
    }
    const bool village = place->type == PLACE_VILLAGE || place->type == PLACE_DESERTED;
    const float normal = place->type == PLACE_VILLAGE ? FARMLAND_DEPTH : TOWN_FARMLAND_DEPTH;
    // the fields of the castle are large blocks, not all of them are at the same distance
    const float size = place->fields > 0.0f ? place->fields : normal;
    strips_t s = {
        .origin = axis[0], .reach = settlement_is_estate(place) ? 1.6f * size : size, .seed = 900 + 2 * k,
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
    init_street_dist(axis, num, s.reach, x0, x1, z0, z1);
    for (int z = z0; z <= z1; z++) {
        for (int x = x0; x <= x1; x++) {
            const float dist = sqrtf(state.street_dist[z * FARMLAND_SIZE + x]);
            if (dist >= s.reach) {
                continue;
            }
            const vec2_t p = vm_sub(vec2(farmland_pos(x), farmland_pos(z)), s.origin);
            const float u = vm_dot(p, s.u), v = vm_dot(p, s.v), from_street = v - street_at(&s, u);
            const int side = from_street > 0.0f ? 1 : 0;
            if (side == 0 && place->sides == SIDES_LEFT) {
                continue;
            }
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

// Position in strips: the whole number is the strip, the rest the position in it. Both sides of the street are shifted
// by half a strip, so that the borders don't meet at the street. The noise makes them a bit irregular.
float farmland_strip(const farmland_t* farm, float x, float z) {
    return farm->along / FARM_WIDTH + (farm->side > 0 ? 0.5f : 0.0f) + 0.07f * noise2(x * 0.013f, z * 0.013f, 61);
}

// The farm land at a position, .place is -1 if there's none. The values are interpolated between the cells, but only if
// these are on the same side of the same street. Only until settlement_free_temp().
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

// Frees the farm land, it's only needed while the world is created.
void settlement_free_temp(void) {
    free(state.farmland);
    free(state.street_dist);
    state.street_dist = 0;
    state.farmland = 0;
}

// Number of places.
int settlement_num_places(void) {
    return state.num_places;
}

// One of the places: name, type and position.
const place_t* settlement_place(int index) {
    return &state.results[index];
}

bool settlement_in_wall(float x, float z) {
    return towns_is_inside(settlement_plan(0)->town, vec2(x, z));
}

// The plan of a place, with everything from layout.c.
const place_plan_t* settlement_plan(int index) {
    return &state.places[index];
}
