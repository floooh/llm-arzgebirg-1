// LLM maintained
#include <stdlib.h>
#include "terrain/rocks.h"
#include "base/noise.h"
#include "world/world.h"
#include "rocks.glsl.h"

#define RANGE (1500.0f)
#define RANGE_COLUMNS (4000.0f)     // a landmark, and it has only a few triangles
#define SHADOW_DIST (900.0f)
#define KEEP (1.2f)                 // factor for the distance, so that nothing is created again and again
#define MAX_SIDE (48)               // triangles along one side of a body

typedef enum { LEVEL_FULL, LEVEL_MEDIUM, LEVEL_LOW, NUM_LEVELS } level_t;

static const struct {
    float dist;                     // from the border of the rock
    float size;                     // of the triangles, in meters
} levels[NUM_LEVELS] = {
    [LEVEL_FULL] = { 70.0f, 0.42f },
    [LEVEL_MEDIUM] = { 300.0f, 1.0f },
    [LEVEL_LOW] = { RANGE, 2.4f },
};

typedef struct {
    gpu_mesh_t mesh;
    level_t level;                  // NUM_LEVELS: no mesh
} rock_t;

static struct {
    sg_pipeline pip;
    rock_t* rocks;
    vec3_t eye;
} state;

void rocks_init(void) {
    state.rocks = malloc((size_t)(world_crags_num() + 1) * sizeof(rock_t));
    for (int i = 0; i < world_crags_num(); i++) {
        state.rocks[i].level = NUM_LEVELS;
    }
    sg_pipeline_desc desc = {
        .shader = sg_make_shader(rocks_shader_desc(sg_query_backend())),
        .index_type = SG_INDEXTYPE_UINT32,
        .cull_mode = SG_CULLMODE_BACK,
        .label = "rocks-pipeline",
    };
    mesh_init_layout(&desc.layout, ATTR_rocks_pos, ATTR_rocks_normal, ATTR_rocks_texcoord, ATTR_rocks_color0);
    state.pip = render_make_pipeline(RENDER_SCENE, &desc);
}

//=== meshes ===================================================================
// The rock is split into cells by its layers and joints, and some cells have weathered more than others. 'p' is the
// position relative to the center.
static float weathering(const crag_body_t* b, vec3_t p, vec3_t size, int seed) {
    const vec3_t n = world_crags_layers();
    // the borders aren't straight, and the layers don't have the same thickness
    const float across = vm_dot(p, n) / size.y + 0.35f * noise2(p.x * 0.23f, p.z * 0.23f, 501);
    const int layer = (int)floorf(across + 0.45f * noise2(across * 0.7f, 0.5f, b->seed + seed));
    const float shift = hash_float(hash2(layer, b->seed + seed));
    const int iu = (int)floorf(vm_dot(p, b->u) / size.x + shift + 0.25f * noise2(p.y * 0.3f, p.z * 0.2f, 502));
    const int iv = (int)floorf(vm_dot(p, b->v) / size.z + 3.0f * shift + 0.25f * noise2(p.y * 0.3f, p.x * 0.2f, 503));
    return hash_float(hash3(layer, iu * 57 + iv, b->seed + seed));
}

// the surface in the direction 'd', 'depth' is 0 to 1 for the cracks
static vec3_t surface(const crag_body_t* b, vec3_t d, bool detail, float* depth) {
    float far = 0.0f;
    for (int k = 0; k < CRAG_BLOCKS; k++) {
        float near = 1e6f;
        for (int i = 0; i < CRAG_PLANES; i++) {
            const crag_plane_t* p = &b->planes[k][i];
            const float c = vm_dot(d, p->normal);
            if (c > 1e-3f) {
                near = fminf(near, p->dist / c);
            }
        }
        far = fmaxf(far, near);
    }
    const vec3_t p = vm_mul(d, far);
    const float big = weathering(b, p, vec3(3.6f, 2.3f, 4.2f), 0);
    const float small = detail ? weathering(b, p, vec3(1.5f, 0.62f, 1.9f), 100) : 0.5f;
    // loose blocks are small
    const float scale = fminf(1.0f, 0.14f * vm_length(b->size));
    *depth = 0.65f * big * big + 0.35f * small;
    return vm_mul(d, far - scale * (1.5f * big * big + 0.55f * small));
}

