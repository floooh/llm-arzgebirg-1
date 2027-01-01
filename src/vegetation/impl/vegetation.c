// LLM maintained
#include <assert.h>
#include <stdlib.h>
#include <stddef.h>
#include <string.h>
#include "vegetation/vegetation.h"
#include "vegetation/impl/foliage_map.h"
#include "vegetation/impl/forest.h"
#include "vegetation/impl/plants.h"
#include "vegetation/impl/impostors.h"
#include "render/culling.h"
#include "render/objects.h"
#include "render/tiles.h"
#include "base/common.h"
#include "vegetation.glsl.h"

#define FOREST_GRID (32)                // tiles in the cache, in both directions
#define FOREST_RANGE (2100.0f)          // the terrain contains the trees from here on, see terrain.glsl
#define LOD_FADE (6.0f)
#define MESH_FADE (8.0f)
#define MESH_HEIGHT (20.0f)             // trees which are not as high become impostors earlier, see mesh_part()
#define MIN_MESH_PART (0.625f)          // 50 m, any closer, one can see that a bush is flat and blurred
#define MAX_INSTANCES (8 * 1024)
#define NUM_LISTS (VARIANT_NUM_LODS + 1)   // the last one is for the shadows
#define SHADOW_LIST (VARIANT_NUM_LODS)
#define MAX_CROWN (14.0f)               // radius of the largest tree
#define MAX_GROWTH (1.25f)              // of distant trees, see inst_size() in the shader
#define IN_CROWN_DISTANCE (1.7f)        // see vegetation_distance(), like the height of the eye above the ground
#define SHADOW_MESH_DIST (30.0f)        // impostors cast the shadows behind
#define SHADOW_FADE (10.0f)             // the crown would become brighter at once without this transition

typedef struct {
    bool valid;
    int x, z;
    int num;
    forest_tree_t* trees;
    vec3_t lo, hi;                  // what its impostors fill at most
} forest_tile_t;

typedef struct {
    float pos[3], scale;
    float sin_turn, cos_turn, fade;
    uint8_t look[4];                // tint and width, see forest_tree_t
} instance_t;

typedef struct { int first, num; } range_t;

// Up to this distance, a mesh casts the shadow in the first shadow map, otherwise an impostor. A crown which is high
// above the ground doesn't need it.
static float shadow_mesh_dist(variant_t variant) {
    return variant_is_from_forest(variant) ? -1000.0f : SHADOW_MESH_DIST;
}

// Part of the distance up to which a tree is a mesh: every tree changes at about the same size on the screen. Also in
// vs_impostor. Stumps and stones have no impostor and would disappear.
static float mesh_part(variant_t variant, float height) {
    return variant_is_tree(variant) ? vm_clamp(height / MESH_HEIGHT, MIN_MESH_PART, 1.0f) : 1.0f;
}

static struct {
    meshes_t* meshes;              // the most detailed ones of all variants first
    gfx_mesh_t baked[NUM_TREE_VARIANTS];    // only while loading, for the impostors
    float widths[NUM_VARIANTS];    // of the images for the impostors
    sg_pipeline tree, tree_shadow, impostor, impostor_shadow, impostor_ground;
    range_t lists[NUM_LISTS][NUM_VARIANTS];
    forest_tile_t tiles[FOREST_GRID * FOREST_GRID];
    tiles_t* impostors;                 // the trees of all tiles, with the same index
    int num_near;
    vegetation_params_t params;
    bool small_impostors;               // decided at the start
    impostor_params_t impostor_params;
} state = {
    .params = {
        .trees = true, .plants = true,
    },
};

vegetation_params_t* vegetation_params(void) {
    return &state.params;
}

//=== setup ====================================================================
static void create_meshes(void) {
    meshes_desc_t desc = objects_desc(VARIANT_NUM_LODS * NUM_VARIANTS, "trees");
    desc.max_instances = MAX_INSTANCES;
    desc.instance_stride = sizeof(instance_t);
    desc.instance_attrs[0] = (mesh_attr_t){ offsetof(instance_t, pos), SG_VERTEXFORMAT_FLOAT4 };
    desc.instance_attrs[1] = (mesh_attr_t){ offsetof(instance_t, sin_turn), SG_VERTEXFORMAT_FLOAT3 };
    desc.instance_attrs[2] = (mesh_attr_t){ offsetof(instance_t, look), SG_VERTEXFORMAT_UBYTE4N };
    state.meshes = meshes_create(&desc);
}

