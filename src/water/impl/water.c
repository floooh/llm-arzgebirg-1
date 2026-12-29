// LLM maintained
#include <stdlib.h>
#include <stddef.h>
#include "water/water.h"
#include "sky/sky.h"
#include "render/meshes.h"
#include "world/ground.h"
#include "world/streams.h"
#include "water.glsl.h"

#define ACROSS (3)              // vertices from one bank to the other
#define SECTION_INDICES ((ACROSS - 1) * 6)
#define PART_SECTIONS (32)      // a smaller part has less water outside of the picture, but more draw calls
#define NEAR_DIST (70.0f)       // closer sections are replaced by detailed ones
#define MAX_NEAR (96)          // there are at most 86 so close to a point on the water
#define NEAR_ALONG (24)         // at most this many quads of a detailed section
#define NEAR_STEP (0.45f)       // width of its quads
#define NEAR_MAX_ACROSS (48)
#define NEAR_MAX_VERTS ((NEAR_ALONG + 1) * (NEAR_MAX_ACROSS + 1))
#define NEAR_MAX_INDICES (NEAR_ALONG * NEAR_MAX_ACROSS * 6)
#define SPEED_REF (1.2f)        // the waves in the shader move with this speed
#define MIN_SPEED (0.45f)
#define MAX_SPEED (2.6f)

typedef struct {
    float pos[3];
    float across, along;        // across: -1 to 1 between the banks, along: see init_flow()
    float width, speed;
    float dir[2];               // where the water flows to
    float depth;
} water_vertex_t;

// the water between two points of a stream
typedef struct {
    vec2_t pos;
    float radius;
    int stream;
} section_t;

// neighbouring sections of the same stream, only visible parts are drawn
typedef struct {
    vec3_t center;
    float radius;
    int first, num;             // sections
} part_t;

typedef struct {
    int section;                // -1: free
    int num_indices;
    vec3_t center;
    float radius;
} near_t;

static struct {
    sg_pipeline pip;
    meshes_t* coarse;           // one mesh with all sections, with less detail
    meshes_t* detailed;         // for near[], with the same index
    // needed for the detailed sections
    water_vertex_t* verts;
    section_t* sections;
    int* section_verts;         // the first vertex of the lower end
    int num_sections;
    part_t* parts;
    int num_parts;
    near_t near[MAX_NEAR];
    int list[MAX_NEAR], num_list;   // sections in the order of the coarse mesh
    mesh_draw_t* draws;
} state;

// the edge of the water is hidden in the ground, and the shore of a river is more irregular
static float bank_reach(float width) {
    return fminf(0.70f + 0.065f * width, 1.6f);
}

// Water is fast where it's steep and deep (Manning's formula). 'along' is the time which it needs to the mouth: in the
// shader the waves are moved by the same time everywhere, so they follow the speed, and are longer where it's fast.
static void init_flow(const stream_point_t* p, int num, float* speed, float* along) {
    for (int i = 0; i < num; i++) {
        const int lo = i > 2 ? i - 2 : 0, hi = i < num - 3 ? i + 2 : num - 1;
        const float slope = fmaxf(p[hi].level - p[lo].level, 0.0f) / fmaxf(vm_distance(p[hi].pos, p[lo].pos), 0.1f);
        const float depth = 0.10f + 0.06f * p[i].width;
        speed[i] = vm_clamp(22.0f * powf(depth, 0.667f) * sqrtf(slope), MIN_SPEED, MAX_SPEED);
    }
    for (int pass = 0; pass < 6; pass++) {
        for (int i = 1; i < num - 1; i++) {
            speed[i] = 0.25f * (speed[i - 1] + speed[i + 1]) + 0.5f * speed[i];
        }
    }
    along[0] = 0.0f;
    for (int i = 1; i < num; i++) {
        along[i] = along[i - 1] + vm_distance(p[i].pos, p[i - 1].pos) * 2.0f * SPEED_REF / (speed[i] + speed[i - 1]);
    }
}

