// LLM maintained
#include <stddef.h>
#include "vegetation/impostors.h"
#include "vegetation/trees.h"
#include "procgen/foliage.h"
#include "render/render.h"
#include "vegetation.glsl.h"

#define CELL (256)
#define COLUMNS (8)
#define ROWS (12)                   // also used in cell_uv() in the shader
#define NUM_VIEWS (4)
#define NUM_MIPS (7)                // the smallest images have 4 pixels
#define WIDTH (COLUMNS * CELL)
#define HEIGHT (ROWS * CELL)

static struct {
    sg_view color, normal;
    sg_sampler smp;
} state;

// a render target with color and normal
typedef struct {
    sg_image img[2];
    sg_view tex[2];
} target_t;

static target_t make_target(int mip, int num_mips) {
    target_t res;
    for (int i = 0; i < 2; i++) {
        res.img[i] = sg_make_image(&(sg_image_desc){
            .usage.color_attachment = true,
            .width = WIDTH >> mip,
            .height = HEIGHT >> mip,
            .num_mipmaps = num_mips,
            .pixel_format = SG_PIXELFORMAT_RGBA8,
            .sample_count = 1,
            .label = "impostors",
        });
        res.tex[i] = sg_make_view(&(sg_view_desc){ .texture.image = res.img[i], .label = "impostors" });
    }
    return res;
}

static void destroy_target(const target_t* t) {
    for (int i = 0; i < 2; i++) {
        sg_destroy_view(t->tex[i]);
        sg_destroy_image(t->img[i]);
    }
}

// the attachment views can only be destroyed after the pass
static void begin_pass(const target_t* t, int mip, sg_view depth, sg_view* views) {
    for (int i = 0; i < 2; i++) {
        views[i] = sg_make_view(&(sg_view_desc){
            .color_attachment = { .image = t->img[i], .mip_level = mip },
            .label = "impostor-attachment",
        });
    }
    sg_begin_pass(&(sg_pass){
        .action = {
            .colors[0] = { .load_action = SG_LOADACTION_CLEAR, .clear_value = { 0.25f, 0.30f, 0.15f, 0.0f } },
            .colors[1] = { .load_action = SG_LOADACTION_CLEAR, .clear_value = { 0.5f, 0.6f, 0.9f, 0.6f } },
            .depth = { .load_action = SG_LOADACTION_CLEAR, .clear_value = 1.0f },
        },
        .attachments = { .colors = { views[0], views[1] }, .depth_stencil = depth },
        .label = "impostor-pass",
    });
}

static void end_pass(const sg_view* views) {
    sg_end_pass();
    sg_destroy_view(views[0]);
    sg_destroy_view(views[1]);
}

static void bake(const target_t* t, const gpu_mesh_t* meshes, int stride) {
    const sg_image depth = sg_make_image(&(sg_image_desc){
        .usage.depth_stencil_attachment = true,
        .width = WIDTH,
        .height = HEIGHT,
        .pixel_format = SG_PIXELFORMAT_DEPTH,
        .sample_count = 1,
        .label = "impostor-depth",
    });
    const sg_view depth_att =
        sg_make_view(&(sg_view_desc){ .depth_stencil_attachment.image = depth, .label = "impostor-depth" });
    const sg_shader shd = sg_make_shader(bake_shader_desc(sg_query_backend()));
    sg_pipeline_desc desc = { .shader = shd, .index_type = SG_INDEXTYPE_UINT32, .label = "bake-pipeline" };
    mesh_init_layout(&desc.layout, ATTR_bake_pos, ATTR_bake_normal, ATTR_bake_texcoord, ATTR_bake_color0);
    const sg_pipeline pip = render_make_pipeline(RENDER_BAKE, &desc);
    sg_view views[2];
    begin_pass(t, 0, depth_att, views);
    sg_apply_pipeline(pip);
    sg_bindings bind = { 0 };
    render_bind_materials(&bind);
    foliage_bind(&bind, VIEW_foliage_map, VIEW_foliage_normal, SMP_foliage_smp);
    for (int i = 0; i < TREE_NUM_IMPOSTORS * NUM_VIEWS; i++) {
        const gpu_mesh_t* mesh = &meshes[(i / NUM_VIEWS) * stride];
        const float extent = tree_extent(i / NUM_VIEWS);
        sg_apply_viewport((i % COLUMNS) * CELL, (i / COLUMNS) * CELL, CELL, CELL, true);
        sg_apply_scissor_rect((i % COLUMNS) * CELL, (i / COLUMNS) * CELL, CELL, CELL, true);
        bind.vertex_buffers[0] = mesh->vbuf;
        bind.index_buffer = mesh->ibuf;
        sg_apply_bindings(&bind);
        // turns the visible side to +z, see view_angle() in the shader
        const float a = -2.0f * VECMATH_PI * (float)(i % NUM_VIEWS) / NUM_VIEWS;
        sg_apply_uniforms(UB_bake_params, &SG_RANGE(((bake_params_t){
            .bake_view = mat44_rotation_y(a),
            .bake_scale = { 2.0f / extent, 2.0f / extent, 0.45f / extent, 0.04f - 1.0f },
        })));
        sg_draw(0, mesh->num_indices, 1);
    }
    end_pass(views);
    sg_destroy_pipeline(pip);
    sg_destroy_shader(shd);
    sg_destroy_view(depth_att);
    sg_destroy_image(depth);
}