static void init_pipelines(void) {
    sg_pipeline_desc tree = {
        .shader = sg_make_shader(tree_shader_desc(sg_query_backend())),
        .alpha_to_coverage_enabled = true,
        .label = "tree-pipeline",
    };
    state.tree = meshes_make_pipeline(state.meshes, RENDER_SCENE, &tree);
    tree.shader = sg_make_shader(tree_shadow_shader_desc(sg_query_backend()));
    tree.label = "tree-shadow-pipeline";
    state.tree_shadow = meshes_make_pipeline(state.meshes, RENDER_SHADOW, &tree);
    static_assert(sizeof(forest_tree_t) == TILES_ITEM_SIZE, "wrong size");
    static const uint16_t quad[6] = { 0, 1, 2, 0, 2, 3 };
    state.impostors = tiles_create(&(tiles_desc_t){
        .max_tiles = COUNTOF(state.tiles),
        .max_items = FOREST_MAX_TREES,
        .shape_verts = 4,
        .indices = quad,
        .num_indices = COUNTOF(quad),
        .label = "forest",
    });
    sg_pipeline_desc impostor = {
        .shader = sg_make_shader(impostor_shader_desc(sg_query_backend())),
        .alpha_to_coverage_enabled = true,
        .label = "impostor-pipeline",
    };
    state.impostor = tiles_make_pipeline(state.impostors, RENDER_SCENE, &impostor);
    impostor.shader = sg_make_shader(impostor_shadow_shader_desc(sg_query_backend()));
    impostor.label = "impostor-shadow-pipeline";
    state.impostor_shadow = tiles_make_pipeline(state.impostors, RENDER_SHADOW, &impostor);
    impostor.shader = sg_make_shader(impostor_ground_shader_desc(sg_query_backend()));
    impostor.label = "impostor-ground-pipeline";
    state.impostor_ground = tiles_make_pipeline(state.impostors, RENDER_GROUND, &impostor);
}

// first the meshes, then pictures of them, then the rest
void vegetation_init(const vegetation_init_t* desc) {
    vegetation_set_quality(desc->quality);
    state.small_impostors = desc->quality == RENDER_QUALITY_LOW;
}

int vegetation_num_steps(void) {
    return NUM_VARIANTS + 2;
}

const char* vegetation_step_name(int step) {
    if (step == NUM_VARIANTS) {
        return "pictures of distant trees";
    }
    return step < NUM_VARIANTS ? variant_name((variant_t)step) : "grass and flowers";
}

// with a small border, so that the smaller mip levels don't contain the next image
static float image_width(const mesh_t* m) {
    float r = 0.0f;
    for (int i = 0; i < m->num_verts; i++) {
        r = fmaxf(r, vm_length(vec2(m->verts[i].pos[0], m->verts[i].pos[2])));
    }
    return 2.12f * r;
}

void vegetation_set_foliage(const pixels_t* color, const pixels_t* normal) {
    foliage_map_init(color, normal);
}

void vegetation_build_step(int step) {
    if (step < NUM_VARIANTS) {
        if (step == 0) {
            create_meshes();
        }
        for (int lod = 0; lod < VARIANT_NUM_LODS; lod++) {
            mesh_t m;
            mesh_init(&m);
            variant_build(&m, (variant_t)step, lod);
            state.widths[step] = lod == 0 ? image_width(&m) : state.widths[step];
            if (lod == 0 && step < NUM_TREE_VARIANTS) {
                state.baked[step] = gfx_mesh_create(&(gfx_mesh_desc_t){
                    .verts = m.verts,
                    .verts_size = (size_t)m.num_verts * sizeof(vertex_t),
                    .indices = m.indices,
                    .num_indices = m.num_indices,
                    .label = "tree-baked",
                });
            }
            objects_write(state.meshes, lod * NUM_VARIANTS + step, &m);
        }
    } else if (step == NUM_VARIANTS) {
        impostors_init(state.baked, state.widths, state.small_impostors ? 64 : 128);
        for (int i = 0; i < NUM_TREE_VARIANTS; i++) {
            gfx_mesh_destroy(&state.baked[i]);
        }
    } else {
        init_pipelines();
        plants_init();
    }
}

