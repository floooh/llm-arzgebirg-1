// LLM maintained
#include <stdlib.h>
#include "cimgui.h"
#include "sokol_app.h"
#include "sokol_gfx.h"
#include "sokol_imgui.h"
#include "app/ui_map.h"
#include "render/render.h"
#include "world/world.h"
#include "world/heightmap.h"
#include "world/streams.h"
#include "world/paths.h"
#include "world/settlement.h"
#include "procgen/building.h"
#include "world/landcover.h"

#define SIZE LANDMAP_SIZE
#define NUM_MIPS (6)
#define MAX_ZOOM (6.0f)
#define MIN_STEP (3.0f)                 // shorter lines are combined, in pixels
#define BUILDINGS_ZOOM (0.12f)          // from here on, buildings are drawn
#define MAX_NAMES (64)

typedef enum { MODE_COLORS, MODE_LAND, MODE_ELEVATION, NUM_MODES } map_mode_t;

typedef struct {
    ImU32 color;
    ImVec2 last;
    bool valid;
} pen_t;

static struct {
    map_mode_t mode, painted;
    sg_image img;
    sg_view view;
    sg_sampler smp;
    vec2_t center;                      // in the world
    float zoom;                         // pixels per meter
    bool follow, streams, paths, buildings, names;
    ImDrawList* list;
    ImVec2 lo, hi;                      // area of the map on the screen
} state = {
    .painted = NUM_MODES, .follow = false, .streams = true, .paths = true, .buildings = true, .names = true,
};

static const char* land_names[NUM_LAND_TYPES] = {
    "wild", "meadow", "pasture", "rye", "oats", "stubble", "plowed", "fallow", "garden", "yard", "spoil", "cleared",
};

const char* ui_map_land_name(vec2_t pos) {
    const land_info_t land = landcover_info(pos.x, pos.y);
    return land.forest > 0.5f ? "forest" : land_names[land.type];
}

//=== image ====================================================================
static vec3_t rgb(uint32_t c) {
    return vec3((float)((c >> 16) & 0xFF), (float)((c >> 8) & 0xFF), (float)(c & 0xFF));
}

static vec3_t land_color(const uint8_t* control) {
    static const uint32_t colors[NUM_LAND_TYPES] = {
        0x9AA07A, 0x7DB85A, 0xA5C46A, 0xE3C35B, 0xD9D08A, 0xC9AE72, 0x8A5F43, 0xB5AF62, 0x4F9E8E, 0xB9A894,
        0xA8584A, 0xA89A5C,
    };
    return vm_lerp(rgb(colors[control[1] & 15]), rgb(0x2C5A33), sat((float)control[0] / 200.0f));
}

static vec3_t elevation_color(float height) {
    static const uint32_t colors[] = { 0x4E8F5B, 0x9DBB6A, 0xE0D28A, 0xC09058, 0x8E6248, 0xF0ECE6 };
    const float t = sat((heightmap_altitude(height) - 380.0f) / 620.0f) * (float)(COUNTOF(colors) - 1);
    const int i = clampi((int)t, 0, COUNTOF(colors) - 2);
    return vm_lerp(rgb(colors[i]), rgb(colors[i + 1]), t - (float)i);
}

static void paint(map_mode_t mode, uint8_t* pixels) {
    const landmaps_t* maps = landcover_maps();
    for (int i = 0; i < SIZE * SIZE; i++) {
        const int x = i % SIZE, z = i / SIZE;
        const float h = maps->height[i];
        const float left = maps->height[x > 0 ? i - 1 : i], up = maps->height[z > 0 ? i - SIZE : i];
        const uint8_t* a = &maps->albedo[i * 4];
        // the light comes from the north-west
        float light = 0.25f + sat(0.75f + 0.5f * (2.0f * h - left - up) / LANDMAP_CELL);
        vec3_t c;
        switch (mode) {
            case MODE_LAND: c = land_color(&maps->control[i * 4]); break;
            case MODE_ELEVATION:
                c = elevation_color(h);
                // contour lines, one for each 25 meters
                for (int k = 0; k < 2; k++) {
                    const float o = k ? up : left;
                    const float alt_h = heightmap_altitude(h), alt_o = heightmap_altitude(o);
                    const bool line = floorf(alt_h / 25.0f) != floorf(alt_o / 25.0f);
                    light *= line ? 0.75f : 1.0f;
                }
                break;
            default:
                // brighter than in the game, otherwise nothing is visible in the forests
                c = vec3(255.0f * sqrtf((float)a[0] / 255.0f), 255.0f * sqrtf((float)a[1] / 255.0f),
                         255.0f * sqrtf((float)a[2] / 255.0f));
                break;
        }
        c = vm_mul(c, light / 255.0f);
        pixels[i * 4 + 0] = to_u8(c.x);
        pixels[i * 4 + 1] = to_u8(c.y);
        pixels[i * 4 + 2] = to_u8(c.z);
        pixels[i * 4 + 3] = 255;
    }
}

