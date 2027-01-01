// LLM maintained
#include <assert.h>
#include <stdlib.h>
#include <stddef.h>
#include <string.h>
#include "terrain/terrain.h"
#include "terrain/impl/rocks.h"
#include "gfx/gfx_texture.h"
#include "render/blocks.h"
#include "render/culling.h"
#include "render/horizon.h"
#include "world/ground.h"
#include "world/landcover.h"
#include "terrain.glsl.h"

#define CHUNKS_PER_FRAME (6)
#define GRID (32)                       // quads per chunk side, must be even. Smaller chunks fit the picture better
#define VERTS_PER_SIDE (GRID + 1)
#define BORDER (2)                      // points around the chunk, for the normals of the next lower level of detail
#define POINTS_PER_SIDE (VERTS_PER_SIDE + 2 * BORDER)
#define NUM_GRID_VERTS (VERTS_PER_SIDE * VERTS_PER_SIDE)
#define NUM_SKIRT_VERTS (4 * VERTS_PER_SIDE)
#define NUM_VERTS (NUM_GRID_VERTS + NUM_SKIRT_VERTS)
#define NUM_INDICES ((GRID * GRID + 4 * GRID) * 6)
#define LEAF_SIZE (5.0f)
#define NUM_LEVELS (12)                 // the largest chunk is 10 km
#define ROOTS (6)                       // that many of them in both directions
#define DETAIL_LEVELS (2)               // the lowest levels only exist at roads and streams
// How close a chunk must be to be split, relative to its size. Seen from the side, the triangles far away are much
// smaller than a pixel, so they can be larger.
#define SPLIT_NEAR (2.55f)
#define SPLIT_FAR (1.5f)
#define FAR_DIST (300.0f)
// A chunk changes to the next lower level between these parts of the distance where that one is split. It starts later
// if the chunk itself is still split there.
#define MORPH_START (0.75f)
#define MORPH_END (0.96f)
#define MAX_CHUNKS (2048)
#define MAX_REQUESTS (256)
#define KEEP_FRAMES (120)

typedef struct {
    // Everything exists twice, the second one is for the next lower level of detail. The shader slowly changes from one
    // to the other, otherwise the ground would jump when the level changes.
    float height, morph;
    int8_t normal[4];                   // xz, and xz in the lower level
    uint8_t info[4];                    // height of the trees, or in the detail levels how worn a road is,
                                        // the distance to roads and streams, and the height of the grain
    uint8_t lower_info[4];
} chunk_vertex_t;

typedef struct {
    int level, x, z;                    // position in units of the chunk size
} chunk_id_t;

typedef struct {
    chunk_id_t id;
    bool valid;
    bool detail;                        // has a road or a stream
    bool waiting;                       // it's drawn itself, because at least one of its four parts is missing
    uint32_t last_used;
    float split;                        // distance where the next larger chunk was split
    float lo, hi;
    horizon_heights_t heights;          // also with the forest and the grain
} chunk_t;

typedef struct {
    float split;                // factor for all split distances
    // Ruts and the banks of streams only exist in the detail levels, and close to the camera one sees how they grow. So
    // chunks with a road or a stream are split further away, in meters for each level. 0: like all other chunks
    float detail_split[4];
} quality_t;

static const quality_t qualities[RENDER_NUM_QUALITIES] = {
    [RENDER_QUALITY_LOW] = { 0.65f, { 0.0f, 25.0f, 51.0f, 0.0f } },
    [RENDER_QUALITY_MEDIUM] = { 1.0f, { 0.0f, 35.0f, 80.0f, 0.0f } },
    [RENDER_QUALITY_HIGH] = { 1.0f, { 0.0f, 50.0f, 120.0f, 140.0f } },
};

static struct {
    render_quality_t quality;
    sg_pipeline pip, low_pip;           // created when they are needed, their shader is the largest one
    sg_pipeline soil_pip;
    blocks_t* blocks;                   // the vertices of the chunks, with the same index
    gfx_texture_t control, albedo, normal;
    gfx_texture_t outer_control, outer_albedo, outer_normal;
    sg_sampler nearest_smp, map_smp;
    chunk_t chunks[MAX_CHUNKS];
    int draw_list[MAX_CHUNKS], num_draw;    // all around the camera
    int visible[MAX_CHUNKS], num_visible;   // the ones in the picture, from front to back
    struct { chunk_id_t id; float dist; } requests[MAX_REQUESTS];
    int num_requests;
    uint32_t frame;
    vec3_t eye;
    bool near_changed;
    int num_drawn;
} state;