static void add_stream(int index, water_vertex_t* verts, int* num_verts, uint32_t* indices, int* num_indices,
                       float* speed, float* along) {
    const stream_t* s = streams_get(index);
    const stream_point_t* p = &streams_points()[s->first];
    init_flow(p, s->num, speed, along);
    for (int i = 0; i < s->num; i++) {
        const stream_point_t* a = &p[i > 0 ? i - 1 : 0];
        const stream_point_t* b = &p[i < s->num - 1 ? i + 1 : i];
        const float len = fmaxf(vm_distance(a->pos, b->pos), 0.01f);
        const vec2_t up = vm_mul(vm_sub(b->pos, a->pos), 1.0f / len);
        const float half = 0.5f * p[i].width + bank_reach(p[i].width);
        for (int k = 0; k < ACROSS; k++) {
            const float t = 2.0f * step01(k, ACROSS) - 1.0f, r = 0.5f * p[i].width;
            verts[(*num_verts)++] = (water_vertex_t){
                .pos = { p[i].pos.x - up.y * t * half, p[i].level, p[i].pos.y + up.x * t * half },
                .across = t * half / r,
                .along = along[i],
                .width = p[i].width,
                .speed = speed[i],
                .dir = { -up.x, -up.y },
                .depth = (0.18f + 0.12f * fminf(r, 7.0f)) * fmaxf(1.0f - (t * half / r) * (t * half / r), 0.0f),
            };
        }
        if (i > 0) {
            state.section_verts[state.num_sections] = *num_verts - 2 * ACROSS;
            state.sections[state.num_sections++] = (section_t){
                .pos = vm_lerp(p[i - 1].pos, p[i].pos, 0.5f),
                .radius = 0.5f * vm_distance(p[i - 1].pos, p[i].pos) + half,
                .stream = index,
            };
        }
        for (int k = 0; k < ACROSS - 1 && i > 0; k++) {
            const uint32_t v = (uint32_t)(*num_verts - ACROSS + k);
            const uint32_t quad[6] = { v - ACROSS, v - ACROSS + 1, v, v, v - ACROSS + 1, v + 1 };
            for (int j = 0; j < 6; j++) {
                indices[(*num_indices)++] = quad[j];
            }
        }
    }
}

// the sections from 'first' to the last one which was added
static void add_parts(int first) {
    for (; first < state.num_sections; first += PART_SECTIONS) {
        const int left = state.num_sections - first, num = left < PART_SECTIONS ? left : PART_SECTIONS;
        vec3_t lo = vec3(1e9f, 1e9f, 1e9f), hi = vec3(-1e9f, -1e9f, -1e9f);
        for (int i = state.section_verts[first]; i < state.section_verts[first + num - 1] + 2 * ACROSS; i++) {
            const float* pos = state.verts[i].pos;
            lo = vm_min(lo, vec3(pos[0], pos[1], pos[2]));
            // the shader moves it up in the distance
            hi = vm_max(hi, vec3(pos[0], pos[1] + 2.5f, pos[2]));
        }
        state.parts[state.num_parts++] = (part_t){
            .center = vm_lerp(lo, hi, 0.5f),
            .radius = 0.5f * vm_distance(lo, hi),
            .first = first,
            .num = num,
        };
    }
}

