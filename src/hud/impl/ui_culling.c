// LLM maintained
#include "cimgui.h"
#include "sokol_app.h"
#include "hud/impl/ui_culling.h"
#include "render/culling.h"

#define MIN_RANGE (50.0f)           // from the center to the border, in meters
#define MAX_RANGE (31000.0f)        // the whole quadtree
#define MAX_LEVELS (16)
#define SMALLEST_CHUNK (5.0f)       // in meters
#define VIEW_LENGTH (100000.0f)

typedef enum { COLOR_RESULT, COLOR_LEVEL, NUM_COLORS } color_mode_t;

typedef struct { int num[CULLING_NUM_RESULTS]; } count_t;

static struct {
    color_mode_t color;
    bool show[CULLING_NUM_GROUPS];
    float range;
    count_t groups[CULLING_NUM_GROUPS];
    count_t levels[MAX_LEVELS];     // only the terrain
    vec2_t eye;
    ImDrawList* list;
    ImVec2 lo, hi;                  // area of the view on the screen
    float zoom;                     // pixels per meter
} state = { .show = { [CULLING_TERRAIN] = true }, .range = 1500.0f };

static const char* group_names[CULLING_NUM_GROUPS] = {
    [CULLING_TERRAIN] = "terrain",
    [CULLING_ROCKS] = "rocks",
    [CULLING_TREES] = "near trees",
    [CULLING_FOREST] = "far trees",
    [CULLING_PLANTS] = "grass and crops",
    [CULLING_BUILDINGS] = "buildings",
    [CULLING_HOUSES] = "near buildings",
    [CULLING_PROPS] = "props",
    [CULLING_DETAILS] = "details",
    [CULLING_WATER] = "water",
};

static const char* result_names[CULLING_NUM_RESULTS] = {
    [CULLING_DRAWN] = "drawn", [CULLING_OUTSIDE] = "outside", [CULLING_OBSCURED] = "obscured",
};

static const ImVec4 result_colors[CULLING_NUM_RESULTS] = {
    [CULLING_DRAWN] = { 0.40f, 0.85f, 0.40f, 1.0f },
    [CULLING_OUTSIDE] = { 0.55f, 0.58f, 0.65f, 1.0f },
    [CULLING_OBSCURED] = { 1.0f, 0.55f, 0.25f, 1.0f },
};

static int level_of(const culling_item_t* item) {
    return clampi((int)(log2f((item->hi.x - item->lo.x) / SMALLEST_CHUNK) + 0.5f), 0, MAX_LEVELS - 1);
}

//=== numbers ==================================================================
static void count_items(void) {
    for (int i = 0; i < CULLING_NUM_GROUPS; i++) {
        state.groups[i] = (count_t){ 0 };
    }
    for (int i = 0; i < MAX_LEVELS; i++) {
        state.levels[i] = (count_t){ 0 };
    }
    for (int i = 0; i < culling_num_items(); i++) {
        const culling_item_t* item = culling_item(i);
        state.groups[item->group].num[item->result]++;
        if (item->group == CULLING_TERRAIN) {
            state.levels[level_of(item)].num[item->result]++;
        }
    }
}

static void draw_counts(const count_t* count) {
    int total = 0;
    for (culling_result_t i = 0; i < CULLING_NUM_RESULTS; i++) {
        total += count->num[i];
        igTableNextColumn();
        if (count->num[i] > 0) {
            igTextColored(result_colors[i], "%d", count->num[i]);
        } else {
            igTextDisabled("-");
        }
    }
    igTableNextColumn();
    if (total > 0) {
        igText("%d %%", 100 * (total - count->num[CULLING_DRAWN]) / total);
    }
}

