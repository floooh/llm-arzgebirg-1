// LLM maintained
#include <stdlib.h>
#include "terrain/impl/rocks.h"
#include "render/culling.h"
#include "render/objects.h"
#include "world/ground.h"
#include "world/crags.h"
#include "rocks.glsl.h"

#define RANGE (1500.0f)
#define RANGE_COLUMNS (4000.0f)     // a landmark, and it has only a few triangles
#define LOW_RANGE (0.25f)           // factor for the distances of low rocks
#define SHADOW_DIST (900.0f)
#define KEEP (1.2f)                 // factor for the distance, so that nothing is created again and again

// from the border of the rock
static const float detail_dist[NUM_ROCK_DETAILS] = {
    [ROCK_DETAIL_FULL] = 70.0f, [ROCK_DETAIL_MEDIUM] = 300.0f, [ROCK_DETAIL_LOW] = RANGE,
};

static struct {
    sg_pipeline pip;
    meshes_t* meshes;               // for each crag, with the same index, and then the ones for the shadow
    rock_detail_t* details;         // the same, NUM_ROCK_DETAILS: no mesh
    mesh_draw_t* list;
    vec3_t eye;
} state;

void rocks_init(void) {
    const size_t num = (size_t)crags_num() + 1;
    state.meshes = objects_create(2 * (int)num, 0, 0, "rocks");
    state.list = malloc(num * sizeof(mesh_draw_t));
    state.details = malloc(num * sizeof(rock_detail_t));
    for (int i = 0; i < crags_num(); i++) {
        state.details[i] = NUM_ROCK_DETAILS;
    }
    state.pip = meshes_make_pipeline(state.meshes, RENDER_SCENE, &(sg_pipeline_desc){
        .shader = sg_make_shader(rocks_shader_desc(sg_query_backend())),
        .cull_mode = SG_CULLMODE_BACK,
        .label = "rocks-pipeline",
    });
}

//=== meshes ===================================================================
static float world_ground(float x, float z, const void* arg) {
    (void)arg;
    return ground_height(x, z);
}

static int shadow_mesh_of(int index) {
    return crags_num() + index;
}

static void write_mesh(int mesh, int index, rock_detail_t detail) {
    const crag_t* crag = crags_get(index);
    const mesh_ground_t ground = { .height = world_ground };
    mesh_t m;
    mesh_init(&m);
    for (int i = 0; i < crag->num_gneiss; i++) {
        rock_gneiss_mesh(&m, crags_gneiss(crag->first_gneiss + i), ground, detail);
    }
    for (int i = 0; i < crag->num_basalt; i++) {
        rock_basalt_mesh(&m, crags_basalt(crag->first_basalt + i), ground, detail);
    }
    // it can also be empty, when the rock is completely in the ground
    objects_write(state.meshes, mesh, &m);
}

static void build(int index, rock_detail_t detail) {
    write_mesh(index, index, detail);
    // For the shadow maps with large pixels. The one with the lowest detail throws its own shadow.
    if (detail < ROCK_DETAIL_LOW) {
        write_mesh(shadow_mesh_of(index), index, detail + 1);
    } else {
        meshes_remove(state.meshes, shadow_mesh_of(index));
    }
    state.details[index] = detail;
}

//=== drawing ==================================================================
static float rock_dist(const crag_t* c) {
    return fmaxf(vm_distance(c->center, state.eye) - c->radius, 0.0f);
}

static float max_dist(const crag_t* c, rock_detail_t detail) {
    if (c->is_low) {
        return LOW_RANGE * detail_dist[detail];
    }
    return detail == ROCK_DETAIL_LOW && c->num_basalt > 0 ? RANGE_COLUMNS : detail_dist[detail];
}

int rocks_update(vec3_t eye, int budget) {
    state.eye = eye;
    int missing = 0;
    for (int i = 0; i < crags_num(); i++) {
        const rock_detail_t old = state.details[i];
        const crag_t* crag = crags_get(i);
        const float d = rock_dist(crag);
        rock_detail_t detail = ROCK_DETAIL_FULL;
        while (detail < NUM_ROCK_DETAILS && d > max_dist(crag, detail) * (old == detail ? KEEP : 1.0f)) {
            detail++;
        }
        if (detail == old) {
            continue;
        }
        if (detail == NUM_ROCK_DETAILS) {
            meshes_remove(state.meshes, i);
            meshes_remove(state.meshes, shadow_mesh_of(i));
            state.details[i] = NUM_ROCK_DETAILS;
        } else if (budget-- > 0) {
            build(i, detail);
        } else {
            missing++;
        }
    }
    return missing;
}

void rocks_draw(render_stage_t stage, int cascade) {
    const float range = stage == RENDER_SHADOW ? SHADOW_DIST : RANGE_COLUMNS;
    int num = 0;
    for (int i = 0; i < crags_num(); i++) {
        const crag_t* c = crags_get(i);
        const bool exists = state.details[i] != NUM_ROCK_DETAILS;
        if (exists && rock_dist(c) < range
            && culling_is_visible(CULLING_ROCKS, stage, c->center, c->radius, c->radius)) {
            const bool is_simple = stage == RENDER_SHADOW && cascade > 0 && state.details[i] < ROCK_DETAIL_LOW;
            state.list[num++] = (mesh_draw_t){ .index = is_simple ? shadow_mesh_of(i) : i };
        }
    }
    if (stage == RENDER_SHADOW) {
        objects_draw(state.meshes, stage, state.list, num);
        return;
    }
    sg_bindings bind = { 0 };
    render_bind(&bind);
    sg_apply_pipeline(render_scene_pipeline(state.pip, rocks_debug_shader_desc(sg_query_backend())));
    render_apply_uniforms(stage);
    meshes_draw(state.meshes, &bind, state.list, num);
}
