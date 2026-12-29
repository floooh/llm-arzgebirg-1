// LLM maintained
#include "player/travel.h"
#include "text/places.h"
#include "world/ground.h"
#include "world/landcover.h"
#include "world/settlement.h"
#include "world/world.h"

// today the garage of the fire department in Bermsgrün
static const struct { int e, n; } start_pos = { 341930, 5598660 };

static struct {
    int place;                  // the last one, -1: none
} state;

// on the next street
static vec2_t arrival_point(int index) {
    const place_t* place = settlement_place(index);
    vec2_t best = place->pos;
    float best_dist = 1e6f;
    for (int i = 0; i < 400; i++) {
        const float a = (float)i * 2.4f, r = 2.5f * sqrtf((float)i);
        const vec2_t p = vec2(place->pos.x + r * cosf(a), place->pos.y + r * sinf(a));
        const ground_info_t g = ground_info(p.x, p.y);
        const float d = r + 60.0f * fmaxf(g.road + 1.0f, 0.0f) + (g.stream < 1.0f ? 500.0f : 0.0f);
        if (d < best_dist) {
            best_dist = d;
            best = p;
        }
    }
    return best;
}

static bool is_in_forest(vec2_t pos) {
    float sum = 0.0f;
    const int num = 64;
    for (int i = 0; i < num; i++) {
        const float a = (float)i * 2.4f, r = 7.5f * sqrtf((float)i);
        sum += landcover_forest(pos.x + r * cosf(a), pos.y + r * sinf(a));
    }
    return sum > 0.5f * (float)num;
}

static float yaw_towards(const player_t* p, vec2_t target) {
    return atan2f(target.x - p->pos.x, p->pos.z - target.y);
}

void travel_to_place(player_t* p, int index) {
    const vec2_t pos = arrival_point(index);
    player_place(p, pos.x, pos.y, 0.0f);
    state.place = index;
}

void travel_to_next_place(player_t* p) {
    // there's nothing to see in the forest, for instance on most mountains
    const int num = settlement_num_places();
    int index = state.place;
    for (int i = 0; i < num; i++) {
        index = (index + 1) % num;
        if (!is_in_forest(arrival_point(index))) {
            break;
        }
    }
    travel_to_place(p, index);
}

void travel_to(player_t* p, vec2_t pos) {
    const float height = p->fly ? fmaxf(p->pos.y - ground_height(p->pos.x, p->pos.z), 1.0f) : 0.0f;
    player_place(p, pos.x, pos.y, height);
}

void travel_start(player_t* p, const args_t* args) {
    p->yaw = vm_radians(args->yaw.value);
    p->pitch = vm_radians(args->pitch.value);
    p->fly = args->fly.is_set;
    // -1 is the normal start, the next place is Schwarzenberg then
    const int start = places_find(args->place);
    const bool has_pos = args->x.is_set && args->z.is_set;
    state.place = start;
    if (has_pos) {
        player_place(p, args->x.value, args->z.value, 0.0f);
    } else if (start >= 0) {
        travel_to_place(p, start);
    } else {
        const vec2_t pos = world_from_utm(start_pos.e, start_pos.n);
        player_place(p, pos.x, pos.y, 0.0f);
    }
    if (!args->yaw.is_set) {
        if (start == 0) {
            // along the street in Schwarzenberg
            p->yaw = vm_radians(95.0f);
        } else {
            const bool is_default = start < 0 && !has_pos;
            // the Fichtelberg is outside of the map, 12 km away, and hidden behind a forest
            const vec2_t fichtelberg = world_from_utm(354695, 5588287);
            p->yaw = yaw_towards(p, is_default ? fichtelberg : settlement_place(0)->pos);
        }
    }
    if (args->fly.is_set) {
        player_place(p, p->pos.x, p->pos.z, args->fly.value);
    }
}