void vegetation_set_quality(render_quality_t quality) {
    typedef struct { float density, plant_range, herb_range, lod_dist, mesh_dist; } values_t;
    static const values_t values[RENDER_NUM_QUALITIES] = {
        [RENDER_QUALITY_LOW] = { 0.3f, 30.0f, 30.0f, 18.0f, 55.0f },
        [RENDER_QUALITY_MEDIUM] = { 0.5f, 55.0f, 160.0f, 30.0f, 80.0f },
        [RENDER_QUALITY_HIGH] = { 0.75f, 80.0f, 160.0f, 30.0f, 80.0f },
    };
    state.params.density = values[quality].density;
    state.params.plant_range = values[quality].plant_range;
    state.params.herb_range = values[quality].herb_range;
    state.params.lod_dist = values[quality].lod_dist;
    state.params.mesh_dist = values[quality].mesh_dist;
}

//=== tiles ====================================================================
static forest_tile_t* tile_slot(int x, int z) {
    return &state.tiles[(z & (FOREST_GRID - 1)) * FOREST_GRID + (x & (FOREST_GRID - 1))];
}

static void build_tile(forest_tile_t* t, int x, int z) {
    static forest_tree_t trees[FOREST_MAX_TREES];
    if (t->valid && t->num > 0) {
        free(t->trees);
    }
    *t = (forest_tile_t){ .valid = true, .x = x, .z = z };
    t->num = forest_build_tile(x, z, trees);
    tiles_write(state.impostors, (int)(t - state.tiles), trees, t->num);
    if (t->num == 0) {
        return;
    }
    const size_t size = (size_t)t->num * sizeof(forest_tree_t);
    t->trees = malloc(size);
    memcpy(t->trees, trees, size);
    t->lo = vec3(1e6f, 1e6f, 1e6f);
    t->hi = vec3(-1e6f, -1e6f, -1e6f);
    for (int i = 0; i < t->num; i++) {
        const float* pos = trees[i].pos;
        const float scale = MAX_GROWTH * forest_scale(&trees[i]);
        // the spot on the ground is the widest part, see vs_impostor_ground
        const float reach = fmaxf(0.7f * state.widths[trees[i].variant] * fabsf(forest_width(&trees[i])) * scale, 2.0f);
        const float height = variant_extent(trees[i].variant) * scale;
        t->lo = vm_min(t->lo, vec3(pos[0] - reach, pos[1], pos[2] - reach));
        t->hi = vm_max(t->hi, vec3(pos[0] + reach, pos[1] + height, pos[2] + reach));
    }
}

static float tile_dist(int x, int z, vec3_t eye) {
    const float x0 = (float)x * FOREST_TILE, z0 = (float)z * FOREST_TILE;
    const float dx = fmaxf(fmaxf(x0 - eye.x, eye.x - x0 - FOREST_TILE), 0.0f);
    const float dz = fmaxf(fmaxf(z0 - eye.z, eye.z - z0 - FOREST_TILE), 0.0f);
    return sqrtf(dx * dx + dz * dz);
}

static int update_tiles(vec3_t eye, int budget) {
    const int cx = (int)floorf(eye.x / FOREST_TILE), cz = (int)floorf(eye.z / FOREST_TILE);
    const int r = (int)(FOREST_RANGE / FOREST_TILE) + 1;
    int missing = 0;
    // in rings, starting at the camera
    for (int ring = 0; ring <= r; ring++) {
        for (int z = cz - ring; z <= cz + ring; z++) {
            const bool full = z == cz - ring || z == cz + ring;
            for (int x = cx - ring; x <= cx + ring; x += (full || ring == 0) ? 1 : 2 * ring) {
                forest_tile_t* t = tile_slot(x, z);
                if ((t->valid && t->x == x && t->z == z) || tile_dist(x, z, eye) > FOREST_RANGE) {
                    continue;
                }
                if (budget-- > 0) {
                    build_tile(t, x, z);
                } else {
                    missing++;
                }
            }
        }
    }
    return missing;
}

//=== trees close to the camera ================================================
typedef struct { instance_t inst; float dist; } near_tree_t;

static int compare_near(const void* a, const void* b) {
    const float da = ((const near_tree_t*)a)->dist, db = ((const near_tree_t*)b)->dist;
    return (da > db) - (da < db);
}