static void add_triangle(mesh_t* m, const crag_body_t* b, const vec3_t p[3], const float depth[3]) {
    const vec3_t cross = vm_cross(vm_sub(p[1], p[0]), vm_sub(p[2], p[0]));
    if (vm_length(cross) < 1e-6f) {
        return;
    }
    float above[3];
    vec3_t q[3];
    for (int i = 0; i < 3; i++) {
        q[i] = vm_add(b->center, p[i]);
        above[i] = q[i].y - world_ground_height(q[i].x, q[i].z);
    }
    if (fmaxf(above[0], fmaxf(above[1], above[2])) < -0.3f) {
        return;
    }
    const vec3_t normal = vm_normalize(cross);
    // less light below an overhang, and next to the ground
    const float under = 1.0f - 0.45f * sat(-normal.y * 1.5f);
    int idx[3];
    for (int i = 0; i < 3; i++) {
        idx[i] = mesh_vertex(m, &(mesh_vertex_t){
            .pos = q[i], .normal = normal, .uv = vec2(above[i], 0.0f),
            .ao = under * mix(0.5f, 1.0f, smooth(-0.3f, 2.0f, above[i])) * (1.0f - 0.45f * depth[i]),
        });
    }
    mesh_triangle(m, idx[0], idx[1], idx[2]);
}

// one side of a box, which is then moved to the surface
static void add_side(mesh_t* m, const crag_body_t* b, vec3_t n, vec3_t s, vec3_t t, level_t level) {
    const float size = levels[level].size;
    const vec3_t half = b->size;
    const int ns = clampi((int)ceilf(2.0f * fabsf(vm_dot(s, half)) / size), 2, MAX_SIDE);
    const int nt = clampi((int)ceilf(2.0f * fabsf(vm_dot(t, half)) / size), 2, MAX_SIDE);
    static vec3_t points[(MAX_SIDE + 1) * (MAX_SIDE + 1)];
    static float depth[(MAX_SIDE + 1) * (MAX_SIDE + 1)];
    for (int j = 0; j <= nt; j++) {
        for (int i = 0; i <= ns; i++) {
            const float a = 2.0f * (float)i / (float)ns - 1.0f, c = 2.0f * (float)j / (float)nt - 1.0f;
            const vec3_t q = vm_mul(mad3(mad3(n, s, a), t, c), half);
            const vec3_t d = mad3(mad3(vm_mul(b->u, q.x), b->n, q.y), b->v, q.z);
            const int k = j * (ns + 1) + i;
            points[k] = surface(b, vm_normalize(d), level != LEVEL_LOW, &depth[k]);
        }
    }
    for (int j = 0; j < nt; j++) {
        for (int i = 0; i < ns; i++) {
            const int k = j * (ns + 1) + i, k2 = k + ns + 1;
            // the diagonals change their direction, otherwise they look like a pattern
            const bool flip = hash2(k, b->seed) & 1;
            const int idx[6] = { k, k + 1, flip ? k2 : k2 + 1, flip ? k + 1 : k, k2 + 1, k2 };
            for (int e = 0; e < 6; e += 3) {
                const int x = idx[e], y = idx[e + 1], z = idx[e + 2];
                add_triangle(m, b, (vec3_t[3]){ points[x], points[y], points[z] },
                             (float[3]){ depth[x], depth[y], depth[z] });
            }
        }
    }
}

// The texture coordinate tells the shader that this is basalt, and how bright it is.
static int column_vertex(mesh_t* m, const crag_column_t* c, vec3_t pos, vec3_t normal, float ao) {
    const float above = pos.y - world_ground_height(pos.x, pos.z);
    return mesh_vertex(m, &(mesh_vertex_t){
        .pos = pos, .normal = normal, .uv = vec2(above, c->shade),
        .ao = ao * mix(0.55f, 1.0f, smooth(-0.3f, 2.5f, above)),
    });
}

