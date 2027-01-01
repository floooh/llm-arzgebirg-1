// LLM maintained
#include <assert.h>
#include <stdlib.h>
#include "buildings/buildings.h"
#include "buildings/impl/details.h"
#include "buildings/impl/props.h"
#include "render/culling.h"
#include "render/horizon.h"
#include "render/objects.h"
#include "world/world.h"
#include "world/settlement.h"
#include "world/ground.h"
#include "procgen/building.h"

// Small cells: less is drawn which isn't visible, and creating a detailed mesh doesn't take long. But more draw calls.
#define GRID (256)
#define CELL (WORLD_SIZE / GRID)
#define MAX_CELLS (2048)
#define MAX_DRAWS (4 * 1024)
#define DETAIL_DIST (230.0f)            // from the border of a cell
#define KEEP_DIST (300.0f)
#define SIMPLE_MESH (0)                 // the detailed mesh of cell i has the index 1 + i
#define MAX_GAP (3 * 128)               // indices, drawing so few which aren't needed is cheaper than another draw

typedef struct {
    int building;                       // index in settlement.h
    int end_simple;                     // in the simple mesh, it starts where the last building ends
    // only for cells with a detailed mesh
    vec3_t center;
    float radius;
    int end_solid;                      // the same in the detailed mesh
    int end_flat;                       // and for what is flat on a wall, from the end of the solid part of the cell
} cell_building_t;

typedef struct {
    int first, num;                     // in 'buildings'
    vec3_t center;
    float radius;
    vec3_t lo, hi;                      // what the meshes really fill, 'hi' is below 'lo' if there are none
    int first_index, num_indices;       // in the simple mesh
    int num_solid_indices;              // in the detailed mesh, what is flat on a wall comes after them
    detail_group_t details;
    bool has_detail;
} cell_t;

static struct {
    cell_t cells[MAX_CELLS];            // only squares of the grid which contain something
    int num_cells;
    mesh_t mesh;                        // only while loading
    // The first one is simple and contains all cells in the same order, so that neighbours need only one draw call. The
    // others are the detailed ones.
    meshes_t* meshes;
    cell_building_t* buildings;         // sorted by cell
    vec3_t eye;
} state;

static int square_of(const placed_building_t* placed) {
    const int x = clampi((int)((placed->pos.x + WORLD_HALF) / CELL), 0, GRID - 1);
    const int z = clampi((int)((placed->pos.z + WORLD_HALF) / CELL), 0, GRID - 1);
    return z * GRID + x;
}

static void sort_buildings(void) {
    const int num = settlement_num_buildings();
    state.buildings = calloc((size_t)num + 1, sizeof(cell_building_t));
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
        state.buildings[c->first + c->num++].building = i;
    }
    free(squares);
    for (int k = 0; k < state.num_cells; k++) {
        cell_t* c = &state.cells[k];
        vec3_t lo = vec3(1e6f, 1e6f, 1e6f), hi = vec3(-1e6f, -1e6f, -1e6f);
        for (int i = 0; i < c->num; i++) {
            const placed_building_t* placed = settlement_building(state.buildings[c->first + i].building);
            const building_t* b = &placed->building;
            const float r = 0.5f * (b->w + b->d) + 1.0f;
            lo = vm_min(lo, vm_sub(placed->pos, vec3(r, 3.0f, r)));
            hi = vm_max(hi, vm_add(placed->pos, vec3(r, 2.0f * b->h + 2.0f * b->d, r)));
        }
        c->center = vm_lerp(lo, hi, 0.5f);
        c->radius = 0.5f * vm_distance(lo, hi);
        c->lo = vec3(1e6f, 1e6f, 1e6f);
        c->hi = vec3(-1e6f, -1e6f, -1e6f);
    }
}

static float local_ground(float x, float z, const void* arg) {
    const placed_building_t* placed = arg;
    const vec2_t p = placed_to_world(placed, x, z);
    return ground_height(p.x, p.y) - placed->pos.y;
}