static void collect_near(vec3_t eye) {
    static near_tree_t lists[NUM_LISTS][NUM_VARIANTS][512];
    static instance_t all[MAX_INSTANCES];
    int num[NUM_LISTS][NUM_VARIANTS] = { 0 };
    const int cx = (int)floorf(eye.x / FOREST_TILE), cz = (int)floorf(eye.z / FOREST_TILE);
    const float lod_dist = state.params.lod_dist, mesh_dist = state.params.mesh_dist;
    const float range = mesh_dist + MESH_FADE;
    for (int i = 0; i < 9; i++) {
        const int x = cx + i % 3 - 1, z = cz + i / 3 - 1;
        const forest_tile_t* t = tile_slot(x, z);
        if (!t->valid || t->x != x || t->z != z || tile_dist(x, z, eye) > range) {
            continue;
        }
        for (int k = 0; k < t->num; k++) {
            const forest_tree_t* tree = &t->trees[k];
            const vec3_t pos = vec3(tree->pos[0], tree->pos[1], tree->pos[2]);
            const float dist = vm_distance(pos, eye);
            if (dist > range) {
                continue;
            }
            const variant_t v = (variant_t)tree->variant;
            const float scale = forest_scale(tree), turn = (float)tree->turn * (2.0f * VECMATH_PI / 256.0f);
            // In a transition, each pixel shows one of the two levels, see transition() in the shader. When both are
            // visible at the same time, the tree looks much larger.
            // Small ones don't need the details as far away as the high trees.
            const float detail = lod_dist * vm_clamp(variant_extent(v) * scale / 20.0f, 0.25f, 1.0f);
            const float part = mesh_part(v, variant_extent(v) * scale);
            const float near = (dist - detail) / LOD_FADE, far = (dist - part * mesh_dist) / (part * MESH_FADE);
            instance_t inst = {
                .pos = { pos.x, pos.y, pos.z }, .scale = scale,
                .sin_turn = sinf(turn), .cos_turn = cosf(turn),
                .look = { tree->tint[0], tree->tint[1], tree->tint[2], tree->width },
            };
            const float radius = 0.6f * variant_extent(v) * scale;
            const vec3_t center = vec3(pos.x, pos.y + 0.5f * variant_extent(v) * scale, pos.z);
            const bool visible = far < 1.0f && culling_is_visible(CULLING_TREES, RENDER_SCENE, center, radius, radius);
            if (visible && near < 1.0f && num[0][v] < 512) {
                inst.fade = 1.0f + sat(near);
                lists[0][v][num[0][v]++] = (near_tree_t){ inst, dist };
            }
            if (visible && near > 0.0f && num[1][v] < 512) {
                inst.fade = near < 1.0f ? near : 1.0f + sat(far);
                lists[1][v][num[1][v]++] = (near_tree_t){ inst, dist };
            }
            // for the first shadow map, see vs_impostor_shadow
            const float shadow = (dist - shadow_mesh_dist(v) - radius) / SHADOW_FADE;
            if (shadow < 1.0f && num[SHADOW_LIST][v] < 512
                && render_is_in_shadow_map(0, center, radius)) {
                inst.fade = 1.0f + sat(shadow);
                lists[SHADOW_LIST][v][num[SHADOW_LIST][v]++] = (near_tree_t){ inst, dist };
            }
        }
    }
    int total = 0;
    state.num_near = 0;
    for (int l = 0; l < NUM_LISTS; l++) {
        for (int v = 0; v < NUM_VARIANTS; v++) {
            const int n = num[l][v] < MAX_INSTANCES - total ? num[l][v] : MAX_INSTANCES - total;
            state.lists[l][v] = (range_t){ total, n };
            // the trees behind the first ones are hidden by the depth test
            qsort(lists[l][v], (size_t)n, sizeof(near_tree_t), compare_near);
            for (int i = 0; i < n; i++) {
                all[total + i] = lists[l][v][i].inst;
            }
            total += n;
            state.num_near += l < VARIANT_NUM_LODS ? n : 0;
        }
    }
    meshes_write_instances(state.meshes, all, total);
}

int vegetation_update(vec3_t eye, bool all) {
    const int missing = update_tiles(eye, all ? 10000 : 2)
        + plants_update(eye, all, state.params.plant_range, state.params.herb_range);
    collect_near(eye);
    const vec3_t sun = render_sun_dir();
    const vec2_t dir = vm_normalize(vec2(sun.x, sun.z));
    state.impostor_params = (impostor_params_t){
        .range = { state.params.mesh_dist, MESH_FADE, FOREST_RANGE, state.params.density },
        .light_dir = { dir.x, dir.y, 0.0f, SHADOW_FADE },
    };
    static_assert(NUM_TREE_VARIANTS < COUNTOF(state.impostor_params.size), "the last one must be empty");
    for (int i = 0; i < NUM_TREE_VARIANTS; i++) {
        const variant_t v = (variant_t)i;
        state.impostor_params.size[i] = vec4(state.widths[i], variant_extent(v), shadow_mesh_dist(v), 0.0f);
    }
    return missing;
}

