// LLM maintained
// One compute shader selects and places everything, and one draw call draws it. The two tables below decide what it is:
// a new type only needs a mesh in procgen/clutter.h, and a row in both of them.
#include <assert.h>
#include <stddef.h>
#include "clutter/clutter.h"
#include "base/common.h"
#include "procgen/clutter.h"
#include "world/ground.h"
#include "clutter.glsl.h"

// these are also in clutter.glsl
#define TILE (0.5f)
#define GROUP (8)                   // tiles in a workgroup, in both directions
#define MAX_ITEMS (1 << 15)
#define MAX_PIECES (1 << 16)
#define MAX_RULES (6)
#define CANDIDATES (52.0f)          // places per square meter

#define PIECE_INDICES (48)          // see "Two versions" in docs/spec/rendering.md
#define NUM_MESHES (NUM_CLUTTER_TYPES * CLUTTER_NUM_VARIANTS * CLUTTER_NUM_LODS)

typedef struct {
    float half;                     // in this distance, there's half as much of it, in meters
    float range;                    // and here it ends
    float widen;                    // in the distance, what's left gets wider: factor per meter
    float ground;                   // how much of its color is the one of the ground
    float follow;                   // 0: stands upright, 1: lies on the slope
    float is_leaf;                  // 1: light shines through it, 0: it's solid
    float is_grass;                 // 1: gets dry when it's high, and is trampled down next to a road
    float stand;                    // size of a group of the same variant in meters, 0: they are mixed
} type_t;

static const type_t types[NUM_CLUTTER_TYPES] = {
    [CLUTTER_GRASS] = { 6.0f, 30.0f, 0.12f, 1.00f, 0.3f, 1.0f, 1.0f },
    [CLUTTER_TWIG] = { 6.0f, 20.0f, 0.03f, 0.45f, 1.0f, 0.0f, 0.0f },
    [CLUTTER_LEAVES] = { 6.0f, 20.0f, 0.04f, 0.35f, 1.0f, 0.0f, 0.0f },
    [CLUTTER_CONE] = { 7.0f, 14.0f, 0.00f, 0.30f, 1.0f, 0.0f, 0.0f },
    [CLUTTER_PEBBLE] = { 8.0f, 24.0f, 0.00f, 0.55f, 1.0f, 0.0f, 0.0f },
    [CLUTTER_STONE] = { 9.0f, 28.0f, 0.00f, 0.80f, 1.0f, 0.0f, 0.0f },
    [CLUTTER_MOSSY_STONE] = { 14.0f, 30.0f, 0.00f, 0.20f, 1.0f, 0.0f, 0.0f },
    [CLUTTER_MUSHROOM] = { 14.0f, 24.0f, 0.00f, 0.05f, 0.0f, 0.0f, 0.0f },
    [CLUTTER_BRANCH] = { 14.0f, 30.0f, 0.00f, 0.20f, 1.0f, 0.0f, 0.0f },
    [CLUTTER_PATH_HERB] = { 9.0f, 26.0f, 0.03f, 0.25f, 1.0f, 1.0f, 0.0f },
    [CLUTTER_FIELD_HERB] = { 9.0f, 26.0f, 0.03f, 0.25f, 0.5f, 1.0f, 0.0f },
    [CLUTTER_VERGE_HERB] = { 200.0f, 55.0f, 0.00f, 0.25f, 0.2f, 1.0f, 0.0f, 4.5f },
    [CLUTTER_VERGE_FLOWER] = { 200.0f, 55.0f, 0.00f, 0.15f, 0.2f, 1.0f, 0.0f, 3.5f },
    [CLUTTER_CLOD] = { 9.0f, 28.0f, 0.00f, 1.00f, 1.0f, 0.0f, 0.0f },
    [CLUTTER_STUBBLE] = { 8.0f, 30.0f, 0.10f, 0.25f, 0.3f, 1.0f, 0.0f },
    [CLUTTER_STRAW] = { 7.0f, 20.0f, 0.03f, 0.30f, 1.0f, 0.0f, 0.0f },
    [CLUTTER_HORSE_DROPPINGS] = { 14.0f, 26.0f, 0.00f, 0.15f, 1.0f, 0.0f, 0.0f },
    [CLUTTER_COW_DUNG] = { 16.0f, 30.0f, 0.00f, 0.10f, 1.0f, 0.0f, 0.0f },
};