// makes the box larger for all vertices from 'first' on
static void add_to_box(vec3_t* lo, vec3_t* hi, const mesh_t* m, int first) {
    for (int i = first; i < m->num_verts; i++) {
        const vertex_t* v = &m->verts[i];
        const vec3_t p = vec3(v->pos[0], v->pos[1], v->pos[2]);
        *lo = vm_min(*lo, p);
        *hi = vm_max(*hi, p);
    }
}

// around all vertices of the building, they start at 'first' and 'first_flat'
static void set_sphere(cell_building_t* item, const mesh_t* m, int first, const mesh_t* flat, int first_flat) {
    vec3_t lo = vec3(1e6f, 1e6f, 1e6f), hi = vec3(-1e6f, -1e6f, -1e6f);
    add_to_box(&lo, &hi, m, first);
    add_to_box(&lo, &hi, flat, first_flat);
    item->center = vm_lerp(lo, hi, 0.5f);
    item->radius = 0.5f * vm_distance(lo, hi);
}

// 'flat' and 'details' are NULL for the simple mesh
static void add_cell(mesh_t* m, mesh_t* flat, detail_list_t* details, const cell_t* c) {
    for (int i = 0; i < c->num; i++) {
        cell_building_t* item = &state.buildings[c->first + i];
        const placed_building_t* placed = settlement_building(item->building);
        const int first_vert = m->num_verts, first_flat = flat ? flat->num_verts : 0;
        const float cy = cosf(placed->yaw), sy = sinf(placed->yaw);
        m->transform = frame44(vec3(cy, 0, -sy), vec3(0, 1, 0), vec3(sy, 0, cy), placed->pos);
        building_mesh(m, flat, details, &placed->building, (mesh_ground_t){ .height = local_ground, .arg = placed });
        if (flat) {
            item->end_solid = m->num_indices;
            item->end_flat = flat->num_indices;
            set_sphere(item, m, first_vert, flat, first_flat);
        } else {
            item->end_simple = m->num_indices;
        }
    }
}

static int detail_mesh_of(const cell_t* c) {
    return 1 + (int)(c - state.cells);
}

static void create_detail(cell_t* c) {
    detail_list_t details = { 0 };
    mesh_t m, flat;
    mesh_init(&m);
    mesh_init(&flat);
    add_cell(&m, &flat, &details, c);
    c->num_solid_indices = m.num_indices;
    mesh_append(&m, &flat);
    mesh_free(&flat);
    add_to_box(&c->lo, &c->hi, &m, 0);
    objects_write(state.meshes, detail_mesh_of(c), &m);
    c->details = details_create_group(&details, c->center, c->radius);
    c->has_detail = true;
    detail_list_free(&details);
}

static void destroy_detail(cell_t* c) {
    meshes_remove(state.meshes, detail_mesh_of(c));
    details_destroy_group(&c->details);
    c->has_detail = false;
}

