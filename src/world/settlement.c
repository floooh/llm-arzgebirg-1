// LLM maintained
#include <stdlib.h>
#include <string.h>
#include "world/settlement.h"
#include "world/paths.h"
#include "world/streams.h"
#include "world/ground.h"
#include "world/heightmap.h"
#include "base/noise.h"
#include "base/rng.h"

#define MAX_BUILDINGS (6000)
#define MAX_TREES (8000)
#define MAX_AXIS (512)
#define FARM_WIDTH (46.0f)          // distance between two farms on the same side of the street
#define FARMLAND_SIZE (1024)
#define FARMLAND_CELL (WORLD_SIZE / FARMLAND_SIZE)
#define FARMLAND_DEPTH (430.0f)
#define TOWN_FARMLAND_DEPTH (330.0f)

// Positions and streets follow the topographic map of GeoSN. The layout of the farms is made up.
static place_t places[] = {
    { "Schwarzenberg", PLACE_TOWN, 342.900f, 5600.775f, 343.245f, 5600.735f, 128.0f, 40.0f },
    { "Elterlein", PLACE_TOWN, 349.10f, 5605.10f, 349.20f, 5604.72f, 120.0f, 74.0f },
    { "Grünhain", PLACE_TOWN, 344.52f, 5605.52f, 344.86f, 5605.38f, 118.0f, 66.0f },
    { "Kloster Grünhain", PLACE_MONASTERY, 344.98f, 5605.31f, 345.24f, 5605.31f, 84.0f, 58.0f },
    { "Raschau", PLACE_VILLAGE, 345.78f, 5599.80f, 347.50f, 5600.18f,
      .e_bend = 346.35f, .n_bend = 5600.02f },
    { "Markersbach", PLACE_VILLAGE, 348.10f, 5600.42f, 349.32f, 5599.85f,
      .e_bend = 348.80f, .n_bend = 5600.28f },
    { "Grünstädtel", PLACE_VILLAGE, 345.08f, 5599.85f, 345.45f, 5598.95f,
      .e_bend = 345.36f, .n_bend = 5599.55f },
    { "Pöhla", PLACE_VILLAGE, 345.22f, 5598.12f, 344.79f, 5596.92f,
      .e_bend = 345.08f, .n_bend = 5597.55f },
    { "Rittersgrün", PLACE_VILLAGE, 343.02f, 5594.66f, 344.38f, 5593.55f,
      .e_bend = 343.65f, .n_bend = 5594.15f },
    { "Crandorf", PLACE_VILLAGE, 343.03f, 5598.30f, 343.13f, 5597.20f,
      .e_bend = 343.10f, .n_bend = 5597.75f },
    { "Breitenbrunn", PLACE_VILLAGE, 340.90f, 5593.66f, 341.92f, 5593.93f },
    { "Bermsgrün", PLACE_VILLAGE, 341.66f, 5598.42f, 342.27f, 5599.50f,
      .e_bend = 342.65f, .n_bend = 5598.95f, .fields = 480.0f },
    { "Lauter", PLACE_VILLAGE, 339.35f, 5603.50f, 340.62f, 5603.75f,
      .e_bend = 340.00f, .n_bend = 5603.35f },
    { "Beierfeld", PLACE_VILLAGE, 343.33f, 5602.80f, 343.85f, 5604.03f,
      .e_bend = 343.47f, .n_bend = 5603.65f },
    { "Bernsbach", PLACE_VILLAGE, 341.78f, 5604.52f, 342.80f, 5605.35f,
      .e_bend = 342.25f, .n_bend = 5605.10f },
    { "Sachsenfeld", PLACE_VILLAGE, 342.50f, 5602.22f, 343.38f, 5602.00f },
    { "Waschleithe", PLACE_VILLAGE, 346.32f, 5602.60f, 346.22f, 5603.78f,
      .e_bend = 346.45f, .n_bend = 5603.20f },
    { "Langenberg", PLACE_VILLAGE, 346.40f, 5601.36f, 347.45f, 5601.83f },
    { "Schwarzbach", PLACE_VILLAGE, 348.70f, 5602.72f, 348.72f, 5604.02f,
      .e_bend = 348.88f, .n_bend = 5603.35f },
    { "Oberscheibe", PLACE_VILLAGE, 350.45f, 5600.18f, 351.42f, 5600.36f },
    { "Hermannsdorf", PLACE_VILLAGE, 352.02f, 5606.12f, 352.80f, 5606.17f },
    { "Hammer Erla", PLACE_HAMMER, 343.08f, 5598.86f, 0, 0 },
    { "Pfeilhammer", PLACE_HAMMER, 344.94f, 5597.60f, 0, 0 },
    { "Hammer Mittweida", PLACE_HAMMER, 350.40f, 5598.30f, 0, 0 },
    { "Zeche Roter Berg", PLACE_MINE, 342.50f, 5597.28f, 0, 0 },
    { "Zeche am Graul", PLACE_MINE, 345.98f, 5601.38f, 0, 0 },
    { "Zeche Fürstenberg", PLACE_MINE, 345.88f, 5602.35f, 0, 0 },
    { "Zeche am Hemmberg", PLACE_MINE, 351.02f, 5595.30f, 0, 0 },
    { "Scheibenberg", PLACE_MOUNTAIN, 352.90f, 5600.62f, .fields = 160.0f },
    { "Spiegelwald", PLACE_MOUNTAIN, 343.66f, 5605.03f, .fields = 160.0f },
    { "Hoher Hahn", PLACE_MOUNTAIN, 341.5703f, 5598.9678f, .fields = 280.0f },
    { "Morgenleithe", PLACE_MOUNTAIN, 339.235f, 5599.50f, 0, 0 },
    { "Hohe Henne", PLACE_MOUNTAIN, 340.606f, 5598.89f, 0, 0 },
    { "Großer Hemmberg", PLACE_MOUNTAIN, 350.614f, 5595.29f, 0, 0 },
    { "Ochsenkopf", PLACE_MOUNTAIN, 344.948f, 5594.41f, 0, 0 },
    { "Schatzenstein", PLACE_MOUNTAIN, 347.416f, 5606.88f, 0, 0 },
    { "Katzenstein", PLACE_MOUNTAIN, 352.463f, 5593.29f, 0, 0 },
};

