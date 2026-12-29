// LLM maintained
#include <assert.h>
#include <stdlib.h>
#include <string.h>
#include "map/impl/map_data.h"
#include "world/world.h"
#include "world/heightmap.h"
#include "world/streams.h"
#include "world/paths.h"
#include "world/settlement.h"
#include "procgen/building.h"
#include "world/landcover.h"

#define N MAP_TEXTURE_SIZE
#define NUM_MIPS (6)
#define MAX_LINES (32 * 1024)
#define MAX_RUN (4096)
#define TOLERANCE (0.4f)            // lines can be this wrong, in meters
#define NUMBER_CELL (512.0f)        // one number on a contour line in each cell
#define NUMBER_STEP (50)            // only on these contour lines

static struct {
    map_data_t data;
    map_line_t* lines;
    int num_lines;
} state;

//=== textures =================================================================
// only for normal positive numbers
static uint16_t to_half(float x) {
    if (x < 6.2e-5f) {
        return 0;
    }
    uint32_t bits;
    memcpy(&bits, &x, 4);
    return (uint16_t)(((bits + (1u << 12)) >> 13) - ((127 - 15) << 10));
}

static float* make_heights(void) {
    static_assert(HEIGHTMAP_SIZE == 2 * N, "one pixel is 2x2 samples");
    const float* src = heightmap_data();
    float* res = malloc(N * N * sizeof(float));
    for (int i = 0; i < N * N; i++) {
        const float* s = &src[(i / N) * 4 * N + (i % N) * 2];
        res[i] = heightmap_altitude(0.25f * (s[0] + s[1] + s[2 * N] + s[2 * N + 1]));
    }
    return res;
}

// half of the size in each direction
static void shrink(const float* src, float* dst, int n, int channels) {
    for (int i = 0; i < n * n * channels; i++) {
        const float* s = &src[(i / channels / n) * 4 * n * channels + (i / channels % n) * 2 * channels + i % channels];
        dst[i] = 0.25f * (s[0] + s[channels] + s[2 * n * channels] + s[(2 * n + 1) * channels]);
    }
}

static sg_view make_view(sg_pixel_format format, sg_range data, const char* label) {
    const sg_image img = sg_make_image(&(sg_image_desc){
        .width = N,
        .height = N,
        .num_mipmaps = NUM_MIPS,
        .pixel_format = format,
        .data = data,
        .label = label,
    });
    return sg_make_view(&(sg_view_desc){ .texture.image = img, .label = label });
}

// Half floats have steps of 0.5 m at this height, so the second channel has the rest. Both can be filtered.
static void init_height_texture(const float* heights) {
    float* level = malloc(N * N * sizeof(float));
    uint16_t* pixels = malloc(N * N * 2 * sizeof(uint16_t) * 4 / 3 + 1024);
    memcpy(level, heights, N * N * sizeof(float));
    size_t num = 0;
    for (int n = N; n > (N >> NUM_MIPS); n /= 2) {
        if (n < N) {
            shrink(level, level, n, 1);
        }
        for (int i = 0; i < n * n; i++) {
            const float high = 16.0f * floorf(level[i] / 16.0f);
            pixels[num++] = to_half(high);
            pixels[num++] = to_half(level[i] - high);
        }
    }
    const sg_range data = { pixels, num * sizeof(uint16_t) };
    state.data.heights = make_view(SG_PIXELFORMAT_RG16F, data, "map-heights");
    free(level);
    free(pixels);
}

// blurs in one direction, so that the edge of a forest is a smooth line and not a row of pixels
static void blur(const float* src, float* dst, int step) {
    for (int i = 0; i < N * N * 4; i++) {
        const int pos = step == 1 ? i / 4 % N : i / 4 / N;
        const float left = src[pos > 0 ? i - 4 * step : i], right = src[pos < N - 1 ? i + 4 * step : i];
        dst[i] = 0.25f * (left + right) + 0.5f * src[i];
    }
}

static void init_land_texture(void) {
    static_assert(LANDMAP_SIZE == 2 * N, "one pixel is 2x2 pixels of the maps");
    const uint8_t* control = landcover_maps()->control;
    float* level = calloc(N * N * 4, sizeof(float));
    float* temp = malloc(N * N * 4 * sizeof(float));
    for (int i = 0; i < LANDMAP_SIZE * LANDMAP_SIZE; i++) {
        const uint8_t* c = &control[i * 4];
        const land_type_t type = (land_type_t)(c[1] & 15);
        float* dst = &level[((i / LANDMAP_SIZE / 2) * N + i % LANDMAP_SIZE / 2) * 4];
        dst[0] += 0.25f * sat((float)c[0] / 200.0f);
        dst[1] += type >= LAND_RYE && type <= LAND_FALLOW ? 0.25f : 0.0f;
        dst[2] += type == LAND_GARDEN || type == LAND_YARD ? 0.25f : 0.0f;
        dst[3] += type == LAND_SPOIL ? 0.25f : 0.0f;
    }
    for (int i = 0; i < 2; i++) {
        blur(level, temp, 1);
        blur(temp, level, N);
    }
    uint8_t* pixels = malloc(N * N * 4 * 4 / 3 + 1024);
    size_t num = 0;
    for (int n = N; n > (N >> NUM_MIPS); n /= 2) {
        if (n < N) {
            shrink(level, level, n, 4);
        }
        for (int i = 0; i < n * n * 4; i++) {
            pixels[num++] = to_u8(level[i]);
        }
    }
    const sg_range data = { pixels, num };
    state.data.land = make_view(SG_PIXELFORMAT_RGBA8, data, "map-land");
    free(level);
    free(temp);
    free(pixels);
}