typedef struct {
    clutter_type_t type;
    float num;                      // per square meter
    float lo, hi;                   // size in meters, see clutter_type_t
    float patchy;                   // 0: everywhere, 1: only in some places
    float wide;                     // factor for the width, 0 means 1. Low grass needs wide tufts to be dense
} rule_t;

static const rule_t rules[NUM_GROUND_COVERS][MAX_RULES] = {
    [COVER_MEADOW] = { { CLUTTER_GRASS, 44.0f, 0.30f, 0.62f, 0.0f, 1.2f } },
    [COVER_PASTURE] = {
        { CLUTTER_GRASS, 48.0f, 0.16f, 0.34f, 0.1f, 1.9f }, { CLUTTER_FIELD_HERB, 1.5f, 0.12f, 0.32f, 0.8f },
        { CLUTTER_STONE, 0.15f, 0.03f, 0.12f, 0.5f }, { CLUTTER_COW_DUNG, 0.10f, 0.24f, 0.38f, 0.8f },
    },
    [COVER_WILD] = {
        { CLUTTER_GRASS, 46.0f, 0.28f, 0.60f, 0.2f, 1.3f }, { CLUTTER_TWIG, 0.8f, 0.15f, 0.45f, 0.5f },
        { CLUTTER_STONE, 0.4f, 0.04f, 0.14f, 0.7f },
    },
    [COVER_FALLOW] = {
        { CLUTTER_GRASS, 34.0f, 0.18f, 0.46f, 0.5f, 1.4f }, { CLUTTER_FIELD_HERB, 5.0f, 0.16f, 0.50f, 0.7f },
        { CLUTTER_CLOD, 4.0f, 0.04f, 0.13f, 0.5f }, { CLUTTER_STONE, 0.6f, 0.03f, 0.12f, 0.6f },
    },
    [COVER_VERGE] = {
        { CLUTTER_GRASS, 40.0f, 0.36f, 0.78f, 0.1f, 1.1f }, { CLUTTER_VERGE_HERB, 3.5f, 0.45f, 1.10f, 0.96f },
        { CLUTTER_VERGE_FLOWER, 3.0f, 0.50f, 1.00f, 0.96f }, { CLUTTER_FIELD_HERB, 1.0f, 0.20f, 0.45f, 0.8f },
        { CLUTTER_STONE, 0.4f, 0.05f, 0.25f, 0.8f },
    },
    [COVER_CLEARED] = {
        { CLUTTER_GRASS, 32.0f, 0.20f, 0.46f, 0.5f, 1.4f }, { CLUTTER_TWIG, 7.0f, 0.15f, 0.70f, 0.4f },
        { CLUTTER_CONE, 0.8f, 0.08f, 0.13f, 0.5f }, { CLUTTER_STONE, 0.6f, 0.04f, 0.14f, 0.5f },
    },
    [COVER_YARD] = {
        { CLUTTER_GRASS, 20.0f, 0.06f, 0.18f, 0.8f, 2.0f }, { CLUTTER_PATH_HERB, 4.0f, 0.08f, 0.22f, 0.8f },
        { CLUTTER_STRAW, 4.0f, 0.25f, 0.55f, 0.8f }, { CLUTTER_TWIG, 0.8f, 0.10f, 0.30f, 0.5f },
        { CLUTTER_STONE, 0.7f, 0.03f, 0.13f, 0.6f }, { CLUTTER_COW_DUNG, 0.04f, 0.22f, 0.34f, 0.7f },
    },
    [COVER_FIELD] = {
        { CLUTTER_CLOD, 5.0f, 0.03f, 0.10f, 0.3f }, { CLUTTER_FIELD_HERB, 2.0f, 0.10f, 0.28f, 0.7f },
        { CLUTTER_GRASS, 3.0f, 0.06f, 0.18f, 0.8f }, { CLUTTER_STONE, 0.4f, 0.03f, 0.11f, 0.6f },
    },
    [COVER_STUBBLE] = {
        { CLUTTER_STUBBLE, 30.0f, 0.14f, 0.28f, 0.1f }, { CLUTTER_STRAW, 3.0f, 0.30f, 0.60f, 0.5f },
        { CLUTTER_FIELD_HERB, 2.0f, 0.10f, 0.26f, 0.7f }, { CLUTTER_CLOD, 3.0f, 0.03f, 0.10f, 0.3f },
        { CLUTTER_STONE, 0.4f, 0.03f, 0.11f, 0.6f },
    },
    [COVER_SOIL] = {
        { CLUTTER_CLOD, 20.0f, 0.04f, 0.20f, 0.2f }, { CLUTTER_STONE, 0.7f, 0.03f, 0.13f, 0.6f },
        { CLUTTER_FIELD_HERB, 0.4f, 0.08f, 0.18f, 0.8f }, { CLUTTER_GRASS, 1.0f, 0.06f, 0.16f, 0.8f },
    },
    [COVER_NEEDLES] = {
        { CLUTTER_TWIG, 9.0f, 0.10f, 0.50f, 0.2f }, { CLUTTER_CONE, 9.0f, 0.10f, 0.16f, 0.4f },
        { CLUTTER_GRASS, 5.0f, 0.10f, 0.26f, 1.0f }, { CLUTTER_MUSHROOM, 0.03f, 0.08f, 0.17f, 1.0f },
        { CLUTTER_BRANCH, 0.15f, 0.50f, 1.50f, 0.5f },
    },
    [COVER_LEAVES] = {
        { CLUTTER_LEAVES, 4.0f, 0.28f, 0.48f, 0.4f }, { CLUTTER_TWIG, 6.0f, 0.12f, 0.60f, 0.2f },
        { CLUTTER_STONE, 0.4f, 0.04f, 0.16f, 0.6f }, { CLUTTER_GRASS, 3.0f, 0.10f, 0.26f, 1.0f },
        { CLUTTER_MUSHROOM, 0.03f, 0.08f, 0.17f, 1.0f }, { CLUTTER_BRANCH, 0.35f, 0.50f, 1.70f, 0.5f },
    },
    [COVER_MOSS] = {
        { CLUTTER_MOSSY_STONE, 0.5f, 0.10f, 0.55f, 0.8f }, { CLUTTER_TWIG, 4.0f, 0.12f, 0.50f, 0.2f },
        { CLUTTER_GRASS, 3.0f, 0.08f, 0.22f, 0.8f }, { CLUTTER_BRANCH, 0.15f, 0.50f, 1.50f, 0.5f },
    },
    [COVER_ROAD] = {
        { CLUTTER_GRASS, 14.0f, 0.16f, 0.36f, 0.8f, 1.6f }, { CLUTTER_PATH_HERB, 5.0f, 0.10f, 0.24f, 0.7f },
        { CLUTTER_STRAW, 1.2f, 0.25f, 0.50f, 0.9f }, { CLUTTER_STONE, 1.5f, 0.04f, 0.24f, 0.8f },
        { CLUTTER_HORSE_DROPPINGS, 0.05f, 0.18f, 0.32f, 0.7f },
    },
    [COVER_SHORE] = { { CLUTTER_PEBBLE, 38.0f, 0.03f, 0.13f, 0.2f }, { CLUTTER_STONE, 3.0f, 0.05f, 0.20f, 0.4f } },
    [COVER_SPOIL] = {
        { CLUTTER_STONE, 12.0f, 0.02f, 0.07f, 0.7f }, { CLUTTER_STONE, 1.2f, 0.08f, 0.24f, 0.8f },
        { CLUTTER_GRASS, 2.0f, 0.06f, 0.18f, 1.0f },
    },
    [COVER_SCREE] = { { CLUTTER_STONE, 9.0f, 0.02f, 0.16f, 0.6f }, { CLUTTER_GRASS, 14.0f, 0.10f, 0.28f, 0.8f } },
};