static void add_column(mesh_t* m, const crag_column_t* c, level_t level) {
    const int num = c->num_sides;
    for (int i = 0; i < num; i++) {
        const int k = (i + 1) % num;
        if (c->hidden[i] > 0.98f) {
            continue;
        }
        const vec3_t n = c->planes[i].normal;
        const vec3_t a = vm_lerp(c->bottom[i], c->top[i], c->hidden[i]);
        const vec3_t b = vm_lerp(c->bottom[k], c->top[k], c->hidden[i]);
        const float ao_a = mix(0.35f, 1.0f, c->open[i]), ao_b = mix(0.35f, 1.0f, c->open[k]);
        // the light changes along the column
        const int steps = level == LEVEL_FULL ? 1 + (int)(vm_distance(a, c->top[i]) / 2.5f) : 1;
        int prev_a = 0, prev_b = 0;
        for (int s = 0; s <= steps; s++) {
            const float t = (float)s / (float)steps;
            const int va = column_vertex(m, c, vm_lerp(a, c->top[i], t), n, ao_a);
            const int vb = column_vertex(m, c, vm_lerp(b, c->top[k], t), n, ao_b);
            if (s > 0) {
                mesh_triangle(m, prev_a, prev_b, vb);
                mesh_triangle(m, prev_a, vb, va);
            }
            prev_a = va;
            prev_b = vb;
        }
    }
    // the ends
    for (int end = 0; end < 2; end++) {
        const vec3_t n = c->planes[num + end].normal;
        const vec3_t* ring = end == 0 ? c->top : c->bottom;
        if (n.y < -0.9f) {
            continue;
        }
        int idx[CRAG_SIDES];
        for (int i = 0; i < num; i++) {
            idx[i] = column_vertex(m, c, ring[end == 0 ? i : num - 1 - i], n, 1.0f);
        }
        for (int i = 2; i < num; i++) {
            mesh_triangle(m, idx[0], idx[i - 1], idx[i]);
        }
    }
}

static void build(int index, level_t level) {
    const crag_t* crag = world_crags_get(index);
    rock_t* rock = &state.rocks[index];
    mesh_t m;
    mesh_init(&m);
    const vec3_t x = vec3(1, 0, 0), y = vec3(0, 1, 0), z = vec3(0, 0, 1);
    for (int i = 0; i < crag->num; i++) {
        const crag_body_t* b = world_crags_body(crag->first + i);
        // (u, n, v) is left-handed for some of them
        const bool left = vm_dot(vm_cross(b->u, b->n), b->v) < 0.0f;
        const vec3_t axis[3][3] = { { x, y, z }, { y, z, x }, { z, x, y } };
        for (int k = 0; k < 6; k++) {
            const vec3_t* a = axis[k / 2];
            const vec3_t n = vm_mul(a[0], (k & 1) ? -1.0f : 1.0f);
            const bool swap = ((k & 1) != 0) != left;
            add_side(&m, b, n, swap ? a[2] : a[1], swap ? a[1] : a[2], level);
        }
    }
    for (int i = 0; i < crag->num_columns; i++) {
        add_column(&m, world_crags_column(crag->first_column + i), level);
    }
    if (rock->level != NUM_LEVELS) {
        mesh_destroy(&rock->mesh);
    }
    rock->mesh = mesh_upload(&m, "rock");
    rock->level = level;
}

//=== drawing ==================================================================
static float rock_dist(const crag_t* c) {
    return fmaxf(vm_distance(c->center, state.eye) - c->radius, 0.0f);
}

static float level_dist(const crag_t* c, level_t level) {
    return level == LEVEL_LOW && c->num_columns > 0 ? RANGE_COLUMNS : levels[level].dist;
}

int rocks_update(vec3_t eye, int budget) {
    state.eye = eye;
    int missing = 0;
    for (int i = 0; i < world_crags_num(); i++) {
        rock_t* rock = &state.rocks[i];
        const crag_t* crag = world_crags_get(i);
        const float d = rock_dist(crag);
        level_t level = LEVEL_FULL;
        while (level < NUM_LEVELS && d > level_dist(crag, level) * (rock->level == level ? KEEP : 1.0f)) {
            level++;
        }
        if (level == rock->level) {
            continue;
        }
        if (level == NUM_LEVELS) {
            mesh_destroy(&rock->mesh);
            rock->level = NUM_LEVELS;
        } else if (budget-- > 0) {
            build(i, level);
        } else {
            missing++;
        }
    }
    return missing;
}

static bool is_drawn(int index, float range) {
    const crag_t* c = world_crags_get(index);
    return state.rocks[index].level != NUM_LEVELS && rock_dist(c) < range && render_is_visible(c->center, c->radius);
}

void rocks_draw(render_stage_t stage) {
    if (stage == RENDER_SHADOW) {
        render_begin_meshes(stage);
        for (int i = 0; i < world_crags_num(); i++) {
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
    for (int i = 0; i < world_crags_num(); i++) {
        if (is_drawn(i, RANGE_COLUMNS)) {
            const gpu_mesh_t* mesh = &state.rocks[i].mesh;
            bind.vertex_buffers[0] = mesh->vbuf;
            bind.index_buffer = mesh->ibuf;
            sg_apply_bindings(&bind);
            sg_draw(0, mesh->num_indices, 1);
        }
    }
}