//=== lines ====================================================================
static void add_line(vec2_t a, vec2_t b, float width, float along, uint32_t color) {
    assert(state.num_lines < MAX_LINES);
    state.lines[state.num_lines++] = (map_line_t){ a, b, width, along, color };
}

static float line_distance(vec2_t p, vec2_t a, vec2_t b) {
    const vec2_t d = vm_sub(b, a), e = vm_sub(p, a);
    const float t = sat(vm_dot(d, e) / fmaxf(vm_dot(d, d), 1e-6f));
    return vm_length(vec2(e.x - t * d.x, e.y - t * d.y));
}

// Leaves out the points which don't change the shape (Ramer-Douglas-Peucker).
static void add_run(const vec2_t* p, const float* width, int first, int last, uint32_t color, float* along) {
    float max_dist = 0.0f;
    int index = first;
    for (int i = first + 1; i < last; i++) {
        const float dist = line_distance(p[i], p[first], p[last]);
        if (dist > max_dist) {
            max_dist = dist;
            index = i;
        }
    }
    if (max_dist > TOLERANCE) {
        add_run(p, width, first, index, color, along);
        add_run(p, width, index, last, color, along);
    } else {
        add_line(p[first], p[last], 0.5f * (width[first] + width[last]), *along, color);
        *along += vm_distance(p[first], p[last]);
    }
}

static void begin_layer(map_layer_t layer) {
    state.data.layers[layer].first = state.num_lines;
}

static void end_layer(map_layer_t layer) {
    state.data.layers[layer].num = state.num_lines - state.data.layers[layer].first;
}

static void add_streams(void) {
    static vec2_t pos[MAX_RUN];
    static float width[MAX_RUN];
    for (int i = 0; i < streams_num(); i++) {
        const stream_t* s = streams_get(i);
        const stream_point_t* p = &streams_points()[s->first];
        const int num = s->num < MAX_RUN ? s->num : MAX_RUN;
        for (int k = 0; k < num; k++) {
            pos[k] = p[k].pos;
            width[k] = p[k].width;
        }
        // the width changes slowly, but not at a confluence
        float along = 0.0f;
        for (int k = 0; k < num - 1; k += 48) {
            add_run(pos, width, k, k + 48 < num ? k + 48 : num - 1, 0, &along);
        }
    }
}

static map_layer_t path_layer(const path_t* path) {
    if (path->width >= 4.0f && !path->is_street) {
        return MAP_MAIN_ROADS;
    }
    if (path->width >= 3.0f || path->is_street) {
        return path->width >= 2.4f ? MAP_ROADS : MAP_PATHS;
    }
    return path->width >= 2.5f ? MAP_WAYS : MAP_PATHS;
}

static void add_paths(map_layer_t layer) {
    static vec2_t pos[MAX_RUN];
    static float width[MAX_RUN];
    for (int i = 0; i < paths_num(); i++) {
        const path_t* path = paths_get(i);
        // the second track of a road isn't another road
        if (path->is_track || path_layer(path) != layer) {
            continue;
        }
        const int num = path->num < MAX_RUN ? path->num : MAX_RUN;
        for (int k = 0; k < num; k++) {
            pos[k] = paths_points()[path->first + k].pos;
            width[k] = path->width;
        }
        float along = 0.0f;
        add_run(pos, width, 0, num - 1, 0, &along);
    }
}

