// LLM maintained
#include <stdlib.h>
#include "terrain/impl/rocks.h"
#include "world/ground.h"
#include "world/crags.h"
#include "rocks.glsl.h"

#define RANGE (1500.0f)
#define RANGE_COLUMNS (4000.0f)     // a landmark, and it has only a few triangles
#define SHADOW_DIST (900.0f)
#define KEEP (1.2f)                 // factor for the distance, so that nothing is created again and again

// from the border of the rock
static const float detail_dist[NUM_ROCK_DETAILS] = {
    [ROCK_DETAIL_FULL] = 70.0f, [ROCK_DETAIL_MEDIUM] = 300.0f, [ROCK_DETAIL_LOW] = RANGE,
};

typedef struct {
    gfx_mesh_t mesh;
    rock_detail_t detail;           // NUM_ROCK_DETAILS: no mesh
} rock_t;

static struct {
    sg_pipeline pip;
    rock_t* rocks;
    vec3_t eye;
} state;

void rocks_init(void) {
    state.rocks = malloc((size_t)(crags_num() + 1) * sizeof(rock_t));
    for (int i = 0; i < crags_num(); i++) {
        state.rocks[i].detail = NUM_ROCK_DETAILS;
    }
    sg_pipeline_desc desc = {
        .shader = sg_make_shader(rocks_shader_desc(sg_query_backend())),
        .index_type = SG_INDEXTYPE_UINT32,
        .cull_mode = SG_CULLMODE_BACK,
        .label = "rocks-pipeline",
    };
    render_init_mesh_layout(&desc.layout, ATTR_rocks_pos, RENDER_NO_ATTR, ATTR_rocks_texcoord, ATTR_rocks_color0);
    state.pip = render_make_pipeline(RENDER_SCENE, &desc);
}

//=== meshes ===================================================================
static float world_ground(float x, float z, const void* arg) {
    (void)arg;
    return ground_height(x, z);
}

static void build(int index, rock_detail_t detail) {
    const crag_t* crag = crags_get(index);
    rock_t* rock = &state.rocks[index];
    const mesh_ground_t ground = { .height = world_ground };
    mesh_t m;
    mesh_init(&m);
    for (int i = 0; i < crag->num_gneiss; i++) {
        rock_gneiss_mesh(&m, crags_gneiss(crag->first_gneiss + i), ground, detail);
    }
    for (int i = 0; i < crag->num_basalt; i++) {
        rock_basalt_mesh(&m, crags_basalt(crag->first_basalt + i), ground, detail);
    }
    if (rock->detail != NUM_ROCK_DETAILS) {
        gfx_mesh_destroy(&rock->mesh);
    }
    rock->mesh = gfx_mesh_create(&(gfx_mesh_desc_t){
        .verts = m.verts,
        .verts_size = (size_t)m.num_verts * sizeof(vertex_t),
        .indices = m.indices,
        .num_indices = m.num_indices,
        .label = "rock",
    });
    mesh_free(&m);
    rock->detail = detail;
}

//=== drawing ==================================================================
static float rock_dist(const crag_t* c) {
    return fmaxf(vm_distance(c->center, state.eye) - c->radius, 0.0f);
}

static float max_dist(const crag_t* c, rock_detail_t detail) {
    return detail == ROCK_DETAIL_LOW && c->num_basalt > 0 ? RANGE_COLUMNS : detail_dist[detail];
}

int rocks_update(vec3_t eye, int budget) {
    state.eye = eye;
    int missing = 0;
    for (int i = 0; i < crags_num(); i++) {
        rock_t* rock = &state.rocks[i];
        const crag_t* crag = crags_get(i);
        const float d = rock_dist(crag);
        rock_detail_t detail = ROCK_DETAIL_FULL;
        while (detail < NUM_ROCK_DETAILS && d > max_dist(crag, detail) * (rock->detail == detail ? KEEP : 1.0f)) {
            detail++;
        }
        if (detail == rock->detail) {
            continue;
        }
        if (detail == NUM_ROCK_DETAILS) {
            gfx_mesh_destroy(&rock->mesh);
            rock->detail = NUM_ROCK_DETAILS;
        } else if (budget-- > 0) {
            build(i, detail);
        } else {
            missing++;
        }
    }
    return missing;
}

static bool is_drawn(int index, float range) {
    const crag_t* c = crags_get(index);
    // rocks can also be completely in the ground
    const bool exists = state.rocks[index].detail != NUM_ROCK_DETAILS && state.rocks[index].mesh.num_indices > 0;
    return exists && rock_dist(c) < range && render_is_visible(c->center, c->radius);
}

void rocks_draw(render_stage_t stage) {
    if (stage == RENDER_SHADOW) {
        render_begin_meshes(stage);
        for (int i = 0; i < crags_num(); i++) {
            if (is_drawn(i, SHADOW_DIST)) {
                render_mesh(&state.rocks[i].mesh);
            }
        }
        return;
    }
    sg_bindings bind = { 0 };
    render_bind(&bind);
    render_bind_materials(&bind);
    sg_apply_pipeline(state.pip);
    render_apply_uniforms(stage);
    for (int i = 0; i < crags_num(); i++) {
        if (is_drawn(i, RANGE_COLUMNS)) {
            const gfx_mesh_t* mesh = &state.rocks[i].mesh;
            bind.vertex_buffers[0] = mesh->vbuf;
            bind.index_buffer = mesh->ibuf;
            sg_apply_bindings(&bind);
            sg_draw(0, mesh->num_indices, 1);
        }
    }
}