// roads between the places, or to the border of the map (without a name)
static const struct { const char* from; const char* to; float e, n; } roads[] = {
    { "Schwarzenberg", "Grünstädtel" }, { "Grünstädtel", "Raschau" }, { "Raschau", "Markersbach" },
    { "Schwarzenberg", "Sachsenfeld" }, { "Sachsenfeld", "Beierfeld" }, { "Beierfeld", "Grünhain" },
    { "Schwarzenberg", "Lauter" }, { "Lauter", 0, 339.02f, 5605.6f }, { "Markersbach", "Oberscheibe" },
    { "Oberscheibe", 0, 352.98f, 5600.9f }, { "Grünstädtel", "Pöhla" }, { "Pöhla", "Rittersgrün" },
    { "Rittersgrün", 0, 344.4f, 5593.02f }, { "Schwarzenberg", "Hammer Erla" }, { "Hammer Erla", "Breitenbrunn" },
    { "Hammer Erla", "Crandorf" }, { "Hammer Erla", "Bermsgrün" }, { "Grünhain", "Elterlein" },
    { "Grünhain", 0, 344.9f, 5606.98f }, { "Elterlein", "Hermannsdorf" }, { "Hermannsdorf", 0, 352.98f, 5606.2f },
    { "Bernsbach", "Beierfeld" }, { "Bernsbach", "Lauter" }, { "Raschau", "Langenberg" },
    { "Langenberg", "Waschleithe" }, { "Waschleithe", "Grünhain" }, { "Langenberg", "Schwarzbach" },
    { "Schwarzbach", "Elterlein" }, { "Elterlein", "Oberscheibe" }, { "Pöhla", "Pfeilhammer" },
    { "Markersbach", "Hammer Mittweida" }, { "Hammer Mittweida", 0, 351.6f, 5593.02f },
    { "Crandorf", "Zeche Roter Berg" }, { "Langenberg", "Zeche am Graul" }, { "Waschleithe", "Zeche Fürstenberg" },
    { "Hammer Mittweida", "Zeche am Hemmberg" }, { "Bernsbach", "Spiegelwald" }, { "Oberscheibe", "Scheibenberg" },
    { "Breitenbrunn", 0, 341.0f, 5593.02f }, { "Schwarzenberg", "Bermsgrün" },
};
#define NUM_PLACES COUNTOF(places)

typedef struct { float along, dist, depth; int8_t place, side; vec2_t dir; } farm_cell_t;
typedef struct { vec2_t pos; float yaw, hw, hd; } rect_t;

static struct {
    building_t buildings[MAX_BUILDINGS];
    int num_buildings;
    village_tree_t trees[MAX_TREES];
    int num_trees;
    struct { vec2_t points[MAX_AXIS]; int num; } axes[NUM_PLACES];
    farm_cell_t* farmland;
    int first_building;             // of the current place
    rng_t rng;
} state;

static int find_place(const char* name) {
    for (int i = 0; i < NUM_PLACES; i++) {
        if (0 == strcmp(places[i].name, name)) {
            return i;
        }
    }
    return 0;
}

static vec2_t place_end(const place_t* p) {
    return p->e1 > 0.0f ? world_from_utm(p->e1, p->n1) : p->pos;
}

//=== roads ====================================================================
void settlement_init_roads(int step) {
    static vec2_t points[PATHS_MAX_POINTS];
    if (step == 0) {
        for (int i = 0; i < NUM_PLACES; i++) {
            places[i].pos = world_from_utm(places[i].e0, places[i].n0);
        }
    }
    // first the streets of the villages, so that the roads use them
    for (int i = 0; i < NUM_PLACES && step == 0; i++) {
        place_t* p = &places[i];
        if (p->type == PLACE_VILLAGE) {
            path_desc_t desc = {
                .from = p->pos, .to = place_end(p), .width = 3.6f, .valley = 0.35f, .is_street = true
            };
            int num = 0;
            if (p->e_bend > 0.0f) {
                desc.to = world_from_utm(p->e_bend, p->n_bend);
                // the second part starts with the same point
                num = paths_find(&desc, points) - 1;
                desc.from = desc.to;
                desc.to = place_end(p);
            }
            num += paths_find(&desc, points + num);
            state.axes[i].num = num < MAX_AXIS ? num : MAX_AXIS;
            memcpy(state.axes[i].points, points, (size_t)state.axes[i].num * sizeof(vec2_t));
            p->pos = points[num / 2];
        } else if (p->type == PLACE_TOWN || p->type == PLACE_MONASTERY) {
            const vec2_t a = p->pos, b = place_end(p);
            for (int j = 0; j < 9; j++) {
                points[j] = vm_lerp(a, b, step01(j, 9));
            }
            state.axes[i].num = 9;
            memcpy(state.axes[i].points, points, 9 * sizeof(vec2_t));
            if (p->type == PLACE_TOWN) {
                paths_add(points, 9, 6.0f, true);
            }
            p->pos = points[4];
            if (p->type == PLACE_MONASTERY) {
                // the entrance is at the side of the town, the places are in this order in the table
                paths_block(p->pos, p->rx);
                const place_t* town = &places[i - 1];
                points[0] = place_end(town);
                points[1] = vm_lerp(points[0], a, 0.5f);
                points[2] = a;
                points[3] = vm_lerp(a, b, 0.16f);
                paths_add(points, 4, 3.6f, true);
            }
        }
    }
    for (int i = 0; i < COUNTOF(roads); i++) {
        if (i % SETTLEMENT_NUM_ROAD_STEPS != step) {
            continue;
        }
        const place_t* from = &places[find_place(roads[i].from)];
        const place_t* to = roads[i].to ? &places[find_place(roads[i].to)] : 0;
        const bool small = to && (to->type == PLACE_MINE || to->type == PLACE_MOUNTAIN);
        // the entrance to Schwarzenberg is in the west, the other sides of the rock are too steep
        const bool gate = from->type == PLACE_TOWN;
        const vec2_t target = to ? to->pos : world_from_utm(roads[i].e, roads[i].n);
        vec2_t start = from->pos;
        if (gate) {
            const vec2_t ends[2] = { world_from_utm(from->e0, from->n0), place_end(from) };
            const bool only_first = from == &places[0];
            start = only_first || vm_distancesq(ends[0], target) < vm_distancesq(ends[1], target) ? ends[0] : ends[1];
        }
        const path_desc_t desc = { .from = start, .to = target, .width = small ? 2.4f : 3.4f };
        paths_find(&desc, points);
    }
}