void impostors_init(const gpu_mesh_t* meshes, int stride) {
    // Rendering into a texture while another mip level is used as input isn't possible in WebGL2, so there's a
    // second texture for each level.
    const target_t res = make_target(0, NUM_MIPS);
    target_t src = make_target(0, 1);
    bake(&src, meshes, stride);
    const sg_shader shd = sg_make_shader(downsample_shader_desc(sg_query_backend()));
    const sg_pipeline pip = sg_make_pipeline(&(sg_pipeline_desc){
        .shader = shd,
        .color_count = 2,
        .colors = { { .pixel_format = SG_PIXELFORMAT_RGBA8 }, { .pixel_format = SG_PIXELFORMAT_RGBA8 } },
        .depth.pixel_format = SG_PIXELFORMAT_NONE,
        .sample_count = 1,
        .label = "downsample-pipeline",
    });
    const sg_sampler smp = sg_make_sampler(&(sg_sampler_desc){
        .wrap_u = SG_WRAP_CLAMP_TO_EDGE,
        .wrap_v = SG_WRAP_CLAMP_TO_EDGE,
        .label = "downsample-sampler",
    });
    for (int mip = 0; mip < NUM_MIPS; mip++) {
        const target_t next = mip > 0 ? make_target(mip, 1) : src;
        for (int i = mip > 0 ? 0 : 1; i < 2; i++) {
            sg_view views[2];
            begin_pass(i == 0 ? &next : &res, i == 0 ? 0 : mip, (sg_view){ 0 }, views);
            sg_apply_pipeline(pip);
            sg_apply_bindings(&(sg_bindings){
                .views = { [VIEW_src_color] = src.tex[0], [VIEW_src_normal] = src.tex[1] },
                .samplers[SMP_src_smp] = smp,
            });
            const float x = mip > 0 ? 0.5f / (float)(WIDTH >> mip) : 0.0f;
            const float y = mip > 0 ? 0.5f / (float)(HEIGHT >> mip) : 0.0f;
            // a bit more than 1, otherwise the trees would get thinner in the distance
            sg_apply_uniforms(
                UB_downsample_params,
                &SG_RANGE(((downsample_params_t){ .pixel = { x, y, mip > 0 ? 1.12f : 1.0f, 0.0f } }))
            );
            sg_draw(0, 3, 1);
            end_pass(views);
        }
        if (mip > 0) {
            destroy_target(&src);
        }
        src = next;
    }
    destroy_target(&src);
    sg_destroy_pipeline(pip);
    sg_destroy_shader(shd);
    sg_destroy_sampler(smp);
    state.color = res.tex[0];
    state.normal = res.tex[1];
    state.smp = sg_make_sampler(&(sg_sampler_desc){
        .min_filter = SG_FILTER_LINEAR,
        .mag_filter = SG_FILTER_LINEAR,
        .mipmap_filter = SG_FILTER_LINEAR,
        .wrap_u = SG_WRAP_CLAMP_TO_EDGE,
        .wrap_v = SG_WRAP_CLAMP_TO_EDGE,
        .label = "impostor-sampler",
    });
}

void impostors_bind(sg_bindings* bind, int color_slot, int normal_slot, int sampler_slot) {
    bind->views[color_slot] = state.color;
    if (normal_slot >= 0) {
        bind->views[normal_slot] = state.normal;
    }
    bind->samplers[sampler_slot] = state.smp;
}