// a building is a wide line without round ends
static void add_buildings(void) {
    for (int i = 0; i < settlement_num_buildings(); i++) {
        const placed_building_t* placed = settlement_building(i);
        const building_t* b = &placed->building;
        if (b->type == BUILDING_RUIN) {
            // only the walls
            ruin_wall_t walls[RUIN_MAX_WALLS];
            const int num = ruin_walls(b, walls);
            for (int k = 0; k < num; k++) {
                const ruin_wall_t* w = &walls[k];
                const vec2_t p0 = placed_to_world(placed, w->a.x, w->a.y);
                const vec2_t p1 = placed_to_world(placed, w->b.x, w->b.y);
                add_line(p0, p1, 1.0f, 0.0f, 0);
            }
            continue;
        }
        switch (b->type) {
            case BUILDING_KILN: case BUILDING_CONE_HUT: case BUILDING_ORE: case BUILDING_MONUMENT: case BUILDING_HEART:
            case BUILDING_BRIDGE: case BUILDING_WELL: case BUILDING_CROSS: case BUILDING_FENCE: case BUILDING_STALL:
            case BUILDING_WOODPILE: case BUILDING_HAYSTACK: case BUILDING_CART: case BUILDING_OVEN:
            case BUILDING_DUNGHEAP: case BUILDING_GARDEN: case BUILDING_WEIR: case BUILDING_GRAVE:
            case BUILDING_GALLOWS: case BUILDING_CLOISTER: case BUILDING_BARRELS:
            case BUILDING_BEEHIVES:
                continue;
            default: break;
        }
        const vec2_t p0 = placed_to_world(placed, -0.5f * b->w, 0.0f);
        const vec2_t p1 = placed_to_world(placed, 0.5f * b->w, 0.0f);
        add_line(p0, p1, b->d, 0.0f, 0);
    }
}

//=== numbers on contour lines =================================================
static float height_at(const float* heights, float x, float z) {
    const float u = vm_clamp((x + WORLD_HALF) / MAP_TEXTURE_CELL - 0.5f, 0.0f, (float)N - 1.01f);
    const float v = vm_clamp((z + WORLD_HALF) / MAP_TEXTURE_CELL - 0.5f, 0.0f, (float)N - 1.01f);
    const int i = (int)v * N + (int)u;
    const float fu = u - floorf(u), fv = v - floorf(v);
    return mix(mix(heights[i], heights[i + 1], fu), mix(heights[i + N], heights[i + N + 1], fu), fv);
}

// The top of a number points uphill, and only lines where it isn't upside down get one.
static bool find_number(const float* heights, float x, float z, map_number_t* res) {
    const float r = 25.0f;
    for (int i = 0; i < 400; i++) {
        const vec2_t p = vec2(x + 0.05f * NUMBER_CELL * (float)(i % 20), z + 0.05f * NUMBER_CELL * (float)(i / 20));
        const float h = height_at(heights, p.x, p.y);
        const vec2_t slope = vec2(
            (height_at(heights, p.x + r, p.y) - height_at(heights, p.x - r, p.y)) / (2.0f * r),
            (height_at(heights, p.x, p.y + r) - height_at(heights, p.x, p.y - r)) / (2.0f * r)
        );
        const float steep = vm_length(slope), line = roundf(h / NUMBER_STEP) * NUMBER_STEP;
        if (steep < 0.06f || steep > 0.3f || slope.y > -0.5f * steep || fabsf(h - line) > 14.0f * steep) {
            continue;
        }
        // exactly on the line
        const vec2_t q = mad2(p, slope, (line - h) / (steep * steep));
        // not where the line has a sharp bend
        const vec2_t dir = vec2(-slope.y / steep, slope.x / steep);
        const float a = height_at(heights, q.x + 45.0f * dir.x, q.y + 45.0f * dir.y);
        const float b = height_at(heights, q.x - 45.0f * dir.x, q.y - 45.0f * dir.y);
        if (fabsf(a - line) < 6.0f * steep && fabsf(b - line) < 6.0f * steep) {
            *res = (map_number_t){ .pos = q, .angle = atan2f(dir.y, dir.x), .height = (int)line };
            return true;
        }
    }
    return false;
}

static void init_numbers(const float* heights) {
    const int n = (int)(WORLD_SIZE / NUMBER_CELL);
    static_assert(MAP_MAX_NUMBERS >= 400, "one for each cell");
    for (int i = 0; i < n * n; i++) {
        const float x = NUMBER_CELL * (float)(i % n) - WORLD_HALF, z = NUMBER_CELL * (float)(i / n) - WORLD_HALF;
        map_number_t* number = &state.data.numbers[state.data.num_numbers];
        state.data.num_numbers += find_number(heights, x, z, number) ? 1 : 0;
    }
}

const map_data_t* map_data_init(void) {
    float* heights = make_heights();
    init_height_texture(heights);
    init_numbers(heights);
    free(heights);
    init_land_texture();
    state.lines = malloc(MAX_LINES * sizeof(map_line_t));
    for (int i = 0; i < MAP_NUM_LAYERS; i++) {
        const map_layer_t layer = (map_layer_t)i;
        begin_layer(layer);
        switch (layer) {
            case MAP_STREAMS: add_streams(); break;
            case MAP_BUILDINGS: add_buildings(); break;
            default: add_paths(layer); break;
        }
        end_layer(layer);
    }
    state.data.lines = sg_make_buffer(&(sg_buffer_desc){
        .data = { state.lines, (size_t)state.num_lines * sizeof(map_line_t) },
        .label = "map-lines",
    });
    free(state.lines);
    state.lines = 0;
    return &state.data;
}