void water_init(void) {
    const size_t num = (size_t)streams_num_points();
    water_vertex_t* verts = malloc(num * ACROSS * sizeof(water_vertex_t));
    uint32_t* indices = malloc(num * SECTION_INDICES * sizeof(uint32_t));
    state.verts = verts;
    state.sections = malloc(num * sizeof(section_t));
    state.section_verts = malloc(num * sizeof(int));
    state.parts = malloc((num / PART_SECTIONS + (size_t)streams_num()) * sizeof(part_t));
    for (int i = 0; i < MAX_NEAR; i++) {
        state.near[i].section = -1;
    }
    float *speed = malloc(num * sizeof(float)), *along = malloc(num * sizeof(float));
    int num_verts = 0, num_indices = 0;
    for (int i = 0; i < streams_num(); i++) {
        const int first = state.num_sections;
        add_stream(i, verts, &num_verts, indices, &num_indices, speed, along);
        add_parts(first);
    }
    free(speed);
    free(along);
    meshes_desc_t desc = {
        .max_meshes = 1,
        .max_verts = num_verts,
        .max_indices = num_indices,
        .max_draws = state.num_parts + MAX_NEAR,
        .stride = sizeof(water_vertex_t),
        .attrs = {
            { offsetof(water_vertex_t, pos), SG_VERTEXFORMAT_FLOAT3 },
            { offsetof(water_vertex_t, across), SG_VERTEXFORMAT_FLOAT4 },
            { offsetof(water_vertex_t, dir), SG_VERTEXFORMAT_FLOAT3 },
        },
        .label = "water",
    };
    state.draws = malloc((size_t)desc.max_draws * sizeof(mesh_draw_t));
    state.coarse = meshes_create(&desc);
    meshes_write(state.coarse, 0, verts, num_verts, indices, num_indices);
    free(indices);
    desc.max_meshes = desc.max_draws = MAX_NEAR;
    desc.max_verts = NEAR_MAX_VERTS;
    desc.max_indices = NEAR_MAX_INDICES;
    desc.label = "water-near";
    state.detailed = meshes_create(&desc);
    // both have the same vertices
    state.pip = meshes_make_pipeline(state.coarse, RENDER_SCENE, &(sg_pipeline_desc){
        .shader = sg_make_shader(water_shader_desc(sg_query_backend())),
        .colors[0].blend = {
            .enabled = true,
            .src_factor_rgb = SG_BLENDFACTOR_SRC_ALPHA,
            .dst_factor_rgb = SG_BLENDFACTOR_ONE_MINUS_SRC_ALPHA,
        },
        .label = "water-pipeline",
    });
}

//=== detailed sections ========================================================
static void lerp_vertex(water_vertex_t* out, const water_vertex_t* a, const water_vertex_t* b, float t) {
    // all members are floats
    const float *pa = (const float*)a, *pb = (const float*)b;
    float* dst = (float*)out;
    for (size_t i = 0; i < sizeof(water_vertex_t) / sizeof(float); i++) {
        dst[i] = mix(pa[i], pb[i], t);
    }
}

// Where a tributary flows into another stream, both would be visible. The first one ends there, which means that its
// depth is negative.
static float outside_of(int section, float x, float z) {
    const water_vertex_t* v = &state.verts[state.section_verts[section]];
    const water_vertex_t *a = &v[ACROSS / 2], *b = &v[ACROSS + ACROSS / 2];
    const float dx = b->pos[0] - a->pos[0], dz = b->pos[2] - a->pos[2], px = x - a->pos[0], pz = z - a->pos[2];
    const float t = sat((px * dx + pz * dz) / fmaxf(dx * dx + dz * dz, 0.01f));
    const float ex = px - t * dx, ez = pz - t * dz;
    return sqrtf(ex * ex + ez * ez) - 0.5f * mix(a->width, b->width, t);
}

static void build_near(near_t* n, int section) {
    static water_vertex_t verts[NEAR_MAX_VERTS];
    static uint32_t indices[NEAR_MAX_INDICES];
    const water_vertex_t* a = &state.verts[state.section_verts[section]];
    const water_vertex_t* b = a + ACROSS;
    const int across = clampi((int)ceilf((a->width + 2.0f * bank_reach(a->width)) / NEAR_STEP), 6, NEAR_MAX_ACROSS);
    int others[32], num_others = 0;
    const section_t* s = &state.sections[section];
    // the larger streams come first
    for (int i = 0; i < state.num_sections && state.sections[i].stream < s->stream; i++) {
        const float dist = vm_distance(state.sections[i].pos, s->pos) - state.sections[i].radius - s->radius;
        if (dist < 0.0f && num_others < COUNTOF(others)) {
            others[num_others++] = i;
        }
    }
    const float len = vm_distance(vec3(a->pos[0], a->pos[1], a->pos[2]), vec3(b->pos[0], b->pos[1], b->pos[2]));
    const int steps = clampi((int)ceilf(len / NEAR_STEP), 4, NEAR_ALONG);
    int num_verts = 0, num = 0;
    for (int i = 0; i <= steps; i++) {
        const float t = (float)i / (float)steps;
        water_vertex_t left, right;
        lerp_vertex(&left, &a[0], &b[0], t);
        lerp_vertex(&right, &a[ACROSS - 1], &b[ACROSS - 1], t);
        for (int k = 0; k <= across; k++) {
            water_vertex_t* v = &verts[num_verts++];
            lerp_vertex(v, &left, &right, (float)k / (float)across);
            v->depth = v->pos[1] - ground_height(v->pos[0], v->pos[2]);
            for (int j = 0; j < num_others; j++) {
                v->depth = fminf(v->depth, 0.3f + outside_of(others[j], v->pos[0], v->pos[2]));
            }
            if (i > 0 && k > 0) {
                const uint32_t d = (uint32_t)(num_verts - 1), c = d - 1;
                const uint32_t f = (uint32_t)(num_verts - 2 - across), e = f - 1;
                const uint32_t quad[6] = { e, f, c, c, f, d };
                for (int j = 0; j < 6; j++) {
                    indices[num++] = quad[j];
                }
            }
        }
    }
    *n = (near_t){
        .section = section,
        .num_indices = num,
        .center = vec3(s->pos.x, mix(a->pos[1], b->pos[1], 0.5f), s->pos.y),
        .radius = s->radius + 0.5f * fabsf(b->pos[1] - a->pos[1]),
    };
    meshes_write(state.detailed, (int)(n - state.near), verts, num_verts, indices, num);
}

