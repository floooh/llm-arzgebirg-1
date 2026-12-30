// LLM maintained
#include <assert.h>
#include <stdlib.h>
#include "buildings/impl/details.h"

#define MAX_GROUPS (256)                // about 210 cells of 40 m fit into KEEP_DIST in buildings.c
#define MAX_INSTANCES (24 * 1024)
#define SIMPLE_DIST (25.0f)             // behind it, the simple mesh is enough
#define WOOD_DIST (45.0f)               // from here on, a stack of wood is only one box
#define FADE (0.8f)                     // they start to shrink at this part of the range
#define PIECE_TRIANGLES (16)            // most of them have less than 30 triangles

typedef enum {
    LIST_FULL,
    LIST_SIMPLE,
    LIST_SHADOW,                        // for the first shadow map
    LIST_SHADOW_SIMPLE,                 // for the second one
    NUM_LISTS,
} list_t;

typedef struct { int first, num; } range_t;

static struct {
    meshes_t* meshes;                   // for each type, and then the simple ones
    object_instance_t instances[MAX_INSTANCES];
    int num;
    range_t lists[NUM_LISTS][NUM_DETAIL_TYPES];
    const detail_group_t* groups[MAX_GROUPS];
    int num_groups;
    vec3_t eye;
} state;

void details_init(void) {
    state.meshes = objects_create(2 * NUM_DETAIL_TYPES, MAX_INSTANCES, PIECE_TRIANGLES, "details");
    for (detail_type_t type = 0; type < NUM_DETAIL_TYPES; type++) {
        for (int simple = 0; simple < 2; simple++) {
            mesh_t m;
            mesh_init(&m);
            detail_mesh(&m, type, simple == 1);
            objects_write(state.meshes, simple * NUM_DETAIL_TYPES + (int)type, &m);
        }
    }
}

//=== groups ===================================================================
static uint16_t to_u16(float x) {
    return (uint16_t)(sat(x) * 65535.0f + 0.5f);
}

static object_instance_t to_instance(const detail_t* d) {
    return (object_instance_t){
        .pos = { d->pos.x, d->pos.y, d->pos.z },
        .rot = {
            (int16_t)(d->rot.x * 32767.0f), (int16_t)(d->rot.y * 32767.0f),
            (int16_t)(d->rot.z * 32767.0f), (int16_t)(d->rot.w * 32767.0f),
        },
        .scale = {
            to_u16(d->scale.x / OBJECTS_MAX_SCALE), to_u16(d->scale.y / OBJECTS_MAX_SCALE),
            to_u16(d->scale.z / OBJECTS_MAX_SCALE),
        },
        .variation = to_u16(d->variation),
        .tint = {
            (uint8_t)(d->tint >> 16), (uint8_t)(d->tint >> 8), (uint8_t)d->tint,
            (uint8_t)(128.5f + 127.0f * vm_clamp(d->slope, -1.0f, 1.0f)),
        },
    };
}

detail_group_t details_create_group(const detail_list_t* list, vec3_t center, float radius) {
    detail_group_t res = { .center = center, .radius = radius };
    if (list->num == 0) {
        return res;
    }
    res.instances = malloc((size_t)list->num * sizeof(object_instance_t));
    int num = 0;
    for (detail_type_t type = 0; type < NUM_DETAIL_TYPES; type++) {
        res.first[type] = num;
        for (int i = 0; i < list->num; i++) {
            if (list->items[i].type == type) {
                res.instances[num++] = to_instance(&list->items[i]);
            }
        }
    }
    res.first[NUM_DETAIL_TYPES] = num;
    return res;
}

void details_destroy_group(detail_group_t* group) {
    free(group->instances);
    *group = (detail_group_t){ 0 };
}

//=== what is visible ==========================================================
static bool is_fence(detail_type_t type) {
    return type >= DETAIL_PALES && type < DETAIL_PALES + DETAIL_NUM_PALES;
}

static float simple_dist(detail_type_t type) {
    switch (type) {
        // the logs start to shrink when the box around them is already there
        case DETAIL_STACK: return 0.7f * WOOD_DIST;
        // larger than the others
        case DETAIL_SHOCK: case DETAIL_HAYSTACK: return 60.0f;
        case DETAIL_HAYCOCK: return 45.0f;
        default: return SIMPLE_DIST;
    }
}