static void update_image(void) {
    if (state.painted == state.mode) {
        return;
    }
    state.painted = state.mode;
    size_t size = 0;
    for (int i = 0; i < NUM_MIPS; i++) {
        size += (size_t)(SIZE >> i) * (SIZE >> i) * 4;
    }
    uint8_t* pixels = malloc(size);
    paint(state.mode, pixels);
    uint8_t* src = pixels;
    for (int n = SIZE / 2; n > (SIZE >> NUM_MIPS); n /= 2) {
        uint8_t* dst = src + (size_t)n * n * 16;
        for (int i = 0; i < n * n * 4; i++) {
            const uint8_t* s = src + (i / 4 / n) * n * 16 + (i / 4 % n) * 8 + i % 4;
            dst[i] = (uint8_t)((s[0] + s[4] + s[n * 8] + s[n * 8 + 4] + 2) / 4);
        }
        src = dst;
    }
    if (state.img.id != SG_INVALID_ID) {
        sg_destroy_view(state.view);
        sg_destroy_image(state.img);
    }
    state.img = sg_make_image(&(sg_image_desc){
        .width = SIZE,
        .height = SIZE,
        .num_mipmaps = NUM_MIPS,
        .data = { pixels, size },
        .label = "ui-map",
    });
    state.view = sg_make_view(&(sg_view_desc){ .texture.image = state.img, .label = "ui-map" });
    free(pixels);
}

//=== drawing ==================================================================
static ImVec2 to_screen(vec2_t p) {
    return (ImVec2){
        0.5f * (state.lo.x + state.hi.x) + (p.x - state.center.x) * state.zoom,
        0.5f * (state.lo.y + state.hi.y) + (p.y - state.center.y) * state.zoom,
    };
}

static vec2_t to_world(ImVec2 p) {
    return vec2(
        state.center.x + (p.x - 0.5f * (state.lo.x + state.hi.x)) / state.zoom,
        state.center.y + (p.y - 0.5f * (state.lo.y + state.hi.y)) / state.zoom
    );
}

static bool is_on_map(ImVec2 a, ImVec2 b, float border) {
    return fmaxf(a.x, b.x) > state.lo.x - border && fminf(a.x, b.x) < state.hi.x + border
        && fmaxf(a.y, b.y) > state.lo.y - border && fminf(a.y, b.y) < state.hi.y + border;
}

static void line_to(pen_t* pen, vec2_t pos, float width, bool is_last) {
    const ImVec2 p = to_screen(pos);
    if (pen->valid) {
        const float dx = p.x - pen->last.x, dy = p.y - pen->last.y;
        if (dx * dx + dy * dy < MIN_STEP * MIN_STEP && !is_last) {
            return;
        }
        if (is_on_map(pen->last, p, width)) {
            ImDrawList_AddLineEx(state.list, pen->last, p, pen->color, width, 0);
        }
    }
    pen->last = p;
    pen->valid = true;
}

static void draw_streams(void) {
    const stream_point_t* points = streams_points();
    for (int i = 0; i < streams_num(); i++) {
        const stream_t* s = streams_get(i);
        pen_t pen = { .color = IM_COL32(70, 125, 200, 255) };
        for (int k = 0; k < s->num; k++) {
            const stream_point_t* p = &points[s->first + k];
            const float min_width = vm_clamp(0.3f * p->width, 1.0f, 2.5f);
            line_to(&pen, p->pos, fmaxf(p->width * state.zoom, min_width), k == s->num - 1);
        }
    }
}

static void draw_paths(void) {
    const path_point_t* points = paths_points();
    for (int i = 0; i < paths_num(); i++) {
        const path_t* path = paths_get(i);
        pen_t pen = { .color = path->is_street ? IM_COL32(240, 225, 180, 255) : IM_COL32(215, 195, 150, 220) };
        for (int k = 0; k < path->num; k++) {
            line_to(&pen, points[path->first + k].pos, fmaxf(path->width * state.zoom, 1.0f), k == path->num - 1);
        }
    }
}

