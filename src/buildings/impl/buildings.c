// LLM maintained
#include <assert.h>
#include <stdlib.h>
#include "buildings/buildings.h"
#include "buildings/impl/details.h"
#include "buildings/impl/props.h"
#include "world/world.h"
#include "world/settlement.h"
#include "world/ground.h"
#include "procgen/building.h"

// Small cells: less is drawn which isn't visible, and creating a detailed mesh doesn't take long. But more draw calls.
#define GRID (256)
#define CELL (WORLD_SIZE / GRID)
#define MAX_CELLS (2048)
#define DETAIL_DIST (230.0f)            // from the border of a cell
#define KEEP_DIST (300.0f)

typedef struct {
    int first, num;                     // in 'order'
    vec3_t center;
    float radius;
    int first_index, num_indices;       // in the simple mesh
    gfx_mesh_t detail;
    int num_solid;                      // indices of the detailed mesh without the flat things on walls
    detail_group_t details;
    bool has_detail;
} cell_t;

static struct {
    cell_t cells[MAX_CELLS];            // only squares of the grid which contain something
    int num_cells;
    mesh_t mesh;                        // only while loading
    gfx_mesh_t simple;                  // all cells in the same order, so that neighbours need only one draw call
    int* order;
    vec3_t eye;
} state;

static int square_of(const placed_building_t* placed) {
    const int x = clampi((int)((placed->pos.x + WORLD_HALF) / CELL), 0, GRID - 1);
    const int z = clampi((int)((placed->pos.z + WORLD_HALF) / CELL), 0, GRID - 1);
    return z * GRID + x;
}

static void sort_buildings(void) {
    const int num = settlement_num_buildings();
    state.order = malloc((size_t)(num + 1) * sizeof(int));
    int* squares = calloc(GRID * GRID, sizeof(int));    // first the number of buildings, then the index of the cell
    for (int i = 0; i < num; i++) {
        squares[square_of(settlement_building(i))]++;
    }
    int first = 0;
    for (int i = 0; i < GRID * GRID; i++) {
        if (squares[i] > 0) {
            assert(state.num_cells < MAX_CELLS);
            state.cells[state.num_cells] = (cell_t){ .first = first };
            first += squares[i];
            squares[i] = state.num_cells++;
        }
    }
    for (int i = 0; i < num; i++) {
        cell_t* c = &state.cells[squares[square_of(settlement_building(i))]];
        state.order[c->first + c->num++] = i;
    }
    free(squares);
    for (int k = 0; k < state.num_cells; k++) {
        cell_t* c = &state.cells[k];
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

// 'flat' and 'details' are NULL for the simple mesh
static void add_cell(mesh_t* m, mesh_t* flat, detail_list_t* details, const cell_t* c) {
    for (int i = 0; i < c->num; i++) {
        const placed_building_t* placed = settlement_building(state.order[c->first + i]);
        const float cy = cosf(placed->yaw), sy = sinf(placed->yaw);
        m->transform = frame44(vec3(cy, 0, -sy), vec3(0, 1, 0), vec3(sy, 0, cy), placed->pos);
        building_mesh(m, flat, details, &placed->building, (mesh_ground_t){ .height = local_ground, .arg = placed });
    }
}

static gfx_mesh_t create_mesh(mesh_t* m, const char* label) {
    const gfx_mesh_t res = gfx_mesh_create(&(gfx_mesh_desc_t){
        .verts = m->verts,
        .verts_size = (size_t)m->num_verts * sizeof(vertex_t),
        .indices = m->indices,
        .num_indices = m->num_indices,
        .label = label,
    });
    mesh_free(m);
    return res;
}

static void create_detail(cell_t* c) {
    detail_list_t details = { 0 };
    mesh_t m, flat;
    mesh_init(&m);
    mesh_init(&flat);
    add_cell(&m, &flat, &details, c);
    c->num_solid = m.num_indices;
    mesh_append(&m, &flat);
    mesh_free(&flat);
    c->detail = create_mesh(&m, "buildings-detail");
    c->details = details_create_group(&details, c->center, c->radius);
    c->has_detail = true;
    detail_list_free(&details);
}

static void destroy_detail(cell_t* c) {
    gfx_mesh_destroy(&c->detail);
    details_destroy_group(&c->details);
    c->has_detail = false;
}

void buildings_build_step(int step) {
    if (step == 0) {
        sort_buildings();
        details_init();
        mesh_init(&state.mesh);
        props_init();
    }
    const int end = state.num_cells * (step + 1) / BUILDINGS_NUM_STEPS;
    for (int i = state.num_cells * step / BUILDINGS_NUM_STEPS; i < end; i++) {
        cell_t* c = &state.cells[i];
        c->first_index = state.mesh.num_indices;
        add_cell(&state.mesh, NULL, NULL, c);
        c->num_indices = state.mesh.num_indices - c->first_index;
    }
    if (step == BUILDINGS_NUM_STEPS - 1) {
        state.simple = create_mesh(&state.mesh, "buildings-simple");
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
        for (int i = 0; i < state.num_cells; i++) {
            cell_t* c = &state.cells[i];
            const float d = cell_dist(c);
            if (c->has_detail && d > KEEP_DIST) {
                destroy_detail(c);
            }
            if (!c->has_detail && d < DETAIL_DIST) {
                missing++;
                if (d < best_dist) {
                    best_dist = d;
                    best = i;
                }
            }
        }
        if (best < 0 || budget-- <= 0) {
            break;
        }
        create_detail(&state.cells[best]);
    }
    return missing;
}

int buildings_update(vec3_t eye, bool all) {
    const int budget = all ? 1000 : 1;
    const int missing = update_cells(eye, budget) + props_update(eye, budget);
    details_begin(eye);
    for (int i = 0; i < state.num_cells; i++) {
        if (state.cells[i].has_detail) {
            details_add(&state.cells[i].details);
        }
    }
    props_add_details();
    details_end();
    return missing;
}

// 'all': also the cells which have a detailed mesh
static void draw_simple(bool all) {
    render_bind_mesh(&state.simple);
    int first = 0, num = 0;
    for (int i = 0; i < state.num_cells; i++) {
        const cell_t* c = &state.cells[i];
        if ((c->has_detail && !all) || !render_is_visible(c->center, c->radius)) {
            continue;
        }
        if (c->first_index != first + num) {
            if (num > 0) {
                render_mesh_part(first, num);
            }
            first = c->first_index;
            num = 0;
        }
        num += c->num_indices;
    }
    if (num > 0) {
        render_mesh_part(first, num);
    }
}

static void draw_detail(bool only_solid) {
    for (int i = 0; i < state.num_cells; i++) {
        const cell_t* c = &state.cells[i];
        if (c->has_detail && render_is_visible(c->center, c->radius)) {
            const int num = only_solid ? c->num_solid : c->detail.num_indices;
            if (num > 0) {
                render_bind_mesh(&c->detail);
                render_mesh_part(0, num);
            }
        }
    }
}

void buildings_draw(render_stage_t stage, int cascade) {
    render_begin_meshes(stage);
    // a pixel of the wide shadow map is about 1 m
    const bool is_wide = stage == RENDER_SHADOW && cascade == SHADOW_WIDE;
    draw_simple(is_wide);
    if (!is_wide) {
        // beams, windows and doors are flat on the wall, only the first shadow map has enough pixels for them
        draw_detail(stage == RENDER_SHADOW && cascade > 0);
    }
    details_draw(stage, cascade);
    // props are smaller than a pixel in the wide shadow map
    if (!is_wide) {
        props_draw(stage);
    }
}