static float chunk_size(int level) {
    return LEAF_SIZE * (float)(1 << level);
}

static float split_dist(int level, bool detail) {
    const quality_t* q = &qualities[state.quality];
    const float size = chunk_size(level);
    const float dist = q->split * fminf(SPLIT_NEAR * size, fmaxf(SPLIT_FAR * size, FAR_DIST));
    return detail && level < COUNTOF(q->detail_split) ? fmaxf(dist, q->detail_split[level]) : dist;
}

//=== setup ====================================================================
static void init_blocks(void) {
    static uint8_t verts[NUM_VERTS][2];     // position in the chunk, the same as grid_pos() in the shader
    static uint16_t indices[NUM_INDICES];
    for (int i = 0; i < NUM_GRID_VERTS; i++) {
        verts[i][0] = (uint8_t)(i % VERTS_PER_SIDE);
        verts[i][1] = (uint8_t)(i / VERTS_PER_SIDE);
    }
    // the skirt hides the gaps between different levels of detail
    int num = 0;
    for (int side = 0; side < 4; side++) {
        for (int i = 0; i < VERTS_PER_SIDE; i++) {
            uint8_t* v = verts[NUM_GRID_VERTS + side * VERTS_PER_SIDE + i];
            v[0] = (uint8_t)(side == 0 || side == 1 ? i : (side == 2 ? 0 : GRID));
            v[1] = (uint8_t)(side == 2 || side == 3 ? i : (side == 0 ? 0 : GRID));
        }
        for (int i = 0; i < GRID; i++) {
            const uint8_t* a = verts[NUM_GRID_VERTS + side * VERTS_PER_SIDE + i];
            const uint8_t* b = verts[NUM_GRID_VERTS + side * VERTS_PER_SIDE + i + 1];
            const uint16_t top_a = (uint16_t)(a[1] * VERTS_PER_SIDE + a[0]),
                           top_b = (uint16_t)(b[1] * VERTS_PER_SIDE + b[0]);
            const uint16_t low_a = (uint16_t)(NUM_GRID_VERTS + side * VERTS_PER_SIDE + i),
                           low_b = (uint16_t)(low_a + 1);
            const bool flip = side == 0 || side == 3;
            const uint16_t quad[6] = { top_a, low_a, top_b, top_b, low_a, low_b };
            for (int k = 0; k < 6; k++) {
                indices[num++] = quad[flip ? 5 - k : k];
            }
        }
    }
    for (int z = 0; z < GRID; z++) {
        for (int x = 0; x < GRID; x++) {
            const uint16_t a = (uint16_t)(z * VERTS_PER_SIDE + x), b = (uint16_t)(a + 1);
            const uint16_t c = (uint16_t)(a + VERTS_PER_SIDE), d = (uint16_t)(c + 1);
            // alternating diagonals, these stay the same when every second vertex is removed
            const uint16_t even[6] = { a, c, d, a, d, b }, odd[6] = { a, c, b, b, c, d };
            memcpy(&indices[num], ((x + z) & 1) ? odd : even, sizeof(even));
            num += 6;
        }
    }
    state.blocks = blocks_create(&(blocks_desc_t){
        .max_blocks = MAX_CHUNKS,
        .num_verts = NUM_VERTS,
        .stride = sizeof(chunk_vertex_t),
        .attrs = {
            { offsetof(chunk_vertex_t, height), SG_VERTEXFORMAT_FLOAT2 },
            { offsetof(chunk_vertex_t, normal), SG_VERTEXFORMAT_BYTE4N },
            { offsetof(chunk_vertex_t, info), SG_VERTEXFORMAT_UBYTE4N },
            { offsetof(chunk_vertex_t, lower_info), SG_VERTEXFORMAT_UBYTE4N },
        },
        .indices = indices,
        .num_indices = NUM_INDICES,
        .label = "terrain-chunks",
    });
}