static struct {
    sg_pipeline place_pip, finish_pip, pip;
    sg_buffer args;
    sg_view args_view, types, rules, meshes, verts, indices, items, pieces;
    bool visible;
} state;

static sg_view make_view(sg_buffer buf, const char* label) {
    return sg_make_view(&(sg_view_desc){ .storage_buffer.buffer = buf, .label = label });
}

// without data: written by the GPU
static sg_view make_storage(const void* data, size_t size, const char* label) {
    return make_view(sg_make_buffer(&(sg_buffer_desc){
        .usage.storage_buffer = true,
        .size = data ? 0 : size,
        .data = { data, data ? size : 0 },
        .label = label,
    }), label);
}

static void init_tables(void) {
    clutter_type_info_t type_data[NUM_CLUTTER_TYPES];
    clutter_rule_t rule_data[NUM_GROUND_COVERS * MAX_RULES];
    for (int i = 0; i < NUM_CLUTTER_TYPES; i++) {
        const type_t* t = &types[i];
        type_data[i] = (clutter_type_info_t){
            .half_dist = t->half, .range = t->range, .widen = t->widen, .ground = t->ground, .follow = t->follow,
            .is_leaf = t->is_leaf, .is_grass = t->is_grass, .stand = t->stand,
        };
    }
    for (int i = 0; i < NUM_GROUND_COVERS; i++) {
        float sum = 0.0f, half = 0.01f, range = 0.0f;
        for (int k = 0; k < MAX_RULES; k++) {
            const rule_t* r = &rules[i][k];
            sum += r->num;
            if (r->num > 0.0f) {
                half = fmaxf(half, types[r->type].half);
                range = fmaxf(range, types[r->type].range);
            }
            rule_data[i * MAX_RULES + k] = (clutter_rule_t){
                .type_index = (uint32_t)r->type, .end = sum, .lo = r->lo, .hi = r->hi, .patchy = r->patchy,
                .wide = r->wide > 0.0f ? r->wide : 1.0f,
            };
        }
        rule_data[i * MAX_RULES].half_dist = half;
        rule_data[i * MAX_RULES].range = range;
        // the shader doesn't look at more places than this
        assert(sum <= CANDIDATES);
    }
    state.types = make_storage(type_data, sizeof(type_data), "clutter-types");
    state.rules = make_storage(rule_data, sizeof(rule_data), "clutter-rules");
}

