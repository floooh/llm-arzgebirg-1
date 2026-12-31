// LLM maintained
#include <stddef.h>
#include "render/objects.h"
#include "render.glsl.h"

typedef struct { sg_pipeline scene, shadow; } pipelines_t;

static struct {
    pipelines_t world, instance;    // in world space, and copies
} state;

meshes_desc_t objects_desc(int max_meshes, const char* label) {
    return (meshes_desc_t){
        .max_meshes = max_meshes,
        .stride = sizeof(vertex_t),
        .attrs = {
            { offsetof(vertex_t, pos), SG_VERTEXFORMAT_FLOAT3 },
            { offsetof(vertex_t, normal), SG_VERTEXFORMAT_BYTE4N },
            { offsetof(vertex_t, uv), SG_VERTEXFORMAT_FLOAT2 },
            { offsetof(vertex_t, color), SG_VERTEXFORMAT_UBYTE4N },
        },
        .label = label,
    };
}

static pipelines_t make_pipelines(const meshes_t* meshes, const sg_shader_desc* scene, const sg_shader_desc* shadow) {
    return (pipelines_t){
        .scene = meshes_make_pipeline(meshes, RENDER_SCENE, &(sg_pipeline_desc){
            .shader = sg_make_shader(scene),
            .cull_mode = SG_CULLMODE_BACK,
            .label = "objects-pipeline",
        }),
        .shadow = meshes_make_pipeline(meshes, RENDER_SHADOW, &(sg_pipeline_desc){
            .shader = sg_make_shader(shadow),
            .label = "objects-shadow-pipeline",
        }),
    };
}

meshes_t* objects_create(int max_meshes, int max_instances, int piece_triangles, const char* label) {
    meshes_desc_t desc = objects_desc(max_meshes, label);
    desc.max_instances = max_instances;
    desc.piece_triangles = piece_triangles;
    if (max_instances > 0) {
        desc.instance_stride = sizeof(object_instance_t);
        desc.instance_attrs[0] = (mesh_attr_t){ offsetof(object_instance_t, pos), SG_VERTEXFORMAT_FLOAT3 };
        desc.instance_attrs[1] = (mesh_attr_t){ offsetof(object_instance_t, rot), SG_VERTEXFORMAT_SHORT4N };
        desc.instance_attrs[2] = (mesh_attr_t){ offsetof(object_instance_t, scale), SG_VERTEXFORMAT_USHORT4N };
        desc.instance_attrs[3] = (mesh_attr_t){ offsetof(object_instance_t, tint), SG_VERTEXFORMAT_UBYTE4N };
    }
    meshes_t* res = meshes_create(&desc);
    // all meshes_t of the same kind have the same layout
    const sg_backend backend = sg_query_backend();
    if (max_instances > 0 && state.instance.scene.id == SG_INVALID_ID) {
        state.instance = make_pipelines(res, instance_shader_desc(backend), instance_shadow_shader_desc(backend));
    } else if (max_instances == 0 && state.world.scene.id == SG_INVALID_ID) {
        state.world = make_pipelines(res, mesh_shader_desc(backend), mesh_shadow_shader_desc(backend));
    }
    return res;
}

void objects_write(meshes_t* meshes, int index, mesh_t* mesh) {
    meshes_write(meshes, index, mesh->verts, mesh->num_verts, mesh->indices, mesh->num_indices);
    mesh_free(mesh);
}

void objects_draw(meshes_t* meshes, render_stage_t stage, const mesh_draw_t* list, int num) {
    if (num == 0) {
        return;
    }
    const pipelines_t* pips = meshes_has_instances(meshes) ? &state.instance : &state.world;
    sg_bindings bind = { 0 };
    if (stage == RENDER_SHADOW) {
        sg_apply_pipeline(pips->shadow);
    } else {
        render_bind(&bind);
        const sg_backend backend = sg_query_backend();
        sg_apply_pipeline(render_scene_pipeline(pips->scene, meshes_has_instances(meshes)
            ? instance_debug_shader_desc(backend) : mesh_debug_shader_desc(backend)));
    }
    render_apply_uniforms(stage);
    meshes_draw(meshes, &bind, list, num);
}