static int find_near(int section) {
    int free_slot = -1;
    for (int i = 0; i < MAX_NEAR; i++) {
        if (state.near[i].section == section) {
            return i;
        }
        if (state.near[i].section < 0) {
            free_slot = i;
        }
    }
    return free_slot;
}

static bool is_near(int section, vec3_t eye) {
    const section_t* s = &state.sections[section];
    const float dx = s->pos.x - eye.x, dz = s->pos.y - eye.z, r = NEAR_DIST + s->radius;
    const float dy = state.verts[state.section_verts[section]].pos[1] - eye.y;
    return dx * dx + dz * dz + dy * dy <= r * r;
}

int water_update(vec3_t eye, bool all) {
    int budget = all ? 1000 : 2;
    int missing = 0;
    state.num_list = 0;
    // first, otherwise there's no space for new ones after a jump to another place
    for (int i = 0; i < MAX_NEAR; i++) {
        near_t* n = &state.near[i];
        if (n->section >= 0 && !is_near(n->section, eye)) {
            n->section = -1;
        }
    }
    for (int i = 0; i < state.num_sections; i++) {
        if (!is_near(i, eye)) {
            continue;
        }
        const int slot = find_near(i);
        if (slot < 0) {
            continue;
        }
        if (state.near[slot].section < 0) {
            if (budget-- <= 0) {
                missing++;
                continue;
            }
            build_near(&state.near[slot], i);
        }
        state.list[state.num_list++] = slot;
    }
    return missing;
}

//=== drawing ==================================================================
// everything which is visible, except for the sections which are replaced
static int list_coarse(mesh_draw_t* list) {
    int num = 0, next = 0;
    for (int i = 0; i < state.num_parts; i++) {
        const part_t* p = &state.parts[i];
        if (!render_is_visible(p->center, p->radius)) {
            continue;
        }
        const int part_end = p->first + p->num;
        for (int section = p->first, end; section < part_end; section = end + 1) {
            while (next < state.num_list && state.near[state.list[next]].section < section) {
                next++;
            }
            const int replaced = next < state.num_list ? state.near[state.list[next]].section : part_end;
            end = replaced < part_end ? replaced : part_end;
            if (end > section) {
                list[num++] = (mesh_draw_t){
                    .first = section * SECTION_INDICES,
                    .num = (end - section) * SECTION_INDICES,
                };
            }
        }
    }
    return num;
}

static int list_detailed(mesh_draw_t* list) {
    int num = 0;
    for (int i = 0; i < state.num_list; i++) {
        const near_t* n = &state.near[state.list[i]];
        if (render_is_visible(n->center, n->radius)) {
            list[num++] = (mesh_draw_t){ .index = state.list[i], .num = n->num_indices };
        }
    }
    return num;
}

void water_draw(void) {
    sg_bindings bind = { 0 };
    render_bind(&bind);
    sky_bind_clouds(&bind);
    sg_apply_pipeline(state.pip);
    render_apply_uniforms(RENDER_SCENE);
    meshes_draw(state.coarse, &bind, state.draws, list_coarse(state.draws));
    meshes_draw(state.detailed, &bind, state.draws, list_detailed(state.draws));
}