static void init_meshes(void) {
    clutter_mesh_t meshes[NUM_MESHES];
    mesh_t mesh;
    mesh_init(&mesh);
    int num = 0;
    for (int i = 0; i < NUM_CLUTTER_TYPES; i++) {
        for (int k = 0; k < CLUTTER_NUM_VARIANTS * CLUTTER_NUM_LODS; k++) {
            const int first_index = mesh.num_indices, first_vertex = mesh.num_verts;
            clutter_mesh(&mesh, (clutter_type_t)i, k / CLUTTER_NUM_LODS, k % CLUTTER_NUM_LODS);
            float height = 0.0f;
            for (int v = first_vertex; v < mesh.num_verts; v++) {
                height = fmaxf(height, mesh.verts[v].pos[1]);
            }
            meshes[num++] = (clutter_mesh_t){
                .first_index = (uint32_t)first_index, .num_indices = (uint32_t)(mesh.num_indices - first_index),
                .height = height,
            };
        }
    }
    state.meshes = make_storage(meshes, sizeof(meshes), "clutter-meshes");
    state.verts = make_storage(mesh.verts, (size_t)mesh.num_verts * sizeof(vertex_t), "clutter-vertices");
    state.indices = make_storage(mesh.indices, (size_t)mesh.num_indices * sizeof(uint32_t), "clutter-indices");
    mesh_free(&mesh);
}

