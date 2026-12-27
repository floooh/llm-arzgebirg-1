// LLM maintained
#include <stdlib.h>
#include <stddef.h>
#include "water/water.h"
#include "world/streams.h"
#include "water.glsl.h"

#define ACROSS (3)              // vertices from one bank to the other
#define BANK (0.55f)            // the edge of the water is hidden in the ground

typedef struct {
    float pos[3];
    float across, along;        // across: -1 to 1 between the banks, along: meters from the mouth
    float width, speed;
    float dir[2];               // where the water flows to
} water_vertex_t;

static struct {
    sg_pipeline pip;
    sg_buffer vbuf, ibuf;
    int num_indices;
} state;

static void add_stream(const stream_t* s, water_vertex_t* verts, int* num_verts, uint32_t* indices, int* num_indices) {
    const stream_point_t* p = &streams_points()[s->first];
    float along = 0.0f;
    for (int i = 0; i < s->num; i++) {
        const stream_point_t* a = &p[i > 0 ? i - 1 : 0];
        const stream_point_t* b = &p[i < s->num - 1 ? i + 1 : i];
        const float len = fmaxf(vm_distance(a->pos, b->pos), 0.01f);
        const vec2_t up = vm_mul(vm_sub(b->pos, a->pos), 1.0f / len);
        along += i > 0 ? vm_distance(p[i].pos, p[i - 1].pos) : 0.0f;
        const float half = 0.5f * p[i].width + BANK;
        for (int k = 0; k < ACROSS; k++) {
            const float t = 2.0f * step01(k, ACROSS) - 1.0f;
            verts[(*num_verts)++] = (water_vertex_t){
                .pos = { p[i].pos.x - up.y * t * half, p[i].level, p[i].pos.y + up.x * t * half },
                .across = t * half / (0.5f * p[i].width),
                .along = along,
                .width = p[i].width,
                .speed = vm_clamp(0.35f + 9.0f * (b->level - a->level) / len, 0.35f, 1.6f),
                .dir = { -up.x, -up.y },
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

void water_init(void) {
    const size_t num = (size_t)streams_num_points();
    water_vertex_t* verts = malloc(num * ACROSS * sizeof(water_vertex_t));
    uint32_t* indices = malloc(num * (ACROSS - 1) * 6 * sizeof(uint32_t));
    int num_verts = 0;
    for (int i = 0; i < streams_num(); i++) {
        add_stream(streams_get(i), verts, &num_verts, indices, &state.num_indices);
    }
    state.vbuf = sg_make_buffer(&(sg_buffer_desc){
        .data = { verts, (size_t)num_verts * sizeof(water_vertex_t) },
        .label = "water-vertices",
    });
    state.ibuf = sg_make_buffer(&(sg_buffer_desc){
        .usage.index_buffer = true,
        .data = { indices, (size_t)state.num_indices * sizeof(uint32_t) },
        .label = "water-indices",
    });
    free(verts);
    free(indices);
    state.pip = render_make_pipeline(RENDER_SCENE, &(sg_pipeline_desc){
        .shader = sg_make_shader(water_shader_desc(sg_query_backend())),
        .layout = {
            .buffers[0].stride = sizeof(water_vertex_t),
            .attrs = {
                [ATTR_water_pos] = { .offset = offsetof(water_vertex_t, pos), .format = SG_VERTEXFORMAT_FLOAT3 },
                [ATTR_water_shape] = { .offset = offsetof(water_vertex_t, across), .format = SG_VERTEXFORMAT_FLOAT4 },
                [ATTR_water_flow] = { .offset = offsetof(water_vertex_t, dir), .format = SG_VERTEXFORMAT_FLOAT2 },
            },
        },
        .index_type = SG_INDEXTYPE_UINT32,
        .colors[0].blend = {
            .enabled = true,
            .src_factor_rgb = SG_BLENDFACTOR_SRC_ALPHA,
            .dst_factor_rgb = SG_BLENDFACTOR_ONE_MINUS_SRC_ALPHA,
        },
        .label = "water-pipeline",
    });
}

void water_draw(void) {
    sg_bindings bind = { .vertex_buffers[0] = state.vbuf, .index_buffer = state.ibuf };
    render_bind(&bind);
    render_bind_clouds(&bind);
    sg_apply_pipeline(state.pip);
    sg_apply_bindings(&bind);
    render_apply_uniforms(RENDER_SCENE);
    sg_draw(0, state.num_indices, 1);
}