static bool begin_table(const char* name) {
    if (!igBeginTable(name, 2 + CULLING_NUM_RESULTS, ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingStretchProp)) {
        return false;
    }
    igTableSetupColumnEx(name, 0, 2.7f, 0);
    for (culling_result_t i = 0; i < CULLING_NUM_RESULTS; i++) {
        igTableSetupColumnEx(result_names[i], 0, 1.0f, 0);
    }
    igTableSetupColumnEx("skipped", 0, 1.0f, 0);
    igTableHeadersRow();
    return true;
}

static void draw_tables(void) {
    if (begin_table("show")) {
        for (culling_group_t i = 0; i < CULLING_NUM_GROUPS; i++) {
            igTableNextRow();
            igTableNextColumn();
            igCheckbox(group_names[i], &state.show[i]);
            draw_counts(&state.groups[i]);
        }
        igEndTable();
    }
    if (igCollapsingHeader("terrain chunks by size", 0) && begin_table("size")) {
        for (int i = 0; i < MAX_LEVELS; i++) {
            const count_t* c = &state.levels[i];
            if (c->num[CULLING_DRAWN] + c->num[CULLING_OUTSIDE] + c->num[CULLING_OBSCURED] == 0) {
                continue;
            }
            igTableNextRow();
            igTableNextColumn();
            igText("%g m", (double)(SMALLEST_CHUNK * (float)(1 << i)));
            draw_counts(c);
        }
        igEndTable();
    }
}

//=== view from above ==========================================================
static ImVec2 to_screen(vec2_t p) {
    return (ImVec2){
        0.5f * (state.lo.x + state.hi.x) + (p.x - state.eye.x) * state.zoom,
        0.5f * (state.lo.y + state.hi.y) + (p.y - state.eye.y) * state.zoom,
    };
}

static ImU32 item_color(const culling_item_t* item, float alpha) {
    ImVec4 c = result_colors[item->result];
    if (state.color == COLOR_LEVEL && item->group == CULLING_TERRAIN) {
        // what isn't drawn is darker
        const float value = item->result == CULLING_DRAWN ? 1.0f : 0.45f;
        igColorConvertHSVtoRGB(fmodf(0.29f * (float)level_of(item), 1.0f), 0.65f, value, &c.x, &c.y, &c.z);
    }
    c.w = alpha;
    return igColorConvertFloat4ToU32(c);
}

static void draw_items(bool terrain) {
    for (int i = 0; i < culling_num_items(); i++) {
        const culling_item_t* item = culling_item(i);
        if (!state.show[item->group] || (item->group == CULLING_TERRAIN) != terrain) {
            continue;
        }
        const ImVec2 a = to_screen(item->lo), b = to_screen(item->hi);
        if (b.x < state.lo.x || a.x > state.hi.x || b.y < state.lo.y || a.y > state.hi.y) {
            continue;
        }
        if (terrain) {
            ImDrawList_AddRectFilled(state.list, a, b, item_color(item, 0.45f));
            // without a gap, the smallest chunks would only consist of their borders
            if (b.x - a.x > 4.0f) {
                ImDrawList_AddRect(state.list, a, b, IM_COL32(0, 0, 0, 200));
            }
        } else if (b.x - a.x > 6.0f) {
            // the groups overlap
            ImDrawList_AddRect(state.list, a, b, item_color(item, 0.8f));
        } else {
            // at least two pixels, otherwise trees are invisible
            const ImVec2 c = { fmaxf(b.x, a.x + 2.0f), fmaxf(b.y, a.y + 2.0f) };
            ImDrawList_AddRectFilled(state.list, a, c, item_color(item, 0.8f));
        }
    }
}

static void draw_camera(const view_t* v) {
    const ImVec2 eye = to_screen(state.eye);
    for (int i = 0; i < 2; i++) {
        const vec3_t dir = mad3(v->fwd, v->right, i ? v->tan_x : -v->tan_x);
        const ImVec2 end = to_screen(mad2(state.eye, vec2(dir.x, dir.z), VIEW_LENGTH));
        ImDrawList_AddLine(state.list, eye, end, IM_COL32(255, 255, 255, 200));
    }
    ImDrawList_AddCircleFilled(state.list, eye, 4.0f, IM_COL32(255, 60, 40, 255), 0);
}

