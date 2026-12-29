// LLM maintained
#include <stdlib.h>
#include "buildings/buildings.h"
#include "buildings/impl/props.h"
#include "world/world.h"
#include "world/settlement.h"
#include "world/ground.h"
#include "procgen/building.h"

#define GRID (96)
#define CELL (WORLD_SIZE / GRID)
#define DETAIL_DIST (230.0f)            // from the border of a cell
#define KEEP_DIST (300.0f)

typedef struct {
    int first, num;                     // in 'order'
    vec3_t center;
    float radius;
    gfx_mesh_t simple, detail;
    bool has_detail;
} cell_t;

static struct {
    cell_t cells[GRID * GRID];
    int used[GRID * GRID], num_used;    // cells which contain something
    int* order;
    vec3_t eye;
} state;

static int cell_of(const placed_building_t* placed) {
    const int x = clampi((int)((placed->pos.x + WORLD_HALF) / CELL), 0, GRID - 1);
    const int z = clampi((int)((placed->pos.z + WORLD_HALF) / CELL), 0, GRID - 1);
    return z * GRID + x;
}

static void sort_buildings(void) {
    const int num = settlement_num_buildings();
    state.order = malloc((size_t)(num + 1) * sizeof(int));
    for (int i = 0; i < num; i++) {
        state.cells[cell_of(settlement_building(i))].num++;
    }
    int first = 0;
    for (int i = 0; i < GRID * GRID; i++) {
        cell_t* c = &state.cells[i];
        c->first = first;
        first += c->num;
        if (c->num > 0) {
            state.used[state.num_used++] = i;
        }
        c->num = 0;
    }
    for (int i = 0; i < num; i++) {
        cell_t* c = &state.cells[cell_of(settlement_building(i))];
        state.order[c->first + c->num++] = i;
    }
    for (int k = 0; k < state.num_used; k++) {
        cell_t* c = &state.cells[state.used[k]];
        vec3_t lo = vec3(1e6f, 1e6f, 1e6f), hi = vec3(-1e6f, -1e6f, -1e6f);
        for (int i = 0; i < c->num; i++) {
            const placed_building_t* placed = settlement_building(state.order[c->first + i]);
            const building_t* b = &placed->building;
            const float r = 0.5f * (b->w + b->d) + 1.0f;
            lo = vm_min(lo, vm_sub(placed->pos, vec3(r, 3.0f, r)));
            hi = vm_max(hi, vm_add(placed->pos, vec3(r, 2.0f * b->h + 2.0f * b->d, r)));
        }
        c->center = vm_lerp(lo, hi, 0.5f);
        c->radius = 0.5f * vm_distance(lo, hi);
    }
}

static float local_ground(float x, float z, const void* arg) {
    const placed_building_t* placed = arg;
    const vec2_t p = placed_to_world(placed, x, z);
    return ground_height(p.x, p.y) - placed->pos.y;
}

static gfx_mesh_t build_cell(const cell_t* c, bool detail) {
    mesh_t m;
    mesh_init(&m);
    for (int i = 0; i < c->num; i++) {
        const placed_building_t* placed = settlement_building(state.order[c->first + i]);
        const float cy = cosf(placed->yaw), sy = sinf(placed->yaw);
        m.transform = frame44(vec3(cy, 0, -sy), vec3(0, 1, 0), vec3(sy, 0, cy), placed->pos);
        building_mesh(&m, &placed->building, (mesh_ground_t){ .height = local_ground, .arg = placed }, detail);
    }
    const gfx_mesh_t res = gfx_mesh_create(&(gfx_mesh_desc_t){
        .verts = m.verts,
        .verts_size = (size_t)m.num_verts * sizeof(vertex_t),
        .indices = m.indices,
        .num_indices = m.num_indices,
        .label = detail ? "buildings-detail" : "buildings-simple",
    });
    mesh_free(&m);
    return res;
}

void buildings_build_step(int step) {
    if (step == 0) {
        sort_buildings();
        props_init();
    }
    for (int i = step; i < state.num_used; i += BUILDINGS_NUM_STEPS) {
        cell_t* c = &state.cells[state.used[i]];
        c->simple = build_cell(c, false);
    }
}

static float cell_dist(const cell_t* c) {
    return fmaxf(vm_distance(c->center, state.eye) - c->radius, 0.0f);
}

// creates up to 'budget' detailed meshes, returns the number of missing meshes
static int update_cells(vec3_t eye, int budget) {
    state.eye = eye;
    int missing = 0;
    while (true) {
        int best = -1;
        float best_dist = DETAIL_DIST;
        missing = 0;
        for (int i = 0; i < state.num_used; i++) {
            cell_t* c = &state.cells[state.used[i]];
            const float d = cell_dist(c);
            if (c->has_detail && d > KEEP_DIST) {
                gfx_mesh_destroy(&c->detail);
                c->has_detail = false;
            }
            if (!c->has_detail && d < DETAIL_DIST) {
                missing++;
                if (d < best_dist) {
                    best_dist = d;
                    best = state.used[i];
                }
            }
        }
        if (best < 0 || budget-- <= 0) {
            break;
        }
        state.cells[best].detail = build_cell(&state.cells[best], true);
        state.cells[best].has_detail = true;
    }
    return missing;
}

int buildings_update(vec3_t eye, bool all) {
    const int budget = all ? 1000 : 1;
    return update_cells(eye, budget) + props_update(eye, budget);
}

void buildings_draw(render_stage_t stage, int cascade) {
    render_begin_meshes(stage);
    for (int i = 0; i < state.num_used; i++) {
        const cell_t* c = &state.cells[state.used[i]];
        const gfx_mesh_t* mesh = c->has_detail ? &c->detail : &c->simple;
        if (mesh->num_indices > 0 && render_is_visible(c->center, c->radius)) {
            render_mesh(mesh);
        }
    }
    // props are smaller than a pixel in the wide shadow map
    if (stage != RENDER_SHADOW || cascade != SHADOW_WIDE) {
        props_draw(stage);
    }
}