int vegetation_num_trees(void) {
    return state.num_near;
}

//=== drawing ==================================================================
static int add_draws(mesh_draw_t* draws, int num, int list) {
    const int lod = list == SHADOW_LIST ? 1 : list;
    for (int v = 0; v < NUM_VARIANTS; v++) {
        const range_t range = state.lists[list][v];
        if (range.num > 0) {
            draws[num++] = (mesh_draw_t){
                .index = lod * NUM_VARIANTS + v,
                .first_instance = range.first,
                .num_instances = range.num,
            };
        }
    }
    return num;
}

static void draw_meshes(render_stage_t stage) {
    mesh_draw_t draws[VARIANT_NUM_LODS * NUM_VARIANTS];
    int num = 0;
    sg_bindings bind = { 0 };
    if (stage == RENDER_SHADOW) {
        num = add_draws(draws, num, SHADOW_LIST);
    } else {
        for (int lod = 0; lod < VARIANT_NUM_LODS; lod++) {
            num = add_draws(draws, num, lod);
        }
        render_bind(&bind);
    }
    foliage_map_bind(&bind, VIEW_foliage_map, stage == RENDER_SCENE ? VIEW_foliage_normal : -1, SMP_foliage_smp);
    sg_apply_pipeline(stage == RENDER_SHADOW
        ? state.tree_shadow : render_scene_pipeline(state.tree, tree_debug_shader_desc(sg_query_backend())));
    render_apply_uniforms(stage);
    meshes_draw(state.meshes, &bind, draws, num);
}

typedef struct { const forest_tile_t* tile; float dist; } tile_order_t;

static int compare_tiles(const void* a, const void* b) {
    const float da = ((const tile_order_t*)a)->dist, db = ((const tile_order_t*)b)->dist;
    return (da > db) - (da < db);
}

static void draw_impostors(render_stage_t stage, int cascade) {
    static tile_order_t order[COUNTOF(state.tiles)];
    static tile_draw_t list[COUNTOF(state.tiles)];
    const vec3_t eye = render_view()->eye;
    sg_bindings bind = { 0 };
    if (stage == RENDER_SCENE) {
        render_bind(&bind);
        impostors_bind(&bind, VIEW_impostor_color, VIEW_impostor_normal, SMP_impostor_smp);
        sg_apply_pipeline(render_scene_pipeline(state.impostor, impostor_debug_shader_desc(sg_query_backend())));
    } else if (stage == RENDER_SHADOW) {
        impostors_bind(&bind, VIEW_impostor_color, -1, SMP_impostor_smp);
        sg_apply_pipeline(state.impostor_shadow);
    } else {
        sg_apply_pipeline(state.impostor_ground);
    }
    render_apply_uniforms(stage);
    impostor_params_t params = state.impostor_params;
    // the trees which are closer are drawn as meshes
    params.light_dir.z = stage == RENDER_SHADOW && cascade == 0 ? 0.0f : -1000.0f;
    // the pixels of the wide shadow map are too large for a pattern
    params.thick.x = stage == RENDER_SHADOW && cascade < SHADOW_WIDE ? 1.0f : 0.0f;
    sg_apply_uniforms(UB_impostor_params, &SG_RANGE(params));
    int num_tiles = 0;
    for (int i = 0; i < COUNTOF(state.tiles); i++) {
        const forest_tile_t* t = &state.tiles[i];
        if (!t->valid || t->num == 0) {
            continue;
        }
        const float dist = tile_dist(t->x, t->z, eye);
        if (dist > FOREST_RANGE) {
            continue;
        }
        // The sphere contains the whole square, not only its trees. The tests for shadows need this reserve.
        const vec3_t center =
            vec3(((float)t->x + 0.5f) * FOREST_TILE, 0.5f * (t->lo.y + t->hi.y), ((float)t->z + 0.5f) * FOREST_TILE);
        const float radius = 0.72f * FOREST_TILE + 0.5f * (t->hi.y - t->lo.y);
        if (stage == RENDER_SCENE ? !culling_is_box_visible(CULLING_FOREST, center, radius, t->lo, t->hi)
            : !render_is_visible(center, radius)) {
            continue;
        }
        order[num_tiles++] = (tile_order_t){ t, dist };
    }
    // near trees first, so that the ones behind them are hidden by the depth test
    qsort(order, (size_t)num_tiles, sizeof(order[0]), compare_tiles);
    for (int i = 0; i < num_tiles; i++) {
        const forest_tile_t* t = order[i].tile;
        const float dist = order[i].dist;
        // trees are sorted by rank, see inst_size() in the shader
        const float keep = mix(1.0f, state.params.density, smooth(FOREST_RANGE * 0.2f, FOREST_RANGE * 0.75f, dist));
        list[i] = (tile_draw_t){
            .index = (int)(t - state.tiles),
            .num = clampi((int)(sat(keep + 0.06f) * (float)t->num) + 8, 0, t->num),
        };
    }
    tiles_draw(state.impostors, &bind, list, num_tiles);
}