//=== buildings ================================================================
static float rnd(float lo, float hi) {
    return rng_range(&state.rng, lo, hi);
}

static uint32_t next_seed(void) {
    rng_float(&state.rng);
    return state.rng.state;
}

static vec2_t rect_corner(const rect_t* r, int i) {
    const float x = (i & 1) ? r->hw : -r->hw, z = (i & 2) ? r->hd : -r->hd;
    const float c = cosf(r->yaw), s = sinf(r->yaw);
    return vec2(r->pos.x + x * c + z * s, r->pos.y - x * s + z * c);
}

static bool separated(const rect_t* a, const rect_t* b) {
    const float c = cosf(a->yaw), s = sinf(a->yaw);
    float lo_x = 1e6f, hi_x = -1e6f, lo_z = 1e6f, hi_z = -1e6f;
    for (int i = 0; i < 4; i++) {
        const vec2_t d = vm_sub(rect_corner(b, i), a->pos);
        const float x = d.x * c - d.y * s, z = d.x * s + d.y * c;
        lo_x = fminf(lo_x, x);
        hi_x = fmaxf(hi_x, x);
        lo_z = fminf(lo_z, z);
        hi_z = fmaxf(hi_z, z);
    }
    return lo_x > a->hw || hi_x < -a->hw || lo_z > a->hd || hi_z < -a->hd;
}

static bool is_free(const rect_t* r) {
    for (int i = state.first_building; i < state.num_buildings; i++) {
        const building_t* b = &state.buildings[i];
        const vec2_t p = vec2(b->pos.x, b->pos.z);
        const float reach = r->hw + r->hd + 0.5f * (b->w + b->d);
        if (vm_distancesq(p, r->pos) > reach * reach) {
            continue;
        }
        const rect_t other = { .pos = p, .yaw = b->yaw, .hw = 0.5f * b->w, .hd = 0.5f * b->d };
        if (!separated(r, &other) && !separated(&other, r)) {
            return false;
        }
    }
    return true;
}

typedef struct {
    building_t b;           // without height
    float margin;           // free space around the building
    float road, stream;     // smallest distance
    float max_slope;        // height difference
    bool no_pad, force;
} site_t;

// returns 0 if there is no space
static building_t* add_building(const site_t* site) {
    const building_t* b = &site->b;
    const vec2_t pos = vec2(b->pos.x, b->pos.z);
    if (state.num_buildings == MAX_BUILDINGS || fabsf(pos.x) > WORLD_HALF - 60.0f ||
        fabsf(pos.y) > WORLD_HALF - 60.0f) {
        return 0;
    }
    const rect_t rect = {
        .pos = pos, .yaw = b->yaw, .hw = 0.5f * b->w + site->margin, .hd = 0.5f * b->d + site->margin
    };
    if (!site->force && !is_free(&rect)) {
        return 0;
    }
    float lo = 1e6f, hi = -1e6f, sum = 0.0f;
    for (int i = 0; i < 9; i++) {
        const vec2_t c = rect_corner(&rect, i & 3);
        const vec2_t e = rect_corner(&rect, (i + 1) & 3);
        const vec2_t p = i < 4 ? c : (i < 8 ? vm_lerp(c, e, 0.5f) : pos);
        const ground_info_t g = ground_info(p.x, p.y);
        if (!site->force && (g.road < site->road || g.stream < site->stream)) {
            return 0;
        }
        lo = fminf(lo, g.height);
        hi = fmaxf(hi, g.height);
        sum += g.height;
    }
    if (!site->force && hi - lo > site->max_slope) {
        return 0;
    }
    building_t* res = &state.buildings[state.num_buildings++];
    *res = *b;
    res->pos.y = sum / 9.0f;
    res->seed = next_seed();
    if (site->no_pad) {
        res->pos.y = ground_height(pos.x, pos.y);
        return res;
    }
    // the long side is the center line
    const bool wide = b->w >= b->d;
    const float half = 0.5f * (wide ? b->w : b->d), c = cosf(b->yaw), s = sinf(b->yaw);
    const vec2_t dir = wide ? vec2(c * half, -s * half) : vec2(s * half, c * half);
    ground_add(&(ground_feature_t){
        .type = GROUND_PAD,
        .a = vm_sub(pos, dir),
        .b = vm_add(pos, dir),
        .ha = res->pos.y,
        .hb = res->pos.y,
        .radius = 0.5f * (wide ? b->d : b->w) + 0.6f,
        .falloff = 5.0f,
    });
    return res;
}

static void add_tree(vec2_t pos, float scale, bool fruit) {
    const ground_info_t g = ground_info(pos.x, pos.y);
    if (state.num_trees < MAX_TREES && g.road > 1.5f && g.pad > 1.8f && g.stream > 1.0f) {
        state.trees[state.num_trees++] = (village_tree_t){ .pos = pos, .scale = scale, .fruit = fruit };
    }
}

static vec3_t flat(vec2_t p) {
    return vec3(p.x, 0.0f, p.y);
}

// so that the front (+z) looks into this direction
static float yaw_from_dir(vec2_t dir) {
    return atan2f(dir.x, dir.y);
}

// position on a polyline, 'dir' is optional
static vec2_t axis_at(const vec2_t* points, int num, float dist, vec2_t* dir) {
    for (int i = 0; i < num - 1; i++) {
        const float len = vm_distance(points[i], points[i + 1]);
        if (dist <= len || i == num - 2) {
            if (dir) {
                // not exactly the direction of this segment, to avoid sudden changes
                const vec2_t a = points[i > 0 ? i - 1 : 0], b = points[i + 2 < num ? i + 2 : num - 1];
                *dir = vm_normalize(vm_sub(b, a));
            }
            return vm_lerp(points[i], points[i + 1], len > 0.0f ? sat(dist / len) : 0.0f);
        }
        dist -= len;
    }
    return points[0];
}