static void draw_buildings(void) {
    if (state.zoom < BUILDINGS_ZOOM) {
        return;
    }
    for (int i = 0; i < settlement_num_buildings(); i++) {
        const placed_building_t* placed = settlement_building(i);
        const building_t* b = &placed->building;
        const float x = 0.5f * b->w, z = 0.5f * b->d;
        const ImVec2 center = to_screen(vec2(placed->pos.x, placed->pos.z));
        if (!is_on_map(center, center, (x + z) * state.zoom)) {
            continue;
        }
        ImU32 color = IM_COL32(150, 70, 50, 255);
        switch (b->type) {
            case BUILDING_CHURCH: case BUILDING_ABBEY: color = IM_COL32(235, 235, 245, 255); break;
            case BUILDING_HALL: case BUILDING_KEEP: case BUILDING_TOWER: case BUILDING_GATE: case BUILDING_WALL:
                color = IM_COL32(165, 160, 155, 255);
                break;
            case BUILDING_FENCE: case BUILDING_BRIDGE: case BUILDING_DUNGHEAP: case BUILDING_WEIR:
                color = IM_COL32(110, 85, 60, 255);
                break;
            case BUILDING_GRAVE: color = IM_COL32(90, 95, 80, 255); break;
            case BUILDING_GARDEN: color = IM_COL32(80, 130, 60, 255); break;
            default: break;
        }
        ImDrawList_AddQuadFilled(
            state.list, to_screen(placed_to_world(placed, -x, -z)), to_screen(placed_to_world(placed, x, -z)),
            to_screen(placed_to_world(placed, x, z)), to_screen(placed_to_world(placed, -x, z)), color
        );
    }
}

// towns first, a name is only drawn if there's space for it
static void draw_names(void) {
    static const ImU32 colors[] = {
        [PLACE_TOWN] = IM_COL32(255, 214, 120, 255),      [PLACE_VILLAGE] = IM_COL32(255, 255, 245, 255),
        [PLACE_MONASTERY] = IM_COL32(230, 200, 255, 255), [PLACE_HAMMER] = IM_COL32(255, 170, 130, 255),
        [PLACE_MINE] = IM_COL32(255, 170, 130, 255),      [PLACE_MOUNTAIN] = IM_COL32(190, 255, 170, 255),
        [PLACE_FARM] = IM_COL32(255, 255, 245, 255),      [PLACE_DESERTED] = IM_COL32(190, 190, 180, 255),
    };
    static const place_type_t order[] = {
        PLACE_TOWN, PLACE_VILLAGE, PLACE_MOUNTAIN, PLACE_MONASTERY, PLACE_HAMMER, PLACE_MINE, PLACE_FARM,
        PLACE_DESERTED,
    };
    static struct { ImVec2 lo, hi; } used[MAX_NAMES];
    int num = 0;
    for (int i = 0; i < COUNTOF(order) * settlement_num_places(); i++) {
        const place_t* place = settlement_place(i % settlement_num_places());
        const ImVec2 p = to_screen(place->pos);
        if (place->type != order[i / settlement_num_places()] || !is_on_map(p, p, 0.0f)) {
            continue;
        }
        const ImVec2 size = igCalcTextSize(place->name);
        const ImVec2 lo = { p.x - 0.5f * size.x, p.y - size.y - 4.0f }, hi = { lo.x + size.x, lo.y + size.y };
        bool is_free = num < MAX_NAMES;
        for (int k = 0; k < num && is_free; k++) {
            is_free = lo.x > used[k].hi.x || hi.x < used[k].lo.x || lo.y > used[k].hi.y || hi.y < used[k].lo.y;
        }
        ImDrawList_AddCircleFilled(state.list, p, 3.0f, IM_COL32(0, 0, 0, 180), 0);
        ImDrawList_AddCircleFilled(state.list, p, 2.0f, colors[place->type], 0);
        if (is_free) {
            used[num].lo = lo;
            used[num++].hi = hi;
            ImDrawList_AddText(state.list, (ImVec2){ lo.x + 1.0f, lo.y + 1.0f }, IM_COL32(0, 0, 0, 220), place->name);
            ImDrawList_AddText(state.list, lo, colors[place->type], place->name);
        }
    }
}

static void draw_player(const player_t* player) {
    const ImVec2 p = to_screen(vec2(player->pos.x, player->pos.z));
    const float half = atanf(render_view()->tan_x), len = 45.0f;
    const float a = player->yaw - half, b = player->yaw + half;
    const ImVec2 pa = { p.x + len * sinf(a), p.y - len * cosf(a) }, pb = { p.x + len * sinf(b), p.y - len * cosf(b) };
    ImDrawList_AddTriangleFilled(state.list, p, pa, pb, IM_COL32(255, 255, 255, 70));
    ImDrawList_AddCircleFilled(state.list, p, 5.0f, IM_COL32(0, 0, 0, 255), 0);
    ImDrawList_AddCircleFilled(state.list, p, 4.0f, IM_COL32(255, 60, 40, 255), 0);
}

//=== window ===================================================================
void ui_map_init(void) {
    state.smp = sg_make_sampler(&(sg_sampler_desc){
        .min_filter = SG_FILTER_LINEAR,
        .mag_filter = SG_FILTER_LINEAR,
        .mipmap_filter = SG_FILTER_LINEAR,
        .wrap_u = SG_WRAP_CLAMP_TO_EDGE,
        .wrap_v = SG_WRAP_CLAMP_TO_EDGE,
        .label = "ui-map-sampler",
    });
}