void vegetation_draw(render_stage_t stage, int cascade) {
    const bool trees = state.params.trees;
    if (stage == RENDER_SHADOW) {
        if (trees && cascade == 0) {
            draw_meshes(stage);
        }
        if (trees) {
            // also for the first shadow map: with a low sun, the shadows of trees far away reach the camera
            draw_impostors(stage, cascade);
        }
        return;
    }
    if (stage == RENDER_GROUND) {
        if (trees) {
            draw_impostors(stage, 0);
        }
        return;
    }
    if (trees) {
        draw_meshes(stage);
    }
    if (state.params.plants) {
        plants_draw();
    }
    if (trees) {
        draw_impostors(stage, 0);
    }
}

static float trunk_radius(const forest_tree_t* t) {
    return variant_trunk(t->variant) * forest_scale(t) * fabsf(forest_width(t));
}

static void push_from_tile(vec3_t* pos, float radius, int x, int z) {
    const forest_tile_t* t = tile_slot(x, z);
    if (!t->valid || t->x != x || t->z != z) {
        return;
    }
    for (int i = 0; i < t->num; i++) {
        const forest_tree_t* tree = &t->trees[i];
        const float r = trunk_radius(tree) + radius;
        const float dx = pos->x - tree->pos[0], dz = pos->z - tree->pos[2], d = sqrtf(dx * dx + dz * dz);
        const bool is_close = d < r && d > 1e-3f && pos->y < tree->pos[1] + 2.0f;
        if (is_close && variant_is_solid(tree->variant, forest_scale(tree))) {
            pos->x = tree->pos[0] + dx / d * r;
            pos->z = tree->pos[2] + dz / d * r;
        }
    }
}

void vegetation_push(vec3_t* pos, float radius) {
    // rocks can extend over the border of their tile
    const float r = radius + 2.0f;
    const int x0 = (int)floorf((pos->x - r) / FOREST_TILE), x1 = (int)floorf((pos->x + r) / FOREST_TILE);
    const int z0 = (int)floorf((pos->z - r) / FOREST_TILE), z1 = (int)floorf((pos->z + r) / FOREST_TILE);
    for (int z = z0; z <= z1; z++) {
        for (int x = x0; x <= x1; x++) {
            push_from_tile(pos, radius, x, z);
        }
    }
}

static float tile_distance(vec3_t pos, float max, int x, int z) {
    const forest_tile_t* t = tile_slot(x, z);
    if (!t->valid || t->x != x || t->z != z) {
        return max;
    }
    float res = max;
    for (int i = 0; i < t->num; i++) {
        const forest_tree_t* tree = &t->trees[i];
        const float scale = forest_scale(tree);
        const float dx = pos.x - tree->pos[0], dz = pos.z - tree->pos[2], d = sqrtf(dx * dx + dz * dz);
        const float dy = fmaxf(pos.y - tree->pos[1] - variant_extent(tree->variant) * scale, 0.0f);
        const float crown = fmaxf(d - variant_crown(tree->variant) * scale * fabsf(forest_width(tree)), 0.0f);
        const float trunk = fmaxf(d - trunk_radius(tree), 0.0f);
        res = fminf(res, fmaxf(sqrtf(crown * crown + dy * dy), fminf(trunk, IN_CROWN_DISTANCE)));
    }
    return res;
}

float vegetation_distance(vec3_t pos, float max) {
    const float r = max + MAX_CROWN;
    const int x0 = (int)floorf((pos.x - r) / FOREST_TILE), x1 = (int)floorf((pos.x + r) / FOREST_TILE);
    const int z0 = (int)floorf((pos.z - r) / FOREST_TILE), z1 = (int)floorf((pos.z + r) / FOREST_TILE);
    float res = max;
    for (int z = z0; z <= z1; z++) {
        for (int x = x0; x <= x1; x++) {
            res = fminf(res, tile_distance(pos, max, x, z));
        }
    }
    return res;
}
