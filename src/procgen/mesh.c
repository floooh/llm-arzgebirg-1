// LLM maintained
#include <stdlib.h>
#include <stddef.h>
#include "procgen/mesh.h"

void mesh_init(mesh_t* m) {
    *m = (mesh_t){ .transform = trans44(vec3(0, 0, 0)), .tint = 0x808080 };
}

void mesh_free(mesh_t* m) {
    free(m->verts);
    free(m->indices);
    mesh_init(m);
}

void mesh_clear(mesh_t* m) {
    m->num_verts = 0;
    m->num_indices = 0;
}

gpu_mesh_t mesh_upload(mesh_t* m, const char* label) {
    gpu_mesh_t res = { .num_indices = m->num_indices };
    if (m->num_indices > 0) {
        res.vbuf = sg_make_buffer(&(sg_buffer_desc){
            .data = { m->verts, (size_t)m->num_verts * sizeof(vertex_t) },
            .label = label,
        });
        res.ibuf = sg_make_buffer(&(sg_buffer_desc){
            .usage.index_buffer = true,
            .data = { m->indices, (size_t)m->num_indices * sizeof(uint32_t) },
            .label = label,
        });
    }
    mesh_free(m);
    return res;
}

void mesh_destroy(gpu_mesh_t* mesh) {
    if (mesh->num_indices > 0) {
        sg_destroy_buffer(mesh->vbuf);
        sg_destroy_buffer(mesh->ibuf);
    }
    *mesh = (gpu_mesh_t){ 0 };
}

int mesh_vertex(mesh_t* m, const mesh_vertex_t* v) {
    if (m->num_verts == m->cap_verts) {
        m->cap_verts = m->cap_verts > 0 ? 2 * m->cap_verts : 256;
        m->verts = realloc(m->verts, (size_t)m->cap_verts * sizeof(vertex_t));
    }
    const vec3_t p = vec3_transform_coord(v->pos, m->transform);
    const vec3_t n = vm_normalize(vec3_transform_normal(v->normal, m->transform));
    const float ao = v->ao;
    m->verts[m->num_verts] = (vertex_t){
        .pos = { p.x, p.y, p.z },
        .normal = { to_s8(n.x), to_s8(n.y), to_s8(n.z), to_s8(v->sway) },
        .uv = { v->uv.x, v->uv.y },
        .color = {
            to_u8((float)((m->tint >> 16) & 255) / 255.0f * ao),
            to_u8((float)((m->tint >> 8) & 255) / 255.0f * ao),
            to_u8((float)(m->tint & 255) / 255.0f * ao),
            m->material,
        },
    };
    return m->num_verts++;
}

void mesh_triangle(mesh_t* m, int a, int b, int c) {
    if (m->num_indices + 3 > m->cap_indices) {
        m->cap_indices = m->cap_indices > 0 ? 2 * m->cap_indices : 512;
        m->indices = realloc(m->indices, (size_t)m->cap_indices * sizeof(uint32_t));
    }
    m->indices[m->num_indices++] = (uint32_t)a;
    m->indices[m->num_indices++] = (uint32_t)b;
    m->indices[m->num_indices++] = (uint32_t)c;
}

void mesh_wall(mesh_t* m, vec3_t a, vec3_t b, vec3_t c, vec3_t d, float ao) {
    const vec3_t ab = vm_sub(b, a), ac = vm_sub(c, a);
    const vec3_t n = vm_normalize(vm_cross(ac, vm_sub(d, b)));
    const vec3_t u = vm_normalize(ab);
    const vec3_t v = vm_normalize(vm_cross(n, u));
    const vec3_t p[4] = { a, b, c, d };
    // textures start at the lower left corner of the wall
    int idx[4];
    for (int i = 0; i < 4; i++) {
        const vec3_t e = vm_sub(p[i], a);
        idx[i] = mesh_vertex(m, &(mesh_vertex_t){
            .pos = p[i], .normal = n, .uv = vec2(vm_dot(e, u), vm_dot(e, v)), .ao = i < 2 ? ao : 1.0f,
        });
    }
    mesh_triangle(m, idx[0], idx[1], idx[2]);
    mesh_triangle(m, idx[0], idx[2], idx[3]);
}

void mesh_quad(mesh_t* m, vec3_t a, vec3_t b, vec3_t c, vec3_t d) {
    mesh_wall(m, a, b, c, d, 1.0f);
}

void mesh_tri(mesh_t* m, vec3_t a, vec3_t b, vec3_t c) {
    const vec3_t ab = vm_sub(b, a), ac = vm_sub(c, a);
    const vec3_t n = vm_normalize(vm_cross(ab, ac));
    const vec3_t u = vm_normalize(ab);
    const vec3_t v = vm_normalize(vm_cross(n, u));
    const vec3_t p[3] = { a, b, c };
    int idx[3];
    for (int i = 0; i < 3; i++) {
        const vec3_t e = vm_sub(p[i], a);
        idx[i] = mesh_vertex(
            m, &(mesh_vertex_t){ .pos = p[i], .normal = n, .uv = vec2(vm_dot(e, u), vm_dot(e, v)), .ao = 1.0f }
        );
    }
    mesh_triangle(m, idx[0], idx[1], idx[2]);
}