// the smallest thing at this place which is shown
static const culling_item_t* find_item(float x, float z) {
    const float border = 2.0f / state.zoom;
    const culling_item_t* res = NULL;
    float smallest = 1e18f;
    for (int i = 0; i < culling_num_items(); i++) {
        const culling_item_t* item = culling_item(i);
        const float area = (item->hi.x - item->lo.x) * (item->hi.y - item->lo.y);
        if (state.show[item->group] && area < smallest && x > item->lo.x - border && x < item->hi.x + border
            && z > item->lo.y - border && z < item->hi.y + border) {
            smallest = area;
            res = item;
        }
    }
    return res;
}

static void draw_tooltip(void) {
    const ImVec2 mouse = igGetIO()->MousePos;
    const float x = state.eye.x + (mouse.x - 0.5f * (state.lo.x + state.hi.x)) / state.zoom;
    const float z = state.eye.y + (mouse.y - 0.5f * (state.lo.y + state.hi.y)) / state.zoom;
    const culling_item_t* item = find_item(x, z);
    if (item) {
        igSetTooltip("x=%.0f z=%.0f\n%s, %.1f x %.1f m, %s", (double)x, (double)z, group_names[item->group],
                     (double)(item->hi.x - item->lo.x), (double)(item->hi.y - item->lo.y), result_names[item->result]);
    }
}

static void draw_options(void) {
    static const char* colors[NUM_COLORS] = { "result", "chunk size" };
    int color = (int)state.color;
    igSetNextItemWidth(100.0f);
    igComboChar("color", &color, colors, NUM_COLORS);
    state.color = (color_mode_t)color;
    igSameLine();
    igSetNextItemWidth(-50.0f);
    igSliderFloatEx("range", &state.range, MIN_RANGE, MAX_RANGE, "%.0f m",
                    ImGuiSliderFlags_Logarithmic | ImGuiSliderFlags_AlwaysClamp);
    igSetItemTooltip("the mouse wheel also changes it");
}

static void draw_view(void) {
    const view_t* v = render_view();
    ImVec2 size = igGetContentRegionAvail();
    size = (ImVec2){ fmaxf(size.x, 50.0f), fmaxf(size.y, 50.0f) };
    state.eye = vec2(v->eye.x, v->eye.z);
    state.lo = igGetCursorScreenPos();
    state.hi = (ImVec2){ state.lo.x + size.x, state.lo.y + size.y };
    igInvisibleButton("view", size, 0);
    const bool hovered = igIsItemHovered(0);
    if (hovered) {
        state.range = vm_clamp(state.range * powf(1.2f, -igGetIO()->MouseWheel), MIN_RANGE, MAX_RANGE);
    }
    state.zoom = 0.5f * fminf(size.x, size.y) / state.range;
    state.list = igGetWindowDrawList();
    ImDrawList_PushClipRect(state.list, state.lo, state.hi, true);
    ImDrawList_AddRectFilled(state.list, state.lo, state.hi, IM_COL32(20, 22, 26, 255));
    draw_items(true);
    draw_items(false);
    draw_camera(v);
    ImDrawList_PopClipRect(state.list);
    if (hovered) {
        draw_tooltip();
    }
}

//=== window ===================================================================
bool ui_culling_window(bool* open) {
    igSetNextWindowPos((ImVec2){ 10.0f, 40.0f }, ImGuiCond_FirstUseEver);
    igSetNextWindowSize((ImVec2){ 430.0f, fminf(sapp_heightf() - 60.0f, 680.0f) }, ImGuiCond_FirstUseEver);
    const bool visible = igBegin("Culling", open, ImGuiWindowFlags_NoScrollWithMouse);
    if (visible) {
        count_items();
        draw_tables();
        draw_options();
        draw_view();
    }
    igEnd();
    return visible && *open;
}