static gfx_texture_t make_map(const uint8_t* pixels, int width, bool mipmaps, const char* label) {
    int num_mips = 1;
    while (mipmaps && (width >> num_mips) > 0) {
        num_mips++;
    }
    size_t size = 0;
    for (int i = 0; i < num_mips; i++) {
        size += (size_t)(width >> i) * (size_t)(width >> i) * 4;
    }
    uint8_t* data = malloc(size);
    memcpy(data, pixels, (size_t)width * (size_t)width * 4);
    uint8_t* src = data;
    for (int i = 1; i < num_mips; i++) {
        const int w = width >> i;
        uint8_t* dst = src + (size_t)(2 * w) * (size_t)(2 * w) * 4;
        for (int y = 0; y < w; y++) {
            for (int x = 0; x < w * 4; x++) {
                const uint8_t* s = &src[(2 * y * 2 * w + 2 * (x / 4)) * 4 + (x & 3)];
                dst[y * w * 4 + x] = (uint8_t)((s[0] + s[4] + s[8 * w] + s[8 * w + 4] + 2) / 4);
            }
        }
        src = dst;
    }
    const gfx_texture_t res = gfx_texture_create(&(gfx_texture_desc_t){
        .width = width,
        .height = width,
        .num_mips = num_mips,
        .data = data,
        .size = size,
        .label = label,
    });
    free(data);
    return res;
}

void terrain_set_quality(render_quality_t quality) {
    state.quality = quality;
}

void terrain_init(const terrain_init_t* desc) {
    terrain_set_quality(desc->quality);
    rocks_init();
    init_blocks();
    const landmaps_t* maps = landcover_maps();
    state.control = make_map(maps->control, LANDMAP_SIZE, false, "terrain-control");
    state.albedo = make_map(maps->albedo, LANDMAP_SIZE, true, "terrain-albedo");
    state.normal = make_map(maps->normal, LANDMAP_SIZE, true, "terrain-normal");
    const landmaps_t* outer = landcover_outer_maps();
    state.outer_control = make_map(outer->control, OUTERMAP_SIZE, false, "terrain-outer-control");
    state.outer_albedo = make_map(outer->albedo, OUTERMAP_SIZE, true, "terrain-outer-albedo");
    state.outer_normal = make_map(outer->normal, OUTERMAP_SIZE, true, "terrain-outer-normal");
    state.nearest_smp = sg_make_sampler(&(sg_sampler_desc){
        .wrap_u = SG_WRAP_MIRRORED_REPEAT,
        .wrap_v = SG_WRAP_MIRRORED_REPEAT,
        .label = "terrain-nearest-sampler",
    });
    state.map_smp = sg_make_sampler(&(sg_sampler_desc){
        .min_filter = SG_FILTER_LINEAR,
        .mag_filter = SG_FILTER_LINEAR,
        .mipmap_filter = SG_FILTER_LINEAR,
        .wrap_u = SG_WRAP_MIRRORED_REPEAT,
        .wrap_v = SG_WRAP_MIRRORED_REPEAT,
        .max_anisotropy = 4,
        .label = "terrain-map-sampler",
    });
    state.soil_pip = blocks_make_pipeline(state.blocks, RENDER_SOIL, &(sg_pipeline_desc){
        .shader = sg_make_shader(soil_map_shader_desc(sg_query_backend())),
        .cull_mode = SG_CULLMODE_NONE,
        .label = "terrain-soil-pipeline",
    });
}

//=== chunks ===================================================================
static uint8_t pack_dist(float d) {
    return to_u8((d - ROAD_DIST_MIN) / (ROAD_DIST_MAX - ROAD_DIST_MIN));
}

// how much of the fine part of the ground is visible with this distance between the vertices
static float fine_scale(float step) {
    return step < 0.2f ? 1.0f : (step < 0.4f ? 0.7f : 0.0f);
}

