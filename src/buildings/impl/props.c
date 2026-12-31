// LLM maintained
#include <stdlib.h>
#include "buildings/impl/props.h"
#include "buildings/impl/details.h"
#include "render/culling.h"
#include "render/objects.h"
#include "procgen/prop.h"
#include "world/world.h"
#include "world/ground.h"
#include "world/scatter.h"

#define GRID (80)
#define TILE (WORLD_SIZE / GRID)
#define RANGE (800.0f)
#define DETAIL_DIST (70.0f)             // from the border of a tile
#define SHADOW_DIST (250.0f)
#define KEEP (1.2f)                     // factor for the distance, so that nothing is created again and again

typedef enum { LEVEL_NONE, LEVEL_SIMPLE, LEVEL_DETAIL } level_t;

typedef struct {
    int first, num;                     // in 'order'
    vec3_t center;
    float radius;
    detail_group_t details;             // only with LEVEL_DETAIL
    level_t level;
} tile_t;

static struct {
    tile_t tiles[GRID * GRID];
    meshes_t* meshes;                   // for each tile, with the same index
    int used[GRID * GRID], num_used;    // tiles which contain something
    int* order;
    vec3_t eye;
} state;

static int tile_of(const scatter_t* s) {
    const int x = clampi((int)((s->x + WORLD_HALF) / TILE), 0, GRID - 1);
    const int z = clampi((int)((s->z + WORLD_HALF) / TILE), 0, GRID - 1);
    return z * GRID + x;
}

void props_init(void) {
    state.meshes = objects_create(GRID * GRID, 0, 0, "props");
    const int num = scatter_num();
    state.order = malloc((size_t)(num + 1) * sizeof(int));
    for (int i = 0; i < num; i++) {
        state.tiles[tile_of(scatter_get(i))].num++;
    }
    int first = 0;
    for (int i = 0; i < GRID * GRID; i++) {
        tile_t* t = &state.tiles[i];
        t->first = first;
        first += t->num;
        if (t->num > 0) {
            state.used[state.num_used++] = i;
        }
        t->num = 0;
    }
    for (int i = 0; i < num; i++) {
        tile_t* t = &state.tiles[tile_of(scatter_get(i))];
        state.order[t->first + t->num++] = i;
    }
    for (int k = 0; k < state.num_used; k++) {
        tile_t* t = &state.tiles[state.used[k]];
        vec3_t lo = vec3(1e6f, 1e6f, 1e6f), hi = vec3(-1e6f, -1e6f, -1e6f);
        for (int i = 0; i < t->num; i++) {
            const scatter_t* s = scatter_get(state.order[t->first + i]);
            const float y = ground_height(s->x, s->z);
            lo = vm_min(lo, vec3(s->x - 1.5f, y - 0.5f, s->z - 1.5f));
            hi = vm_max(hi, vec3(s->x + 1.5f, y + 2.0f, s->z + 1.5f));
        }
        t->center = vm_lerp(lo, hi, 0.5f);
        t->radius = 0.5f * vm_distance(lo, hi);
    }
}

//=== meshes ===================================================================
typedef struct { const scatter_t* scatter; float c, s, y; } prop_ground_t;

static float local_ground(float x, float z, const void* arg) {
    const prop_ground_t* p = arg;
    return ground_height(p->scatter->x + p->c * x + p->s * z, p->scatter->z - p->s * x + p->c * z) - p->y;
}

static void destroy(tile_t* t) {
    if (t->level != LEVEL_NONE) {
        meshes_remove(state.meshes, (int)(t - state.tiles));
        details_destroy_group(&t->details);
        t->level = LEVEL_NONE;
    }
}

static void build(tile_t* t, level_t level) {
    detail_list_t details = { 0 };
    mesh_t m;
    mesh_init(&m);
    for (int i = 0; i < t->num; i++) {
        const scatter_t* s = scatter_get(state.order[t->first + i]);
        const float c = cosf(s->yaw), n = sinf(s->yaw);
        const vec3_t pos = vec3(s->x, ground_height(s->x, s->z), s->z);
        m.transform = frame44(vec3(c, 0, -n), vec3(0, 1, 0), vec3(n, 0, c), pos);
        const prop_ground_t place = { .scatter = s, .c = c, .s = n, .y = pos.y };
        const mesh_ground_t ground = { .height = local_ground, .arg = &place };
        prop_mesh(&m, level == LEVEL_DETAIL ? &details : NULL, (prop_type_t)s->type, s->seed, ground);
    }
    destroy(t);
    objects_write(state.meshes, (int)(t - state.tiles), &m);
    t->details = details_create_group(&details, t->center, t->radius);
    detail_list_free(&details);
    t->level = level;
}

//=== drawing ==================================================================
static float tile_dist(const tile_t* t) {
    return fmaxf(vm_distance(t->center, state.eye) - t->radius, 0.0f);
}

int props_update(vec3_t eye, int budget) {
    state.eye = eye;
    int missing = 0;
    for (int i = 0; i < state.num_used; i++) {
        tile_t* t = &state.tiles[state.used[i]];
        const float d = tile_dist(t);
        if (t->level != LEVEL_NONE && d > KEEP * RANGE) {
            destroy(t);
        }
        level_t level = d < DETAIL_DIST ? LEVEL_DETAIL : (d < RANGE ? LEVEL_SIMPLE : LEVEL_NONE);
        if (t->level == LEVEL_DETAIL && d < KEEP * DETAIL_DIST) {
            level = LEVEL_DETAIL;
        }
        if (level == LEVEL_NONE || level == t->level) {
            continue;
        }
        if (budget-- > 0) {
            build(t, level);
        } else {
            missing++;
        }
    }
    return missing;
}

void props_add_details(void) {
    for (int i = 0; i < state.num_used; i++) {
        const tile_t* t = &state.tiles[state.used[i]];
        if (t->level == LEVEL_DETAIL) {
            details_add(&t->details);
        }
    }
}

void props_draw(render_stage_t stage) {
    static mesh_draw_t list[GRID * GRID];
    const float range = stage == RENDER_SHADOW ? SHADOW_DIST : RANGE;
    int num = 0;
    for (int i = 0; i < state.num_used; i++) {
        const tile_t* t = &state.tiles[state.used[i]];
        if (t->level != LEVEL_NONE && tile_dist(t) < range
            && culling_is_visible(CULLING_PROPS, stage, t->center, t->radius, TILE)) {
            list[num++] = (mesh_draw_t){ .index = state.used[i] };
        }
    }
    objects_draw(state.meshes, stage, list, num);
}