static float axis_length(const vec2_t* points, int num) {
    float len = 0.0f;
    for (int i = 0; i < num - 1; i++) {
        len += vm_distance(points[i], points[i + 1]);
    }
    return len;
}

static vec2_t offset(vec2_t p, vec2_t dir, float along, vec2_t side, float across) {
    return vec2(p.x + dir.x * along + side.x * across, p.y + dir.y * along + side.y * across);
}

static void add_prop(building_type_t type, vec2_t pos, float yaw, float w, float d, float h) {
    add_building(&(site_t){
        .b = { .type = type, .pos = flat(pos), .yaw = yaw, .w = w, .d = d, .h = h },
        .margin = 0.3f, .road = 0.4f, .stream = 1.0f, .max_slope = 1.5f, .no_pad = true,
    });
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
        house = add_building(&(site_t){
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
        house = add_building(&(site_t){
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
    add_building(&(site_t){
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
        add_building(&(site_t){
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
        add_prop(
            BUILDING_WELL, offset(base, dir, along * 0.9f, side, rnd(3.0f, 7.0f)), rnd(0.0f, 6.0f), 1.8f, 1.8f, 1.0f
        );
    }
    if (rnd(0.0f, 1.0f) < 0.7f) {
        const vec2_t p = offset(base, dir, flip * -(0.5f * d + 1.3f), side, rnd(0.3f, 0.7f) * w);
        add_prop(BUILDING_WOODPILE, p, yaw_from_dir(dir), rnd(3.0f, 6.0f), 1.1f, 1.5f);
    }
    if (rnd(0.0f, 1.0f) < 0.4f) {
        add_prop(
            BUILDING_CART, offset(base, dir, along * 1.1f, side, rnd(8.0f, 12.0f)), rnd(0.0f, 6.0f), 3.6f, 1.8f, 1.2f
        );
    }
    // garden with a fence and fruit trees behind the buildings
    const float back = w + bd + 9.0f;
    for (int i = 0; i < 9; i++) {
        const float x = -14.0f + 9.0f * (float)(i % 3) + rnd(-2.0f, 2.0f),
                    z = back + 9.0f * (float)(i / 3) + rnd(-2.0f, 2.0f);
        if (rnd(0.0f, 1.0f) < 0.75f) {
            add_tree(offset(base, dir, flip * (x + 14.0f) - flip * 4.0f, side, z), rnd(0.75f, 1.15f), true);
        }
    }
    add_prop(BUILDING_FENCE, offset(base, dir, flip * 6.0f, side, back - 4.0f), yaw_from_dir(side), 28.0f, 0.3f, 1.1f);
    add_prop(BUILDING_FENCE, offset(base, dir, flip * -8.5f, side, back + 9.0f), yaw_from_dir(dir), 26.0f, 0.3f, 1.1f);
    if (rnd(0.0f, 1.0f) < 0.5f) {
        add_prop(BUILDING_HAYSTACK, offset(base, dir, flip * 20.0f, side, back + 3.0f), 0.0f, 3.4f, 3.4f, 3.4f);
    }
    if (rnd(0.0f, 1.0f) < 0.35f) {
        add_tree(offset(base, dir, flip * -9.0f, side, -2.0f), rnd(0.8f, 1.1f), false);
    }
}

static bool add_church(vec2_t street, vec2_t dir, vec2_t side, float size, float max_slope) {
    // the altar is in the east
    for (int i = 0; i < 12; i++) {
        const float across = (i % 2 == 0 ? 1.0f : -1.0f) * (24.0f * size + 4.0f * (float)(i / 2));
        const vec2_t p = offset(street, dir, 6.0f * (float)(i / 4), side, across);
        const building_t* b = add_building(&(site_t){
            .b = { .type = BUILDING_CHURCH,
                   .pos = flat(p),
                   .yaw = rnd(-0.12f, 0.12f),
                   .w = 26.0f * size,
                   .d = 10.5f * size,
                   .h = 7.0f * size },
            .margin = 4.0f,
            .road = 2.0f,
            .stream = 6.0f,
            .max_slope = max_slope,
        });
        if (b) {
            for (int j = 0; j < 5; j++) {
                const float a = step_angle(j, 5) + 0.6f;
                add_tree(vec2(p.x + 24.0f * size * cosf(a), p.y + 17.0f * size * sinf(a)), rnd(1.0f, 1.3f), false);
            }
            return true;
        }
    }
    return false;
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
    for (int i = 0; i < 40 && best >= 0; i++) {
        // looks for a place in both directions, at both banks
        const int k = best + (i / 4) * ((i & 2) ? 1 : -1);
        if (k < 1 || k >= streams_num_points() - 1) {
            continue;
        }
        const vec2_t dir = vm_normalize(vm_sub(p[k + 1].pos, p[k - 1].pos));
        const float flip = (i & 1) ? 1.0f : -1.0f;
        const vec2_t side = vec2(dir.y * flip, -dir.x * flip);
        const float d = hammer ? 11.0f : 8.0f, w = hammer ? 17.0f : 12.0f;
        const building_t* b = add_building(&(site_t){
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
        state.buildings[state.num_buildings - 1].drop = b->pos.y - p[k].level;
        if (hammer) {
            for (int j = 0; j < 14; j++) {
                const vec2_t q = offset(p[k].pos, dir, rnd(-60.0f, 60.0f), side, rnd(24.0f, 60.0f));
                const bool shed = j < 5;
                const float sw = shed ? rnd(9.0f, 14.0f) : rnd(3.0f, 6.0f);
                if (shed) {
                    add_building(&(site_t){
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
                    add_prop(BUILDING_WOODPILE, q, rnd(0.0f, 6.0f), sw, 1.2f, 1.7f);
                }
            }
        }
        return;
    }
}

static void init_village(int index) {
    const vec2_t* axis = state.axes[index].points;
    const int num = state.axes[index].num;
    const float length = axis_length(axis, num);
    vec2_t dir;
    // the church is near the center, in a steep village it could need more leveling
    const float church_size = rnd(0.8f, 1.0f);
    bool church = length <= 500.0f;
    for (int i = 0; i < 26 && !church; i++) {
        const int k = i % 13;
        const float t = 0.5f + 0.03f * (float)((k + 1) / 2) * ((k & 1) ? 1.0f : -1.0f);
        const vec2_t p = axis_at(axis, num, t * length, &dir);
        church = add_church(p, dir, vec2(dir.y, -dir.x), church_size, i < 13 ? 5.0f : 7.5f);
    }
    add_mill(axis_at(axis, num, 0.3f * length, 0), 160.0f, false);
    for (int i = 0; i < 2; i++) {
        const float flip = i == 0 ? 1.0f : -1.0f;
        for (float s = 10.0f + 0.5f * FARM_WIDTH * (float)i; s < length; s += FARM_WIDTH * rnd(0.85f, 1.2f)) {
            const vec2_t p = axis_at(axis, num, s, &dir);
            if (rnd(0.0f, 1.0f) < 0.93f) {
                add_farm(p, dir, vec2(dir.y * flip, -dir.x * flip));
            }
        }
    }
    const vec2_t end = axis_at(axis, num, 2.0f, &dir);
    add_prop(BUILDING_CROSS, offset(end, dir, 0.0f, vec2(dir.y, -dir.x), 4.0f), rnd(0.0f, 6.0f), 0.8f, 0.8f, 1.9f);
}

//=== towns ====================================================================
typedef struct {
    vec2_t center, x, z;        // axes of the local coordinate system
    float rx, rz, yaw;
} frame_t;

static vec2_t frame_pos(const frame_t* f, float x, float z) {
    return offset(f->center, f->x, x, f->z, z);
}

static frame_t make_frame(int index) {
    const place_t* p = &places[index];
    const vec2_t a = world_from_utm(p->e0, p->n0), b = place_end(p);
    const vec2_t x = vm_normalize(vm_sub(b, a));
    // z is on the right side when looking along x, like for a building
    const vec2_t z = vec2(-x.y, x.x);
    return (frame_t){ .center = vm_lerp(a, b, 0.5f), .x = x, .z = z, .rx = p->rx, .rz = p->rz, .yaw = yaw_from_dir(z) };
}

static void add_wall_segment(vec2_t a, vec2_t b, float h) {
    const vec2_t mid = vm_lerp(a, b, 0.5f), dir = vm_normalize(vm_sub(b, a));
    const vec2_t out = vec2(-dir.y, dir.x);
    building_t* w = add_building(&(site_t){
        .b = { .type = BUILDING_WALL,
               .pos = flat(mid),
               .yaw = yaw_from_dir(out),
               .w = vm_distance(a, b) + 0.3f,
               .d = 1.5f,
               .h = h },
        .no_pad = true,
        .force = true,
    });
    if (w) {
        const float ha = ground_height(a.x, a.y), hb = ground_height(b.x, b.y);
        w->pos.y = 0.5f * (ha + hb);
        w->drop = hb - ha;
    }
}

// a wall along an ellipse with towers, and gates where it crosses a road
static void add_town_wall(const frame_t* f, float grow, float h) {
    const int num = 2 * (int)(0.05f * (f->rx + f->rz)) + 10;
    const float rx = f->rx + grow, rz = f->rz + grow;
    for (int i = 0; i < num; i++) {
        vec2_t p[2];
        for (int j = 0; j < 2; j++) {
            const float a = step_angle(i + j, num) + VECMATH_PI / (float)num;
            // between an ellipse and a rectangle
            const float c = cosf(a), s = sinf(a);
            const float k = powf(powf(fabsf(c), 2.7f) + powf(fabsf(s), 2.7f), -1.0f / 2.7f);
            p[j] = frame_pos(f, rx * c * k, rz * s * k);
        }
        // the first segment is at the end of the main street
        float gate = -1.0f;
        const float len = vm_distance(p[0], p[1]);
        for (float t = 0.0f; t <= 1.0f; t += 1.0f / len) {
            const vec2_t q = vm_lerp(p[0], p[1], t);
            if (ground_info(q.x, q.y).road < -1.0f) {
                gate = t;
                break;
            }
        }
        const vec2_t dir = vm_normalize(vm_sub(p[1], p[0]));
        const int subdiv = (int)(len / 7.0f) + 1;
        const vec2_t gp = vm_lerp(p[0], p[1], clampi((int)(gate * 100.0f) + 3, 12, 88) * 0.01f);
        for (int j = 0; j < subdiv; j++) {
            const vec2_t a = vm_lerp(p[0], p[1], (float)j / (float)subdiv),
                         b = vm_lerp(p[0], p[1], (float)(j + 1) / (float)subdiv);
            if (gate < 0.0f || vm_distance(vm_lerp(a, b, 0.5f), gp) > 5.5f) {
                add_wall_segment(a, b, h);
            }
        }
        if (gate >= 0.0f) {
            add_building(&(site_t){
                .b = { .type = BUILDING_GATE,
                       .pos = flat(gp),
                       .yaw = yaw_from_dir(vec2(-dir.y, dir.x)),
                       .w = 8.5f,
                       .d = 7.0f,
                       .h = 9.5f },
                .no_pad = true,
                .force = true,
            });
        }
        if (i % 2 == 0) {
            add_building(&(site_t){
                .b = { .type = BUILDING_TOWER,
                       .pos = flat(p[0]),
                       .yaw = yaw_from_dir(dir),
                       .w = 5.5f,
                       .d = 5.5f,
                       .h = h + 3.5f },
                .no_pad = true,
                .force = true,
            });
        }
    }
}

// closed rows of houses with the gables to the street
static void add_house_row(vec2_t a, vec2_t b, float setback) {
    const vec2_t dir = vm_normalize(vm_sub(b, a));
    const float length = vm_distance(a, b);
    for (int k = 0; k < 2; k++) {
        const float flip = k == 0 ? 1.0f : -1.0f;
        const vec2_t side = vec2(dir.y * flip, -dir.x * flip);
        float s = 1.0f;
        while (s < length) {
            const float front = rnd(6.5f, 9.5f), depth = rnd(10.0f, 14.0f);
            const vec2_t p =
                offset(vm_lerp(a, b, s / length), dir, 0.5f * front, side, setback + 0.5f * depth + rnd(0.0f, 0.5f));
            // the front is a gable, so the ridge is across the street
            const building_t* h = add_building(&(site_t){
                .b = {
                    .type = BUILDING_TOWNHOUSE, .pos = flat(p),
                    .yaw = yaw_from_dir(dir) + (flip > 0.0f ? 0.0f : VECMATH_PI),
                    .w = depth, .d = front, .h = rnd(1.0f, 2.99f),
                },
                .margin = 0.05f, .road = 0.5f, .stream = 3.0f, .max_slope = 6.0f,
            });
            s += h ? front + (rnd(0.0f, 1.0f) < 0.18f ? rnd(1.5f, 4.0f) : 0.15f) : 2.0f;
        }
    }
}

static void add_castle(vec2_t center, vec2_t dir) {
    // the rock is leveled
    const vec2_t side = vec2(-dir.y, dir.x);
    const float yaw = yaw_from_dir(side);
    const float top = ground_height(center.x, center.y) + 2.0f;
    ground_add(&(ground_feature_t){
        .type = GROUND_PAD, .a = offset(center, dir, -24.0f, side, 0.0f), .b = offset(center, dir, 24.0f, side, 0.0f),
        .ha = top, .hb = top, .radius = 17.0f, .falloff = 13.0f,
    });
    const site_t base = { .no_pad = true, .force = true };
    site_t s = base;
    s.b = (building_t){ .type = BUILDING_KEEP,
                        .pos = flat(offset(center, dir, 15.0f, side, -7.5f)),
                        .yaw = yaw,
                        .w = 10.0f,
                        .d = 10.0f,
                        .h = 24.0f };
    add_building(&s);
    s.b = (building_t){ .type = BUILDING_HALL,
                        .pos = flat(offset(center, dir, -3.0f, side, -10.5f)),
                        .yaw = yaw,
                        .w = 25.0f,
                        .d = 9.5f,
                        .h = 10.0f };
    add_building(&s);
    s.b = (building_t){ .type = BUILDING_HALL,
                        .pos = flat(offset(center, dir, 17.0f, side, 7.5f)),
                        .yaw = yaw + 0.5f * VECMATH_PI,
                        .w = 14.0f,
                        .d = 8.0f,
                        .h = 7.0f };
    add_building(&s);
    s.b = (building_t){ .type = BUILDING_WELL,
                        .pos = flat(offset(center, dir, 0.0f, side, 3.0f)),
                        .yaw = yaw,
                        .w = 2.2f,
                        .d = 2.2f,
                        .h = 1.0f };
    add_building(&s);
    const float x[7] = { -24.0f, 24.0f, 27.5f, 24.0f, -24.0f, -26.0f, -26.0f },
                z[7] = { -16.5f, -16.5f, 0.0f, 16.5f, 16.5f, 6.0f, -8.0f };
    for (int i = 0; i < 7; i++) {
        const int j = (i + 1) % 7;
        const vec2_t a = offset(center, dir, x[i], side, z[i]), b = offset(center, dir, x[j], side, z[j]);
        if (i != 5) {
            const int num = (int)(vm_distance(a, b) / 8.0f) + 1;
            for (int k = 0; k < num; k++) {
                add_wall_segment(
                    vm_lerp(a, b, (float)k / (float)num), vm_lerp(a, b, (float)(k + 1) / (float)num), 6.5f
                );
            }
        }
        if (i < 5) {
            s.b = (building_t){ .type = BUILDING_TOWER, .pos = flat(a), .yaw = yaw, .w = 6.0f, .d = 6.0f, .h = 10.0f };
            add_building(&s);
        }
    }
    s.b = (building_t){ .type = BUILDING_GATE,
                        .pos = flat(offset(center, dir, -26.0f, side, -1.0f)),
                        .yaw = yaw_from_dir(vm_mul(dir, -1.0f)),
                        .w = 9.0f,
                        .d = 7.0f,
                        .h = 9.0f };
    add_building(&s);
}

static void init_town(int index) {
    const frame_t f = make_frame(index);
    const bool main_town = index == 0;
    const float mx = main_town ? -34.0f : 0.0f;         // center of the market place
    const float mw = main_town ? 24.0f : 30.0f, md = main_town ? 11.0f : 17.0f;
    // the market is a wide street
    const vec2_t market[2] = { frame_pos(&f, mx - mw + md, 0.0f), frame_pos(&f, mx + mw - md, 0.0f) };
    const float ha = ground_height(market[0].x, market[0].y), hb = ground_height(market[1].x, market[1].y);
    ground_add(&(ground_feature_t){
        .type = GROUND_ROAD, .a = market[0], .b = market[1], .ha = ha, .hb = hb, .radius = md, .falloff = 6.0f,
    });
    if (main_town) {
        add_castle(frame_pos(&f, f.rx + 38.0f, 1.0f), f.x);
        // the church is between the market place and the castle
        const site_t church = {
            .b = { .type = BUILDING_CHURCH,
                   .pos = flat(frame_pos(&f, f.rx - 28.0f, 15.0f)),
                   .yaw = f.yaw,
                   .w = 30.0f,
                   .d = 11.5f,
                   .h = 8.5f },
            .force = true,
        };
        add_building(&church);
    } else {
        const site_t church = {
            .b = { .type = BUILDING_CHURCH,
                   .pos = flat(frame_pos(&f, mx + 4.0f, md + 21.0f)),
                   .yaw = f.yaw,
                   .w = 30.0f,
                   .d = 11.5f,
                   .h = 8.0f },
            .force = true,
        };
        add_building(&church);
    }
    const site_t well = {
        .b = { .type = BUILDING_WELL,
               .pos = flat(frame_pos(&f, mx + 5.0f, 1.0f)),
               .yaw = f.yaw,
               .w = 2.6f,
               .d = 2.6f,
               .h = 1.0f },
        .no_pad = true,
        .force = true,
    };
    add_building(&well);
    for (int i = 0; i < 9; i++) {
        const float x = mx - mw + 6.0f + 5.2f * (float)(i % 5) + rnd(-0.5f, 0.5f);
        const float z = (i < 5 ? -0.42f : 0.42f) * md + rnd(-0.5f, 0.5f);
        const site_t stall = {
            .b = {
                .type = i == 8 ? BUILDING_CART : BUILDING_STALL,
                .pos = flat(frame_pos(&f, x, z)),
                .yaw = f.yaw + (i < 5 ? 0.0f : VECMATH_PI) + rnd(-0.1f, 0.1f), .w = 3.4f, .d = 2.0f, .h = 2.2f,
            },
            .no_pad = true, .force = true,
        };
        add_building(&stall);
    }
    // first around the market place, then along the streets
    add_house_row(frame_pos(&f, mx - mw, 0.0f), frame_pos(&f, mx + mw, 0.0f), md + 0.6f);
    add_house_row(frame_pos(&f, -f.rx + 5.0f, 0.0f), frame_pos(&f, mx - mw, 0.0f), 3.8f);
    add_house_row(frame_pos(&f, mx + mw, 0.0f), frame_pos(&f, f.rx - (main_town ? 44.0f : 5.0f), 0.0f), 3.8f);
    if (!main_town) {
        for (int i = -1; i <= 1; i += 2) {
            const float z = (float)i * (f.rz - 21.0f);
            add_house_row(frame_pos(&f, -0.72f * f.rx, z), frame_pos(&f, 0.72f * f.rx, z), 2.4f);
        }
    }
    add_town_wall(&f, 5.0f, main_town ? 5.5f : 4.6f);
}

static void init_monastery(int index) {
    const frame_t f = make_frame(index);
    const float top = ground_height(f.center.x, f.center.y);
    const site_t base = { .force = true };
    site_t s = base;
    const struct { building_type_t type; float x, z, turn, w, d, h; } parts[] = {
        { BUILDING_ABBEY, 0.0f, -20.0f, 0.0f, 58.0f, 15.0f, 13.0f },
        // the cloister is south of the church
        { BUILDING_HALL, 20.0f, 6.0f, 0.5f, 34.0f, 10.0f, 7.5f },
        { BUILDING_HALL, -20.0f, 6.0f, 0.5f, 34.0f, 10.0f, 7.0f },
        { BUILDING_HALL, 0.0f, 24.0f, 0.0f, 32.0f, 9.0f, 7.0f },
        { BUILDING_HALL, 54.0f, 6.0f, 0.5f, 22.0f, 9.0f, 6.0f },
        { BUILDING_BARN, -58.0f, 22.0f, 0.5f, 28.0f, 11.0f, 5.0f },
        { BUILDING_BARN, -54.0f, -30.0f, 0.0f, 24.0f, 10.0f, 4.5f },
        { BUILDING_SHED, 52.0f, -34.0f, 0.0f, 16.0f, 7.0f, 3.0f },
        { BUILDING_WELL, 0.0f, 4.0f, 0.0f, 2.6f, 2.6f, 1.0f },
    };
    ground_add(&(ground_feature_t){
        .type = GROUND_PAD, .a = frame_pos(&f, -32.0f, 2.0f), .b = frame_pos(&f, 32.0f, 2.0f),
        .ha = top, .hb = top, .radius = 34.0f, .falloff = 20.0f,
    });
    for (int i = 0; i < COUNTOF(parts); i++) {
        s.no_pad = i < 4 || parts[i].type == BUILDING_WELL;
        s.b = (building_t){
            .type = parts[i].type, .pos = flat(frame_pos(&f, parts[i].x, parts[i].z)),
            .yaw = f.yaw + parts[i].turn * VECMATH_PI, .w = parts[i].w, .d = parts[i].d, .h = parts[i].h,
        };
        add_building(&s);
    }
    for (int i = 0; i < 16; i++) {
        add_tree(frame_pos(&f, 34.0f + 8.0f * (float)(i % 4), 26.0f + 7.0f * (float)(i / 4)), rnd(0.8f, 1.1f), true);
    }
    add_town_wall(&f, 0.0f, 3.6f);
}

static void init_mine(int index) {
    vec2_t center = places[index].pos;
    // up to 3 shafts, further away if the slope is too steep
    for (int i = 0, num = 0; i < 60 && num < 3; i++) {
        const float a = rnd(0.0f, 6.28f), r = rnd(4.0f, 46.0f + 2.0f * (float)i);
        const vec2_t p = vec2(places[index].pos.x + r * cosf(a), places[index].pos.y + r * sinf(a));
        const building_t* b = add_building(&(site_t){
            .b = { .type = BUILDING_MINE, .pos = flat(p), .yaw = a, .w = 6.5f, .d = 5.5f, .h = 2.4f },
            .margin = 4.0f, .road = 1.0f, .stream = 4.0f, .max_slope = 6.0f,
        });
        if (b && num++ == 0) {
            center = p;
        }
    }
    for (int i = 0; i < 6; i++) {
        const float a = rnd(0.0f, 6.28f), r = rnd(6.0f, 46.0f);
        const vec2_t p = vec2(center.x + r * cosf(a), center.y + r * sinf(a));
        if (i < 2) {
            add_building(&(site_t){
                .b = { .type = BUILDING_SHED, .pos = flat(p), .yaw = a, .w = 7.0f, .d = 5.0f, .h = 2.3f },
                .margin = 1.0f, .road = 1.0f, .stream = 4.0f, .max_slope = 5.0f,
            });
        } else {
            add_prop(i < 4 ? BUILDING_WOODPILE : BUILDING_CART, p, a, 3.6f, 1.4f, 1.4f);
        }
    }
}

// charcoal burners in the forest, not too far away from a path
static void init_kilns(void) {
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
            const building_t* b = add_building(&(site_t){
                .b = { .type = BUILDING_KILN, .pos = flat(pos), .yaw = a, .w = 8.0f, .d = 8.0f, .h = 3.4f },
                .margin = 3.0f, .road = 4.0f, .stream = 8.0f, .max_slope = 6.0f,
            });
            if (b) {
                add_prop(BUILDING_WOODPILE, vec2(pos.x + 8.0f, pos.y + 2.0f), a, 4.0f, 1.2f, 1.5f);
                add_prop(BUILDING_WOODPILE, vec2(pos.x + 3.0f, pos.y - 8.0f), a + 1.0f, 4.0f, 1.2f, 1.5f);
            }
        }
    }
}

void settlement_init_buildings(void) {
    for (int i = 0; i < paths_num_bridges(); i++) {
        const bridge_t* br = paths_bridge(i);
        state.buildings[state.num_buildings++] = (building_t){
            .type = BUILDING_BRIDGE,
            .pos = vec3(br->pos.x, br->height, br->pos.y),
            .yaw = yaw_from_dir(vec2(-br->dir.y, br->dir.x)),
            .w = br->span,
            .d = br->width,
            .h = 1.0f,
            .seed = hash_u32((uint32_t)i),
        };
    }
    for (int i = 0; i < NUM_PLACES; i++) {
        state.rng = rng_init(hash_u32((uint32_t)i + 1000));
        state.first_building = state.num_buildings;
        switch (places[i].type) {
            case PLACE_TOWN: init_town(i); break;
            case PLACE_VILLAGE: init_village(i); break;
            case PLACE_MONASTERY: init_monastery(i); break;
            case PLACE_HAMMER: add_mill(places[i].pos, 400.0f, true); break;
            case PLACE_MINE: init_mine(i); break;
            case PLACE_MOUNTAIN: break;
        }
    }
    state.first_building = 0;
    init_kilns();
}

//=== farm land ================================================================
void settlement_init_farmland(void) {
    state.farmland = malloc(FARMLAND_SIZE * FARMLAND_SIZE * sizeof(farm_cell_t));
    for (int i = 0; i < FARMLAND_SIZE * FARMLAND_SIZE; i++) {
        state.farmland[i] = (farm_cell_t){ .place = -1, .dist = 1e6f };
    }
    for (int k = 0; k < NUM_PLACES; k++) {
        const vec2_t* axis = state.axes[k].points;
        const bool village = places[k].type == PLACE_VILLAGE;
        const float fields = places[k].fields > 0.0f ? places[k].fields : FARMLAND_DEPTH;
        const float reach = village ? fields : TOWN_FARMLAND_DEPTH;
        float along = 0.0f;
        for (int i = 0; i < state.axes[k].num - 1; i++) {
            const vec2_t a = axis[i], d = vm_sub(axis[i + 1], a);
            const float len = vm_length(d);
            if (len < 0.01f) {
                continue;
            }
            const int x0 =
                clampi((int)((fminf(a.x, a.x + d.x) - reach + WORLD_HALF) / FARMLAND_CELL), 0, FARMLAND_SIZE - 1);
            const int x1 =
                clampi((int)((fmaxf(a.x, a.x + d.x) + reach + WORLD_HALF) / FARMLAND_CELL), 0, FARMLAND_SIZE - 1);
            const int z0 =
                clampi((int)((fminf(a.y, a.y + d.y) - reach + WORLD_HALF) / FARMLAND_CELL), 0, FARMLAND_SIZE - 1);
            const int z1 =
                clampi((int)((fmaxf(a.y, a.y + d.y) + reach + WORLD_HALF) / FARMLAND_CELL), 0, FARMLAND_SIZE - 1);
            for (int z = z0; z <= z1; z++) {
                for (int x = x0; x <= x1; x++) {
                    const float px = ((float)x + 0.5f) * FARMLAND_CELL - WORLD_HALF - a.x;
                    const float pz = ((float)z + 0.5f) * FARMLAND_CELL - WORLD_HALF - a.y;
                    const float t = sat((px * d.x + pz * d.y) / (len * len));
                    const float ex = px - t * d.x, ez = pz - t * d.y;
                    const float dist = sqrtf(ex * ex + ez * ez);
                    farm_cell_t* c = &state.farmland[z * FARMLAND_SIZE + x];
                    if (dist < reach && dist < c->dist) {
                        // around the ends of the street, the strips are arranged like a fan
                        const bool first = i == 0 && t == 0.0f, last = i == state.axes[k].num - 2 && t == 1.0f;
                        const float fan = (first ? -1.0f : (last ? 1.0f : 0.0f)) * 130.0f;
                        const float angle =
                            asinf(vm_clamp((ex * d.x + ez * d.y) / fmaxf(dist * len, 0.1f), -1.0f, 1.0f));
                        *c = (farm_cell_t){
                            .place = (int8_t)k,
                            .along = along + t * len + fan * fabsf(angle),
                            .dist = dist,
                            .depth = reach,
                            .side = ex * d.y - ez * d.x > 0.0f ? 1 : -1,
                            .dir = dist > 0.1f ? vec2(ex / dist, ez / dist) : vec2(1, 0),
                        };
                    }
                }
            }
            along += len;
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
        .place = c->place, .along = c->along, .dist = c->dist, .depth = c->depth, .side = c->side, .dir = c->dir
    };
    if (res.place < 0) {
        return res;
    }
    // only interpolate within the same strip system
    float along = 0.0f, dist = 0.0f;
    for (int i = 0; i < 4; i++) {
        const farm_cell_t* n = &cells[(i & 2 ? FARMLAND_SIZE : 0) + (i & 1)];
        if (n->place != c->place || n->side != c->side || fabsf(n->along - c->along) > 40.0f) {
            return res;
        }
        const float w = ((i & 1) ? tx : 1.0f - tx) * ((i & 2) ? tz : 1.0f - tz);
        along += w * n->along;
        dist += w * n->dist;
    }
    res.along = along;
    res.dist = dist;
    return res;
}

void settlement_free_temp(void) {
    free(state.farmland);
    state.farmland = 0;
}

int settlement_num_places(void) {
    return NUM_PLACES;
}

const place_t* settlement_place(int index) {
    return &places[index];
}

int settlement_num_buildings(void) {
    return state.num_buildings;
}

const building_t* settlement_building(int index) {
    return &state.buildings[index];
}

int settlement_num_trees(void) {
    return state.num_trees;
}

const village_tree_t* settlement_tree(int index) {
    return &state.trees[index];
}