static void draw_options(void) {
    static const char* modes[NUM_MODES] = { "colors", "land use", "elevation" };
    int mode = (int)state.mode;
    igPushItemWidth(90.0f);
    igComboChar("##mode", &mode, modes, NUM_MODES);
    igPopItemWidth();
    state.mode = (map_mode_t)mode;
    igSameLine();
    if (igButton("show")) {
        igOpenPopup("show", 0);
    }
    if (igBeginPopup("show", 0)) {
        igCheckbox("streams", &state.streams);
        igCheckbox("paths", &state.paths);
        igCheckbox("buildings", &state.buildings);
        igSetItemTooltip("only when zoomed in");
        igCheckbox("names", &state.names);
        igEndPopup();
    }
    igSameLine();
    if (igButton("whole map")) {
        state.zoom = 0.0f;
        state.center = vec2(0, 0);
        state.follow = false;
    }
    igSameLine();
    igCheckbox("follow", &state.follow);
}

static void handle_mouse(void) {
    const ImGuiIO* io = igGetIO();
    if (igIsItemActive() && igIsMouseDragging(ImGuiMouseButton_Left, 2.0f)) {
        state.center.x -= io->MouseDelta.x / state.zoom;
        state.center.y -= io->MouseDelta.y / state.zoom;
        state.follow = false;
    }
    if (igIsItemHovered(0) && io->MouseWheel != 0.0f) {
        // the point below the mouse stays where it is
        const vec2_t before = to_world(io->MousePos);
        state.zoom = vm_clamp(state.zoom * powf(1.2f, io->MouseWheel), 0.0f, MAX_ZOOM);
        const vec2_t after = to_world(io->MousePos);
        state.center = vm_add(state.center, vm_sub(before, after));
    }
}

bool ui_map_window(bool* open, const player_t* player, vec2_t* target) {
    bool res = false;
    igSetNextWindowPos((ImVec2){ 10.0f, sapp_heightf() - 364.0f }, ImGuiCond_FirstUseEver);
    igSetNextWindowSize((ImVec2){ 330.0f, 320.0f }, ImGuiCond_FirstUseEver);
    if (!igBegin("Map", open, ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse)) {
        igEnd();
        return false;
    }
    update_image();
    draw_options();
    ImVec2 size = igGetContentRegionAvail();
    size = (ImVec2){ fmaxf(size.x, 50.0f), fmaxf(size.y, 50.0f) };
    state.lo = igGetCursorScreenPos();
    state.hi = (ImVec2){ state.lo.x + size.x, state.lo.y + size.y };
    state.zoom = fmaxf(state.zoom, fminf(size.x, size.y) / WORLD_SIZE);
    igInvisibleButton("map", size, 0);
    handle_mouse();
    state.zoom = fmaxf(state.zoom, fminf(size.x, size.y) / WORLD_SIZE);
    if (state.follow) {
        state.center = vec2(player->pos.x, player->pos.z);
    }
    state.center.x = vm_clamp(state.center.x, -WORLD_HALF, WORLD_HALF);
    state.center.y = vm_clamp(state.center.y, -WORLD_HALF, WORLD_HALF);
    if (igIsItemHovered(0)) {
        const vec2_t pos = to_world(igGetIO()->MousePos);
        if (fabsf(pos.x) < WORLD_HALF && fabsf(pos.y) < WORLD_HALF) {
            igSetTooltip(
                "%s, %.0f m\nx=%.0f z=%.0f\ndouble-click: go there", ui_map_land_name(pos),
                (double)heightmap_altitude(heightmap_sample(pos.x, pos.y)), (double)pos.x, (double)pos.y
            );
            if (igIsMouseDoubleClicked(ImGuiMouseButton_Left)) {
                *target = pos;
                res = true;
            }
        }
    }
    state.list = igGetWindowDrawList();
    ImDrawList_PushClipRect(state.list, state.lo, state.hi, true);
    const ImTextureRef tex = { ._TexID = simgui_imtextureid_with_sampler(state.view, state.smp) };
    ImDrawList_AddImage(
        state.list, tex, to_screen(vec2(-WORLD_HALF, -WORLD_HALF)), to_screen(vec2(WORLD_HALF, WORLD_HALF))
    );
    if (state.streams) {
        draw_streams();
    }
    if (state.paths) {
        draw_paths();
    }
    if (state.buildings) {
        draw_buildings();
    }
    if (state.names) {
        draw_names();
    }
    draw_player(player);
    ImDrawList_PopClipRect(state.list);
    igEnd();
    return res;
}
