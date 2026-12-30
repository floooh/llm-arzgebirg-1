// LLM maintained
#pragma once
// Draws meshes from procgen/mesh.h, with render/meshes.h: buildings, rocks, trees and many small things.
#include "render/meshes.h"
#include "procgen/mesh.h"

// a copy of a mesh
#define OBJECTS_MAX_SCALE (8.0f)    // also in render.glsl
typedef struct {
    float pos[3];
    int16_t rot[4];                 // quaternion
    uint16_t scale[3];              // 65535 is OBJECTS_MAX_SCALE
    uint16_t variation;             // another part of the texture
    uint8_t tint[4];                // 128 is neutral. w: how much y rises along x, 1 to 255 is -1 to 1, 128 is flat
} object_instance_t;

// Without instances, for meshes_create(). For the shaders, see vs_object in common.glsl.
meshes_desc_t objects_desc(int max_meshes, const char* label);
// for objects_draw(). 'max_instances' is 0 if the meshes are in world space, otherwise they need object_instance_t.
// For 'piece_triangles' see meshes_desc_t, 0 is the default.
meshes_t* objects_create(int max_meshes, int max_instances, int piece_triangles, const char* label);
// like meshes_write(), but also frees the mesh
void objects_write(meshes_t* meshes, int index, mesh_t* mesh);
// With the material textures, only for the scene and the shadow maps. For a shadow map without instances,
// objects_desc() is enough.
void objects_draw(meshes_t* meshes, render_stage_t stage, const mesh_draw_t* list, int num);