void buildings_build_step(int step) {
    if (step == 0) {
        sort_buildings();
        details_init();
        mesh_init(&state.mesh);
        state.meshes = objects_create(1 + state.num_cells, 0, 0, "buildings");
        props_init();
    }
    const int end = state.num_cells * (step + 1) / BUILDINGS_NUM_STEPS;
    for (int i = state.num_cells * step / BUILDINGS_NUM_STEPS; i < end; i++) {
        cell_t* c = &state.cells[i];
        const int first_vert = state.mesh.num_verts;
        c->first_index = state.mesh.num_indices;
        add_cell(&state.mesh, NULL, NULL, c);
        add_to_box(&c->lo, &c->hi, &state.mesh, first_vert);
        c->num_indices = state.mesh.num_indices - c->first_index;
    }
    if (step == BUILDINGS_NUM_STEPS - 1) {
        objects_write(state.meshes, SIMPLE_MESH, &state.mesh);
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

typedef struct { mesh_draw_t items[MAX_DRAWS]; int num; } draw_list_t;

static void add_draw(draw_list_t* list, int index, int first, int end) {
    if (first == end) {
        return;
    }
    mesh_draw_t* last = list->num > 0 ? &list->items[list->num - 1] : NULL;
    if (last && last->index == index && first - (last->first + last->num) <= MAX_GAP) {
        last->num = end - last->first;
        return;
    }
    assert(list->num < MAX_DRAWS);
    list->items[list->num++] = (mesh_draw_t){ .index = index, .first = first, .num = end - first };
}

// Only the buildings of a cell which throw a visible shadow: a cell is nearly as large as the first shadow map. Without
// the things which are flat on a wall, their shadows would only be a few centimeters wide.
static void add_shadow_draws(draw_list_t* simple, draw_list_t* detailed, const cell_t* c, int cascade) {
    int first = 0, first_simple = c->first_index;
    for (int i = 0; i < c->num; i++) {
        const cell_building_t* item = &state.buildings[c->first + i];
        if (render_is_visible(item->center, item->radius)) {
            // The pixels of the second shadow map are 15 cm wide. Gardens, carts and so on don't have a simple mesh.
            if (cascade > 0 && item->end_simple > first_simple) {
                add_draw(simple, SIMPLE_MESH, first_simple, item->end_simple);
            } else {
                add_draw(detailed, detail_mesh_of(c), first, item->end_solid);
            }
        }
        first = item->end_solid;
        first_simple = item->end_simple;
    }
}

// Only the buildings in the picture: when the camera is in a cell or close to it, many of them are beside or behind it.
static void add_scene_draws(draw_list_t* detailed, const cell_t* c) {
    // the solid parts of all buildings come first, then the flat ones
    for (int part = 0; part < 2; part++) {
        const int start = part == 0 ? 0 : c->num_solid_indices;
        int first = start;
        for (int i = 0; i < c->num; i++) {
            const cell_building_t* item = &state.buildings[c->first + i];
            const int end = start + (part == 0 ? item->end_solid : item->end_flat);
            if (render_is_visible(item->center, item->radius)) {
                add_draw(detailed, detail_mesh_of(c), first, end);
            }
            first = end;
        }
    }
}

static bool is_cell_visible(const cell_t* c, render_stage_t stage) {
    const bool is_inside = render_is_visible(c->center, c->radius);
    if (stage != RENDER_SCENE) {
        // a building behind a hill can throw a shadow on the hill
        return is_inside;
    }
    const bool is_hidden = is_inside && horizon_is_hidden(c->lo, c->hi);
    culling_add(
        CULLING_BUILDINGS, is_hidden ? CULLING_OBSCURED : (is_inside ? CULLING_DRAWN : CULLING_OUTSIDE),
        vec2(c->center.x, c->center.z), c->radius
    );
    return is_inside && !is_hidden;
}

void buildings_draw(render_stage_t stage, int cascade) {
    static draw_list_t simple, detailed;
    simple.num = detailed.num = 0;
    // a pixel of the wide shadow map is about 1 m
    const bool is_wide = stage == RENDER_SHADOW && cascade == SHADOW_WIDE;
    for (int i = 0; i < state.num_cells; i++) {
        const cell_t* c = &state.cells[i];
        if (!is_cell_visible(c, stage)) {
            continue;
        }
        if (is_wide || !c->has_detail) {
            add_draw(&simple, SIMPLE_MESH, c->first_index, c->first_index + c->num_indices);
        } else if (stage == RENDER_SHADOW) {
            add_shadow_draws(&simple, &detailed, c, cascade);
        } else {
            add_scene_draws(&detailed, c);
        }
    }
    objects_draw(state.meshes, stage, simple.items, simple.num);
    objects_draw(state.meshes, stage, detailed.items, detailed.num);
    // everything else is smaller than a pixel in the wide shadow map
    if (!is_wide) {
        details_draw(stage, cascade);
        props_draw(stage);
    }
}