// a vertex at the border of two parts belongs to both
static void add_heights(horizon_heights_t* heights, int x, int z, float lo, float hi) {
    enum { QUADS = GRID / HORIZON_PARTS };
    static_assert(QUADS * HORIZON_PARTS == GRID, "GRID must be a multiple of HORIZON_PARTS");
    const int x0 = clampi(x - 1, 0, GRID - 1) / QUADS, x1 = clampi(x, 0, GRID - 1) / QUADS;
    const int z0 = clampi(z - 1, 0, GRID - 1) / QUADS, z1 = clampi(z, 0, GRID - 1) / QUADS;
    for (int pz = z0; pz <= z1; pz++) {
        for (int px = x0; px <= x1; px++) {
            const int i = pz * HORIZON_PARTS + px;
            heights->lo[i] = fminf(heights->lo[i], lo);
            heights->hi[i] = fmaxf(heights->hi[i], hi);
        }
    }
}

// The next lower level of detail only has every second vertex, the others are in the middle between two of them.
// Returns how far these two are away in an array with 'stride' items per row, 0 for a vertex which is in both levels.
static int lower_offset(int x, int z, int stride) {
    if ((x & 1) && (z & 1)) {
        // the diagonals alternate, see init_blocks()
        return (((x >> 1) + (z >> 1)) & 1) == 0 ? stride + 1 : stride - 1;
    }
    return (x & 1) ? 1 : ((z & 1) ? stride : 0);
}

// 'h' points to the height of a vertex, 'dist' is the number of points to the next vertices
static vec3_t grid_normal(const float* h, int dist, float step) {
    const int row = dist * POINTS_PER_SIDE;
    return vm_normalize(vec3(h[-dist] - h[dist], 2.0f * (float)dist * step, h[-row] - h[row]));
}

static void build_chunk(int index, chunk_id_t id) {
    static ground_info_t infos[POINTS_PER_SIDE * POINTS_PER_SIDE];
    static float heights[POINTS_PER_SIDE * POINTS_PER_SIDE];
    static float lower[POINTS_PER_SIDE * POINTS_PER_SIDE];      // in the next lower level of detail
    static chunk_vertex_t verts[NUM_VERTS];
    const float size = chunk_size(id.level), step = size / GRID;
    const float x0 = (float)id.x * size, z0 = (float)id.z * size;
    const int stride = POINTS_PER_SIDE;
    float row[POINTS_PER_SIDE];
    for (int x = 0; x < stride; x++) {
        row[x] = x0 + (float)(x - BORDER) * step;
    }
    for (int z = 0; z < stride; z++) {
        ground_row(row, z0 + (float)(z - BORDER) * step, stride, &infos[z * stride]);
        for (int x = 0; x < stride; x++) {
            const int i = z * stride + x;
            heights[i] = infos[i].height - (1.0f - fine_scale(step)) * infos[i].fine;
            lower[i] = infos[i].height - (1.0f - fine_scale(2.0f * step)) * infos[i].fine;
        }
    }
    chunk_t* c = &state.chunks[index];
    *c = (chunk_t){ .id = id, .valid = true, .last_used = state.frame, .lo = 1e6f, .hi = -1e6f };
    for (int i = 0; i < COUNTOF(c->heights.lo); i++) {
        c->heights.lo[i] = 1e6f;
        c->heights.hi[i] = -1e6f;
    }
    const bool detail = id.level < DETAIL_LEVELS;
    for (int z = 0; z < VERTS_PER_SIDE; z++) {
        for (int x = 0; x < VERTS_PER_SIDE; x++) {
            const int i = (z + BORDER) * stride + x + BORDER;
            const ground_info_t* g = &infos[i];
            const float *hp = &heights[i], *lp = &lower[i];
            const float h = *hp;
            const int k = lower_offset(x, z, stride);
            const float morph = 0.5f * (lp[-k] + lp[k]);
            const vec3_t n = grid_normal(hp, 1, step);
            const vec3_t ln = vm_normalize(vm_add(grid_normal(lp - k, 2, step), grid_normal(lp + k, 2, step)));
            const float wx = x0 + (float)x * step, wz = z0 + (float)z * step;
            const land_info_t land = landcover_info(wx, wz);
            const float crop = g->road > 0.3f && land.forest < 0.4f ? landcover_crop_height(wx, wz) : 0.0f;
            verts[z * VERTS_PER_SIDE + x] = (chunk_vertex_t){
                .height = h,
                .morph = morph,
                .normal = { to_s8(n.x), to_s8(n.z), to_s8(ln.x), to_s8(ln.z) },
                .info = {
                    detail ? to_u8(g->worn) : to_u8(land.canopy / CANOPY_MAX),
                    pack_dist(g->road), pack_dist(g->shore), to_u8(0.5f * crop),
                },
            };
            c->detail = c->detail || g->road < GROUND_FINE_ROAD || g->shore < GROUND_FINE_SHORE;
            c->lo = fminf(c->lo, h);
            c->hi = fmaxf(c->hi, h);
            // in the shader, both can be added to the height
            add_heights(&c->heights, x, z, fminf(h, morph), fmaxf(h, morph) + fmaxf(land.canopy, crop));
        }
    }
    for (int i = 0; i < NUM_GRID_VERTS; i++) {
        const int k = lower_offset(i % VERTS_PER_SIDE, i / VERTS_PER_SIDE, VERTS_PER_SIDE);
        for (int j = 0; j < COUNTOF(verts[i].info); j++) {
            verts[i].lower_info[j] = (uint8_t)((verts[i - k].info[j] + verts[i + k].info[j]) / 2);
        }
    }
    const float skirt = 0.09f * size;
    for (int side = 0; side < 4; side++) {
        for (int i = 0; i < VERTS_PER_SIDE; i++) {
            const int x = side < 2 ? i : (side == 2 ? 0 : GRID), z = side >= 2 ? i : (side == 0 ? 0 : GRID);
            chunk_vertex_t* v = &verts[NUM_GRID_VERTS + side * VERTS_PER_SIDE + i];
            *v = verts[z * VERTS_PER_SIDE + x];
            v->height -= skirt;
            v->morph -= skirt;
        }
    }
    blocks_write(state.blocks, index, verts);
}