void clutter_init(render_quality_t quality) {
    static_assert(offsetof(clutter_args_t, num_items) == sizeof(sg_draw_indirect_args), "wrong layout");
    clutter_set_quality(quality);
    init_tables();
    init_meshes();
    state.items = make_storage(0, MAX_ITEMS * sizeof(clutter_item_out_t), "clutter-items");
    state.pieces = make_storage(0, MAX_PIECES * sizeof(clutter_piece_out_t), "clutter-pieces");
    state.args = sg_make_buffer(&(sg_buffer_desc){
        .usage = { .storage_buffer = true, .indirect_buffer = true },
        .data = SG_RANGE((clutter_args_t){ 0 }),
        .label = "clutter-args",
    });
    state.args_view = make_view(state.args, "clutter-args");
    state.place_pip = sg_make_pipeline(&(sg_pipeline_desc){
        .compute = true,
        .shader = sg_make_shader(clutter_place_shader_desc(sg_query_backend())),
        .label = "clutter-place-pipeline",
    });
    state.finish_pip = sg_make_pipeline(&(sg_pipeline_desc){
        .compute = true,
        .shader = sg_make_shader(clutter_finish_shader_desc(sg_query_backend())),
        .label = "clutter-finish-pipeline",
    });
    state.pip = render_make_pipeline(RENDER_SCENE, &(sg_pipeline_desc){
        .shader = sg_make_shader(clutter_shader_desc(sg_query_backend())),
        .label = "clutter-pipeline",
    });
}

void clutter_update(void) {
    const clutter_params_t* p = clutter_params();
    const view_t* view = render_view();
    const vec3_t eye = view->eye;
    float range = 0.0f;
    for (int i = 0; i < NUM_CLUTTER_TYPES; i++) {
        range = fmaxf(range, types[i].range * p->range);
    }
    state.visible = p->visible && p->density > 0.0f && eye.y - ground_height(eye.x, eye.z) < range;
    if (!state.visible) {
        return;
    }
    const int groups = ((int)(2.0f * range / TILE) + 2 + GROUP - 1) / GROUP;
    const place_params_t params = {
        .view_proj = view->view_proj,
        .place_eye = { eye.x, eye.y, eye.z, 0.0f },
        .vs_soil_area = render_soil_area(),
        .grid = { p->density, p->range, range, (float)(groups * GROUP / 2) },
        .lod = { 2.0f * view->tan_y / (float)view->height, 0.0f, 0.0f, 0.0f },
    };
    sg_bindings bind = { 0 };
    render_bind(&bind);
    bind.views[VIEW_cover_map] = render_cover_map();
    bind.views[VIEW_types_ssbo] = state.types;
    bind.views[VIEW_rules_ssbo] = state.rules;
    bind.views[VIEW_meshes_ssbo] = state.meshes;
    bind.views[VIEW_items_out_ssbo] = state.items;
    bind.views[VIEW_pieces_out_ssbo] = state.pieces;
    bind.views[VIEW_args_ssbo] = state.args_view;
    sg_begin_pass(&(sg_pass){ .compute = true, .label = "clutter-pass" });
    sg_apply_pipeline(state.place_pip);
    sg_apply_bindings(&bind);
    sg_apply_uniforms(UB_place_params, &SG_RANGE(params));
    sg_dispatch(groups, groups, 1);
    sg_apply_pipeline(state.finish_pip);
    sg_apply_bindings(&(sg_bindings){ .views[VIEW_args_ssbo] = state.args_view });
    sg_dispatch(1, 1, 1);
    sg_end_pass();
}

void clutter_draw(void) {
    if (!state.visible) {
        return;
    }
    sg_bindings bind = { 0 };
    render_bind(&bind);
    bind.views[VIEW_mesh_list_ssbo] = state.pieces;
    bind.views[VIEW_object_verts_ssbo] = state.verts;
    bind.views[VIEW_mesh_indices_ssbo] = state.indices;
    bind.views[VIEW_items_ssbo] = state.items;
    sg_apply_pipeline(state.pip);
    sg_apply_bindings(&bind);
    render_apply_uniforms(RENDER_SCENE);
    sg_draw_indirect(state.args, 0);
}