static float max_dist(detail_type_t type) {
    if (type >= DETAIL_BILLET && type <= DETAIL_BIRCH_LOG) {
        return WOOD_DIST;
    }
    if (type == DETAIL_ONION || type == DETAIL_CARROT) {
        return 50.0f;
    }
    if (type >= DETAIL_CABBAGE && type <= DETAIL_LILY) {
        return 90.0f;
    }
    if (type >= DETAIL_STONE && type < DETAIL_STONE + DETAIL_NUM_STONES) {
        return 150.0f;
    }
    // everything else stays until the whole group gets its simple mesh
    return 1000.0f;
}

// the second shadow map only has pixels of 15 cm
static bool has_far_shadow(detail_type_t type) {
    return is_fence(type) || type == DETAIL_PALE || type == DETAIL_CROSS
        || (type >= DETAIL_STACK && type <= DETAIL_HAYCOCK);
}

static bool is_group_visible(const detail_group_t* g, list_t list) {
    switch (list) {
        case LIST_SHADOW: return render_is_in_shadow_map(0, g->center, g->radius);
        case LIST_SHADOW_SIMPLE: return render_is_in_shadow_map(1, g->center, g->radius);
        default: return render_is_visible(g->center, g->radius);
    }
}

static void collect(const detail_group_t* g, detail_type_t type, list_t list) {
    const float range = max_dist(type), simple = simple_dist(type);
    const float radius = is_fence(type) ? 1.8f : 1.0f;      // for its shadow
    for (int i = g->first[type]; i < g->first[type + 1] && state.num < MAX_INSTANCES; i++) {
        const object_instance_t* src = &g->instances[i];
        const vec3_t pos = vec3(src->pos[0], src->pos[1], src->pos[2]);
        const float dist = vm_distance(pos, state.eye);
        if (dist > range || (list == LIST_FULL && dist >= simple) || (list == LIST_SIMPLE && dist < simple)
            || (list == LIST_SHADOW && !render_is_in_shadow_map(0, pos, radius))) {
            continue;
        }
        object_instance_t* dst = &state.instances[state.num++];
        *dst = *src;
        const float size = (range - dist) / ((1.0f - FADE) * range);
        for (int k = 0; k < 3 && size < 1.0f; k++) {
            dst->scale[k] = (uint16_t)((float)dst->scale[k] * size);
        }
    }
}

void details_begin(vec3_t eye) {
    state.eye = eye;
    state.num_groups = 0;
}

void details_add(const detail_group_t* group) {
    if (group->instances) {
        assert(state.num_groups < MAX_GROUPS);
        state.groups[state.num_groups++] = group;
    }
}

void details_end(void) {
    state.num = 0;
    for (list_t list = 0; list < NUM_LISTS; list++) {
        const detail_group_t* visible[MAX_GROUPS];
        int num_visible = 0;
        for (int i = 0; i < state.num_groups; i++) {
            if (is_group_visible(state.groups[i], list)) {
                visible[num_visible++] = state.groups[i];
            }
        }
        for (detail_type_t type = 0; type < NUM_DETAIL_TYPES; type++) {
            const int first = state.num;
            const bool is_needed = list != LIST_SHADOW_SIMPLE || has_far_shadow(type);
            for (int i = 0; i < num_visible && is_needed; i++) {
                collect(visible[i], type, list);
            }
            state.lists[list][type] = (range_t){ first, state.num - first };
        }
    }
    meshes_write_instances(state.meshes, state.instances, state.num);
}

//=== drawing ==================================================================
static int add_draws(mesh_draw_t* draws, int num, list_t list) {
    const int first_mesh = list == LIST_FULL || list == LIST_SHADOW ? 0 : NUM_DETAIL_TYPES;
    for (detail_type_t type = 0; type < NUM_DETAIL_TYPES; type++) {
        const range_t range = state.lists[list][type];
        if (range.num > 0) {
            draws[num++] = (mesh_draw_t){
                .index = first_mesh + (int)type,
                .first_instance = range.first,
                .num_instances = range.num,
            };
        }
    }
    return num;
}

void details_draw(render_stage_t stage, int cascade) {
    mesh_draw_t draws[2 * NUM_DETAIL_TYPES];
    int num = 0;
    if (stage == RENDER_SHADOW) {
        num = add_draws(draws, num, cascade == 0 ? LIST_SHADOW : LIST_SHADOW_SIMPLE);
    } else {
        num = add_draws(draws, num, LIST_FULL);
        num = add_draws(draws, num, LIST_SIMPLE);
    }
    objects_draw(state.meshes, stage, draws, num);
}