void mesh_box(mesh_t* m, vec3_t pos, vec3_t size) {
    const float x0 = pos.x - 0.5f * size.x, x1 = pos.x + 0.5f * size.x;
    const float y0 = pos.y - 0.5f * size.y, y1 = pos.y + 0.5f * size.y;
    const float z0 = pos.z - 0.5f * size.z, z1 = pos.z + 0.5f * size.z;
    mesh_quad(m, vec3(x0, y0, z1), vec3(x1, y0, z1), vec3(x1, y1, z1), vec3(x0, y1, z1));
    mesh_quad(m, vec3(x1, y0, z0), vec3(x0, y0, z0), vec3(x0, y1, z0), vec3(x1, y1, z0));
    mesh_quad(m, vec3(x1, y0, z1), vec3(x1, y0, z0), vec3(x1, y1, z0), vec3(x1, y1, z1));
    mesh_quad(m, vec3(x0, y0, z0), vec3(x0, y0, z1), vec3(x0, y1, z1), vec3(x0, y1, z0));
    mesh_quad(m, vec3(x0, y1, z1), vec3(x1, y1, z1), vec3(x1, y1, z0), vec3(x0, y1, z0));
}

void mesh_beam(mesh_t* m, vec3_t a, vec3_t b, float w, float h) {
    const vec3_t d = vm_normalize(vm_sub(b, a));
    const vec3_t hint = fabsf(d.y) > 0.95f ? vec3(0, 0, 1) : vec3(0, 1, 0);
    const vec3_t s = vm_mul(vm_normalize(vm_cross(d, hint)), 0.5f * w);
    const vec3_t t = vm_mul(vm_normalize(vm_cross(s, d)), 0.5f * h);
    vec3_t p[8];
    for (int i = 0; i < 8; i++) {
        const vec3_t base = i < 4 ? a : b;
        const int k = i & 3;
        const vec3_t q = (k == 0 || k == 3) ? vm_sub(base, s) : vm_add(base, s);
        p[i] = k < 2 ? vm_sub(q, t) : vm_add(q, t);
    }
    for (int i = 0; i < 4; i++) {
        const int j = (i + 1) & 3;
        mesh_quad(m, p[i], p[i + 4], p[j + 4], p[j]);
    }
    mesh_quad(m, p[0], p[1], p[2], p[3]);
    mesh_quad(m, p[5], p[4], p[7], p[6]);
}

void mesh_tube(mesh_t* m, vec3_t a, vec3_t b, float ra, float rb, int segs, bool cap) {
    const vec3_t d = vm_normalize(vm_sub(b, a));
    const vec3_t hint = fabsf(d.y) > 0.95f ? vec3(0, 0, 1) : vec3(0, 1, 0);
    const vec3_t x = vm_normalize(vm_cross(d, hint)), y = vm_cross(x, d);
    const float len = vm_distance(a, b);
    const float slope = (ra - rb) / fmaxf(len, 1e-3f);
    // whole number of repetitions around the tube
    const float around = m->around > 0.0f ? m->around : fmaxf(1.0f, roundf(2.0f * VECMATH_PI * ra));
    // the texture continues in the next part of a trunk
    const float v = d.y > 0.9f ? a.y : 0.0f;
    const int first = m->num_verts;
    for (int i = 0; i <= segs; i++) {
        const float t = 2.0f * VECMATH_PI * (float)i / (float)segs;
        const vec3_t dir = mad3(vm_mul(x, cosf(t)), y, sinf(t));
        const vec3_t n = mad3(dir, d, slope);
        const float u = around * (float)i / (float)segs;
        mesh_vertex(m, &(mesh_vertex_t){ .pos = mad3(a, dir, ra), .normal = n, .uv = vec2(u, v), .ao = 0.9f });
        mesh_vertex(m, &(mesh_vertex_t){ .pos = mad3(b, dir, rb), .normal = n, .uv = vec2(u, v + len), .ao = 1.0f });
    }
    for (int i = 0; i < segs; i++) {
        const int k = first + 2 * i;
        mesh_triangle(m, k, k + 1, k + 2);
        mesh_triangle(m, k + 1, k + 3, k + 2);
    }
    if (cap && rb > 0.0f) {
        const int center = mesh_vertex(m, &(mesh_vertex_t){ .pos = b, .normal = d, .uv = vec2(0, 0), .ao = 1.0f });
        for (int i = 0; i <= segs; i++) {
            const float t = 2.0f * VECMATH_PI * (float)i / (float)segs;
            const vec3_t dir = mad3(vm_mul(x, cosf(t)), y, sinf(t));
            mesh_vertex(m, &(mesh_vertex_t){
                .pos = mad3(b, dir, rb), .normal = d, .uv = vec2(rb * cosf(t), rb * sinf(t)), .ao = 1.0f,
            });
        }
        for (int i = 0; i < segs; i++) {
            mesh_triangle(m, center, center + 2 + i, center + 1 + i);
        }
    }
}

void mesh_init_layout(sg_vertex_layout_state* layout, int attr_pos, int attr_normal, int attr_uv, int attr_color) {
    layout->buffers[0].stride = sizeof(vertex_t);
    layout->attrs[attr_pos] =
        (sg_vertex_attr_state){ .offset = offsetof(vertex_t, pos), .format = SG_VERTEXFORMAT_FLOAT3 };
    layout->attrs[attr_normal] =
        (sg_vertex_attr_state){ .offset = offsetof(vertex_t, normal), .format = SG_VERTEXFORMAT_BYTE4N };
    layout->attrs[attr_uv] =
        (sg_vertex_attr_state){ .offset = offsetof(vertex_t, uv), .format = SG_VERTEXFORMAT_FLOAT2 };
    layout->attrs[attr_color] =
        (sg_vertex_attr_state){ .offset = offsetof(vertex_t, color), .format = SG_VERTEXFORMAT_UBYTE4N };
}