static uint32_t hash_chunk(chunk_id_t id) {
    return (uint32_t)id.x * 73856093u ^ (uint32_t)id.z * 19349663u ^ (uint32_t)id.level * 83492791u;
}

static int find_chunk(chunk_id_t id) {
    // the table is small enough for open addressing, the slot is only a hint
    const uint32_t h = hash_chunk(id);
    for (int i = 0; i < 64; i++) {
        const int k = (int)((h + (uint32_t)i) % MAX_CHUNKS);
        const chunk_t* c = &state.chunks[k];
        if (c->valid && c->id.level == id.level && c->id.x == id.x && c->id.z == id.z) {
            return k;
        }
    }
    return -1;
}

static bool add_chunk(chunk_id_t id) {
    const uint32_t h = hash_chunk(id);
    int best = -1;
    for (int i = 0; i < 64; i++) {
        const int k = (int)((h + (uint32_t)i) % MAX_CHUNKS);
        const chunk_t* c = &state.chunks[k];
        if (!c->valid) {
            best = k;
            break;
        }
        if (c->last_used + KEEP_FRAMES < state.frame && (best < 0 || c->last_used < state.chunks[best].last_used)) {
            best = k;
        }
    }
    if (best < 0) {
        return false;
    }
    build_chunk(best, id);
    return true;
}

static float chunk_dist(chunk_id_t id, float lo, float hi) {
    const float size = chunk_size(id.level);
    const float x0 = (float)id.x * size, z0 = (float)id.z * size;
    const float dx = fmaxf(fmaxf(x0 - state.eye.x, state.eye.x - x0 - size), 0.0f);
    const float dz = fmaxf(fmaxf(z0 - state.eye.z, state.eye.z - z0 - size), 0.0f);
    const float dy = fmaxf(fmaxf(lo - state.eye.y, state.eye.y - hi), 0.0f);
    return sqrtf(dx * dx + dy * dy + dz * dz);
}

static void request(chunk_id_t id, float dist) {
    if (state.num_requests < MAX_REQUESTS) {
        state.requests[state.num_requests].id = id;
        state.requests[state.num_requests++].dist = dist - 0.5f * chunk_size(id.level);
    }
}

