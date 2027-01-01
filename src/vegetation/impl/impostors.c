// LLM maintained
#include <assert.h>
#include <stddef.h>
#include "vegetation/impl/impostors.h"
#include "vegetation/impl/foliage_map.h"
#include "procgen/tree.h"
#include "render/render.h"
#include "vegetation.glsl.h"

// also used in cell_uv() in the shader
#define COLUMNS (32)                // the right half is seen from above
#define ROWS (8)
#define NUM_VIEWS (4)
#define NUM_CELLS (NUM_TREE_VARIANTS * NUM_VIEWS)
#define ABOVE (0.6109f)             // 35 degrees, also in the shader
#define CENTER (0.48f)              // height of the center of an image, relative to its size
#define MIN_CELL_WIDTH (4)          // of the smallest mip level
static_assert(2 * NUM_CELLS <= COLUMNS * ROWS, "too many trees for the texture");

static struct {
    // Most trees are slim, so an image is only half as wide as high. The whole image is used, also for wide trees.
    int cell_width, cell_height;
    int width, height, num_mips;    // of the whole texture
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
            .width = state.width >> mip,
            .height = state.height >> mip,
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

// Turns the visible side to +z, see view_angle() in the shader. From above, the tree leans towards the camera, around
// the center of the image.
static mat44_t bake_view(int view, bool above, float extent) {
    const mat44_t turn = mat44_rotation_y(-2.0f * VECMATH_PI * (float)view / NUM_VIEWS);
    const mat44_t lean = mat44_rotation_x(above ? ABOVE : 0.0f);
    const mat44_t to_center = vm_mul(turn, trans44(vec3(0.0f, -CENTER * extent, 0.0f)));
    return vm_mul(vm_mul(to_center, lean), trans44(vec3(0.0f, CENTER * extent, 0.0f)));
}

static void bake(const target_t* t, const gfx_mesh_t* meshes, const float* widths) {
    const sg_image depth = sg_make_image(&(sg_image_desc){
        .usage.depth_stencil_attachment = true,
        .width = state.width,
        .height = state.height,
        .pixel_format = SG_PIXELFORMAT_DEPTH,
        .sample_count = 1,
        .label = "impostor-depth",
    });
    const sg_view depth_att =
        sg_make_view(&(sg_view_desc){ .depth_stencil_attachment.image = depth, .label = "impostor-depth" });
    const sg_shader shd = sg_make_shader(bake_shader_desc(sg_query_backend()));
    sg_pipeline_desc desc = { .shader = shd, .index_type = SG_INDEXTYPE_UINT32, .label = "bake-pipeline" };
    render_init_mesh_layout(&desc.layout, ATTR_bake_pos, ATTR_bake_normal, ATTR_bake_texcoord, ATTR_bake_color0);
    const sg_pipeline pip = render_make_pipeline(RENDER_BAKE, &desc);
    sg_view views[2];
    begin_pass(t, 0, depth_att, views);
    sg_apply_pipeline(pip);
    sg_bindings bind = { 0 };
    render_bind_materials(&bind);
    foliage_map_bind(&bind, VIEW_foliage_map, VIEW_foliage_normal, SMP_foliage_smp);
    for (int k = 0; k < 2 * NUM_CELLS; k++) {
        const bool above = k >= NUM_CELLS;
        const int i = k % NUM_CELLS, x = i % (COLUMNS / 2) + (above ? COLUMNS / 2 : 0), y = i / (COLUMNS / 2);
        const gfx_mesh_t* mesh = &meshes[i / NUM_VIEWS];
        const float extent = tree_extent(i / NUM_VIEWS), width = widths[i / NUM_VIEWS];
        sg_apply_viewport(x * state.cell_width, y * state.cell_height, state.cell_width, state.cell_height, true);
        sg_apply_scissor_rect(x * state.cell_width, y * state.cell_height, state.cell_width, state.cell_height, true);
        bind.vertex_buffers[0] = mesh->vbuf;
        bind.index_buffer = mesh->ibuf;
        sg_apply_bindings(&bind);
        sg_apply_uniforms(UB_bake_params, &SG_RANGE(((bake_params_t){
            .bake_view = bake_view(i % NUM_VIEWS, above, extent),
            .bake_scale = { 2.0f / width, 2.0f / extent, 0.45f / extent, -2.0f * CENTER },
        })));
        sg_draw(0, mesh->num_indices, 1);
    }
    end_pass(views);
    sg_destroy_pipeline(pip);
    sg_destroy_shader(shd);
    sg_destroy_view(depth_att);
    sg_destroy_image(depth);
}

void impostors_init(const gfx_mesh_t* meshes, const float* widths, int cell_width) {
    state.cell_width = cell_width;
    state.cell_height = 2 * cell_width;
    state.width = COLUMNS * state.cell_width;
    state.height = ROWS * state.cell_height;
    for (int w = cell_width; w >= MIN_CELL_WIDTH; w /= 2) {
        state.num_mips++;
    }
    // Rendering into a texture while another mip level is used as input isn't possible in WebGL2, so there's a
    // second texture for each level.
    const target_t res = make_target(0, state.num_mips);
    target_t src = make_target(0, 1);
    bake(&src, meshes, widths);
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
    for (int mip = 0; mip < state.num_mips; mip++) {
        const target_t next = mip > 0 ? make_target(mip, 1) : src;
        for (int i = mip > 0 ? 0 : 1; i < 2; i++) {
            sg_view views[2];
            begin_pass(i == 0 ? &next : &res, i == 0 ? 0 : mip, (sg_view){ 0 }, views);
            sg_apply_pipeline(pip);
            sg_apply_bindings(&(sg_bindings){
                .views = { [VIEW_src_color] = src.tex[0], [VIEW_src_normal] = src.tex[1] },
                .samplers[SMP_src_smp] = smp,
            });
            const float x = mip > 0 ? 0.5f / (float)(state.width >> mip) : 0.0f;
            const float y = mip > 0 ? 0.5f / (float)(state.height >> mip) : 0.0f;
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
