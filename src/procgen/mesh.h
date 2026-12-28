// LLM maintained
#pragma once
// Building blocks for procedural meshes: buildings and plants use the same vertex format.
#include "sokol_gfx.h"
#include "base/common.h"

typedef struct {
    float pos[3];
    int8_t normal[4];       // w: how much it moves in the wind
    float uv[2];
    uint8_t color[4]; // tint and ambient occlusion, 128 is neutral, w: layer of the material texture or MESH_FOLIAGE
} vertex_t;

// special values instead of a material
#define MESH_FOLIAGE (255)  // samples the foliage texture
#define MESH_PLAIN (254)    // only the tint color, without a texture
#define MESH_WINDOW (253)   // the same, but with light in the evening

typedef struct {
    vertex_t* verts;
    uint32_t* indices;
    int num_verts, cap_verts;
    int num_indices, cap_indices;
    mat44_t transform;      // applied to all new vertices, set by mesh_init()
    uint8_t material;       // for all new vertices
    uint32_t tint;          // 0xRRGGBB, 0x808080 is neutral
    float around;           // optional: how often the texture is repeated around a tube
} mesh_t;

typedef struct {
    sg_buffer vbuf, ibuf;
    int num_indices;
} gpu_mesh_t;

void mesh_init(mesh_t* m);
void mesh_free(mesh_t* m);
void mesh_clear(mesh_t* m);
// frees the mesh
gpu_mesh_t mesh_upload(mesh_t* m, const char* label);
void mesh_destroy(gpu_mesh_t* mesh);

typedef struct {
    vec3_t pos, normal;
    vec2_t uv;
    float ao;               // 1: no occlusion
    float sway;             // 0 to 1, moves in the wind
} mesh_vertex_t;
int mesh_vertex(mesh_t* m, const mesh_vertex_t* v);
void mesh_triangle(mesh_t* m, int a, int b, int c);

// Counter-clockwise when seen from the front. The texture coordinates are in meters: u from a to b, v from a to d.
void mesh_quad(mesh_t* m, vec3_t a, vec3_t b, vec3_t c, vec3_t d);
// the same with other texture coordinates
void mesh_quad_uv(mesh_t* m, const vec3_t* p, const vec2_t* uv);
// with darker lower corners (a and b)
void mesh_wall(mesh_t* m, vec3_t a, vec3_t b, vec3_t c, vec3_t d, float ao);
void mesh_tri(mesh_t* m, vec3_t a, vec3_t b, vec3_t c);
// centered at 'pos', without the bottom side
void mesh_box(mesh_t* m, vec3_t pos, vec3_t size);
// a beam between two points, with the grain of the wood along it
void mesh_beam(mesh_t* m, vec3_t a, vec3_t b, float w, float h);
// a cylinder or cone, 'caps' closes the end at b
void mesh_tube(mesh_t* m, vec3_t a, vec3_t b, float ra, float rb, int segs, bool cap);

// vertex layout for pipelines, the buffer slot is always 0
// A bent tube, for instance a branch. The parts share their vertices, separate tubes would have cracks between them.
#define MESH_MAX_PIPE (48)
typedef struct {
    vec3_t pos;
    float radius;
    uint32_t tint;
} pipe_point_t;
void mesh_pipe(mesh_t* m, const pipe_point_t* points, int num, int segs);

// if a shader has no texture coordinates
#define MESH_NO_ATTR (-1)
void mesh_init_layout(sg_vertex_layout_state* layout, int attr_pos, int attr_normal, int attr_uv, int attr_color);