// 'split': distance where the next larger chunk was split
static void traverse(chunk_id_t id, float split) {
    const int index = find_chunk(id);
    if (index < 0) {
        request(id, 0.0f);
        return;
    }
    chunk_t* c = &state.chunks[index];
    c->last_used = state.frame;
    c->split = split;
    const bool can_split = id.level > DETAIL_LEVELS || (id.level > 0 && c->detail);
    const float dist = chunk_dist(id, c->lo, c->hi);
    const float own_split = split_dist(id.level, c->detail);
    if (can_split && dist < own_split) {
        int found[4];
        bool ready = true;
        for (int i = 0; i < 4; i++) {
            const chunk_id_t child = { id.level - 1, 2 * id.x + (i & 1), 2 * id.z + (i >> 1) };
            found[i] = find_chunk(child);
            if (found[i] < 0) {
                request(child, chunk_dist(child, c->lo, c->hi));
                ready = false;
            } else {
                state.chunks[found[i]].last_used = state.frame;
            }
        }
        state.near_changed = state.near_changed || (ready && c->waiting && dist < RENDER_SOIL_RADIUS);
        c->waiting = !ready;
        if (ready) {
            for (int i = 0; i < 4; i++) {
                traverse(state.chunks[found[i]].id, own_split);
            }
            return;
        }
    }
    if (state.num_draw < MAX_CHUNKS) {
        state.draw_list[state.num_draw++] = index;
    }
}

// creates up to 'budget' missing chunks, returns the number of chunks which are still missing
static int update_chunks(vec3_t eye, int budget) {
    state.eye = eye;
    int missing = 0;
    // new chunks are added top-down, so a second pass can already use them
    while (true) {
        state.frame++;
        state.num_draw = 0;
        state.num_requests = 0;
        for (int i = 0; i < ROOTS * ROOTS; i++) {
            const chunk_id_t root = { NUM_LEVELS - 1, i % ROOTS - ROOTS / 2, i / ROOTS - ROOTS / 2 };
            traverse(root, split_dist(NUM_LEVELS, false));
        }
        missing = state.num_requests;
        int num = 0;
        for (; num < state.num_requests && budget > 0; num++, budget--) {
            int best = num;
            for (int i = num + 1; i < state.num_requests; i++) {
                if (state.requests[i].dist < state.requests[best].dist) {
                    best = i;
                }
            }
            const chunk_id_t id = state.requests[best].id;
            state.requests[best] = state.requests[num];
            add_chunk(id);
        }
        if (num == 0 || budget == 0) {
            break;
        }
    }
    return missing;
}

static void record_result(chunk_id_t id, culling_result_t result) {
    const float size = chunk_size(id.level);
    const vec2_t lo = vec2((float)id.x * size, (float)id.z * size);
    culling_add(CULLING_TERRAIN, result, lo, vec2(lo.x + size, lo.y + size));
}

static bool is_in_view(const chunk_t* c) {
    const float size = chunk_size(c->id.level), height = c->hi - c->lo + 30.0f;
    const vec3_t center =
        vec3(((float)c->id.x + 0.5f) * size, 0.5f * (c->lo + c->hi) + 10.0f, ((float)c->id.z + 0.5f) * size);
    return render_is_visible(center, 0.5f * sqrtf(2.0f * size * size + height * height));
}

static int compare_chunks(const void* a, const void* b) {
    const chunk_t *ca = &state.chunks[*(const int*)a], *cb = &state.chunks[*(const int*)b];
    const float da = chunk_dist(ca->id, ca->lo, ca->hi), db = chunk_dist(cb->id, cb->lo, cb->hi);
    return (da > db) - (da < db);
}

// Which chunks are in the picture, from front to back: the shader is expensive, and then it doesn't run for the ground
// behind a hill.
static void find_visible(void) {
    static horizon_item_t items[MAX_CHUNKS];
    static int inside[MAX_CHUNKS];
    int num = 0;
    qsort(state.draw_list, (size_t)state.num_draw, sizeof(state.draw_list[0]), compare_chunks);
    for (int i = 0; i < state.num_draw; i++) {
        const chunk_t* c = &state.chunks[state.draw_list[i]];
        const float size = chunk_size(c->id.level);
        if (is_in_view(c)) {
            items[num] = (horizon_item_t){ (float)c->id.x * size, (float)c->id.z * size, size, &c->heights };
            inside[num++] = state.draw_list[i];
        } else {
            record_result(c->id, CULLING_OUTSIDE);
        }
    }
    horizon_find_hidden(items, num);
    state.num_visible = 0;
    for (int i = 0; i < num; i++) {
        record_result(state.chunks[inside[i]].id, items[i].hidden ? CULLING_OBSCURED : CULLING_DRAWN);
        if (!items[i].hidden) {
            state.visible[state.num_visible++] = inside[i];
        }
    }
}

int terrain_update(vec3_t eye, bool all) {
    state.near_changed = false;
    const int missing = update_chunks(eye, all ? 1000 : CHUNKS_PER_FRAME);
    // before anything is drawn, others also need the horizon
    find_visible();
    return missing + rocks_update(eye, all ? 1000 : 1);
}

bool terrain_near_changed(void) {
    return state.near_changed;
}

//=== drawing ==================================================================
static sg_pipeline scene_pipeline(void) {
    const sg_backend backend = sg_query_backend();
    const bool low = state.quality == RENDER_QUALITY_LOW;
    sg_pipeline* pip = low ? &state.low_pip : &state.pip;
    if (pip->id == SG_INVALID_ID) {
        *pip = blocks_make_pipeline(state.blocks, RENDER_SCENE, &(sg_pipeline_desc){
            .shader = sg_make_shader(low ? terrain_low_shader_desc(backend) : terrain_shader_desc(backend)),
            .cull_mode = SG_CULLMODE_BACK,
            .label = low ? "terrain-low-pipeline" : "terrain-pipeline",
        });
    }
    return render_scene_pipeline(*pip, terrain_debug_shader_desc(backend));
}

static void draw_chunks(render_stage_t stage, float plant_range) {
    static block_draw_t list[MAX_CHUNKS];
    sg_bindings bind = {
        .views = { [VIEW_control_map] = state.control.view,
                   [VIEW_albedo_map] = state.albedo.view,
                   [VIEW_normal_map] = state.normal.view,
                   [VIEW_outer_control_map] = state.outer_control.view,
                   [VIEW_outer_albedo_map] = state.outer_albedo.view,
                   [VIEW_outer_normal_map] = state.outer_normal.view },
        .samplers = { [SMP_nearest_smp] = state.nearest_smp, [SMP_map_smp] = state.map_smp },
    };
    render_bind(&bind);
    if (stage == RENDER_SCENE) {
        // in the slot of the soil map, which this shader doesn't use
        bind.views[VIEW_ground_map] = render_ground_map();
    }
    sg_apply_pipeline(stage == RENDER_SCENE ? scene_pipeline() : state.soil_pip);
    render_apply_uniforms(stage);
    const bool is_scene = stage == RENDER_SCENE;
    const int* chunks = is_scene ? state.visible : state.draw_list;
    const int num = is_scene ? state.num_visible : state.num_draw;
    state.num_drawn = 0;
    for (int i = 0; i < num; i++) {
        const chunk_t* c = &state.chunks[chunks[i]];
        if (!is_scene && !is_in_view(c)) {
            continue;
        }
        const float size = chunk_size(c->id.level);
        const float detail = (float)(DETAIL_LEVELS - c->id.level);
        const float morph_start = fmaxf(MORPH_START * c->split, split_dist(c->id.level, c->detail));
        const float morph_end = MORPH_END * c->split;
        list[state.num_drawn++] = (block_draw_t){
            .index = chunks[i],
            // 'chunk' and 'morph' in the shader. The last detail level fades out, together with its vertices.
            .params = {
                { (float)c->id.x * size, (float)c->id.z * size, size / GRID, detail },
                { morph_start, 1.0f / (morph_end - morph_start), plant_range, 0.0f },
            },
        };
    }
    blocks_draw(state.blocks, &bind, list, state.num_drawn);
}

void terrain_draw(render_stage_t stage, int cascade, float plant_range) {
    if (stage != RENDER_SOIL) {
        rocks_draw(stage, cascade);
    }
    if (stage == RENDER_SHADOW) {
        return;
    }
    draw_chunks(stage, plant_range);
}

int terrain_num_drawn(void) {
    return state.num_drawn;
}
