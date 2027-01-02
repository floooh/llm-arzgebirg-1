// LLM maintained
#include <float.h>
#include <stdio.h>
#include "cimgui.h"
#include "sokol_app.h"
#include "sokol_gfx.h"
#include "sokol_log.h"
#include "sokol_imgui.h"
#include "sokol_gfx_imgui.h"
#include "sokol_app_imgui.h"
#include "hud/ui.h"
#include "hud/impl/ui_culling.h"
#include "hud/impl/ui_map.h"
#include "app/web.h"
#include "render/culling.h"
#include "render/render.h"
#include "sky/sky.h"
#include "sound/soundscape.h"
#include "terrain/terrain.h"
#include "vegetation/vegetation.h"
#include "world/heightmap.h"
#include "world/ground.h"
#include "world/settlement.h"

#define MAX_PARAMS (40)
#define SETTINGS_WIDTH (320.0f)

#if defined(__EMSCRIPTEN__)
#define ARG_FIRST "?"
#define ARG_NEXT "&"
#else
#define ARG_FIRST ""
#define ARG_NEXT " "
#endif

typedef enum { GROUP_TIME, GROUP_LIGHT, GROUP_IMAGE, GROUP_PLANTS, GROUP_SOUND, GROUP_PLAYER, NUM_GROUPS } group_t;

typedef struct {
    group_t group;
    const char* name;
    float* value;
    float lo, hi;
    const char* help;
    float initial;
} param_t;

static struct {
    param_t params[MAX_PARAMS];
    int num_params;
    bool hidden, locked;
    bool settings_open, map_open, culling_open;
    float top;
} state = { .settings_open = true, .map_open = true };

//=== parameters ===============================================================
static void add_param(param_t param) {
    if (state.num_params < MAX_PARAMS) {
        param.initial = *param.value;
        state.params[state.num_params++] = param;
    }
}

// The values which are set at this time are the ones for the reset button.
static void init_params(const ui_context_t* ctx) {
    settings_t* s = ctx->settings;
    render_params_t* r = render_params();
    sky_params_t* sky = sky_params();
    vegetation_params_t* v = vegetation_params();
    add_param((param_t){ GROUP_TIME, "hour", &s->hour, 0.0f, 23.99f, "time of day" });
    add_param((param_t){ GROUP_TIME, "day", &s->day, 0.0f, 29.0f, "after 28 August 1450, changes the moon" });
    add_param((param_t){ GROUP_TIME, "day length", &s->day_length, 0.0f, 120.0f,
                         "in minutes, 0: the time stands still" });
    add_param((param_t){ GROUP_TIME, "weather", &s->weather, 0.0f, 1.0f, "0: clear sky, 1: heavy clouds" });
    add_param((param_t){ GROUP_TIME, "fog", &s->fog, 0.0f, 1.0f, "0.5: valleys are full of it, 1: everywhere" });
    add_param((param_t){ GROUP_TIME, "change", &s->weather_change, 0.0f, 10.0f,
                         "how fast clouds and fog change, 0: not at all" });
    add_param((param_t){ GROUP_TIME, "wind", &r->wind, 0.0f, 4.0f, "factor" });
    add_param((param_t){ GROUP_TIME, "cloud speed", &sky->cloud_speed, 0.0f, 200.0f, "meters per second" });
    add_param((param_t){ GROUP_LIGHT, "sun", &sky->sun, 0.0f, 3.0f, "factor" });
    add_param((param_t){ GROUP_LIGHT, "moon", &sky->moon, 0.0f, 3.0f, "factor" });
    add_param((param_t){ GROUP_LIGHT, "stars", &sky->stars, 0.0f, 4.0f, "factor" });
    add_param((param_t){ GROUP_LIGHT, "Milky Way", &sky->milky_way, 0.0f, 4.0f, "factor" });
    add_param((param_t){ GROUP_LIGHT, "ambient", &r->ambient, 0.0f, 3.0f, "factor for the light in the shadow" });
    add_param((param_t){ GROUP_LIGHT, "haze", &r->haze, 0.0f, 5.0f, "factor" });
    add_param((param_t){ GROUP_LIGHT, "rays", &r->rays, 0.0f, 5.0f, "light between trees and clouds, factor" });
    add_param((param_t){ GROUP_LIGHT, "valley mist", &r->mist, 0.0f, 5.0f, "factor" });
    add_param((param_t){ GROUP_LIGHT, "shadow near", &r->shadow_radius[0], 8.0f, 30.0f, "size of the detailed area" });
    add_param((param_t){ GROUP_LIGHT, "shadow far", &r->shadow_radius[1], 60.0f, 400.0f, "less is sharper" });
    add_param((param_t){ GROUP_LIGHT, "shadow wide", &r->shadow_radius[2], 300.0f, 2000.0f, "far trees and houses" });
    add_param((param_t){ GROUP_IMAGE, "exposure", &r->exposure, 0.1f, 2.0f, "before the tone curve" });
    add_param((param_t){ GROUP_IMAGE, "white", &r->white, 0.7f, 1.6f, "more is brighter" });
    add_param((param_t){ GROUP_IMAGE, "contrast", &r->contrast, 0.0f, 1.0f, "strength of the S-curve" });
    add_param((param_t){ GROUP_IMAGE, "saturation", &r->saturation, 0.0f, 2.0f, 0 });
    add_param((param_t){ GROUP_IMAGE, "tint", &r->tint, 0.0f, 2.0f, "warm light and cool shadows" });
    add_param((param_t){ GROUP_IMAGE, "field of view", &s->fov, 20.0f, 110.0f, "vertical, in degrees" });
    add_param((param_t){ GROUP_IMAGE, "resolution", &r->scale, 0.25f, 1.0f, "factor" });
    add_param((param_t){ GROUP_PLANTS, "density", &v->density, 0.05f, 1.0f, "share of the distant trees" });
    add_param((param_t){ GROUP_PLANTS, "tree detail", &v->lod_dist, 5.0f, 60.0f, "distance in meters" });
    add_param((param_t){ GROUP_PLANTS, "tree meshes", &v->mesh_dist, 50.0f, VEGETATION_MAX_MESH_DIST,
                         "distance in meters, then trees are flat images" });
    add_param((param_t){ GROUP_PLANTS, "grass", &v->plant_range, 5.0f, VEGETATION_MAX_PLANT_RANGE,
                         "distance in meters" });
    add_param((param_t){ GROUP_PLANTS, "herbs", &v->herb_range, 5.0f, VEGETATION_MAX_HERB_RANGE,
                         "distance in meters, beside roads and water" });
    sound_params_t* sound = soundscape_params();
    add_param((param_t){ GROUP_SOUND, "volume", &sound->volume, 0.0f, 4.0f, "factor" });
    add_param((param_t){ GROUP_SOUND, "wind noise", &sound->layers[SOUND_WIND], 0.0f, 4.0f, "factor" });
    add_param((param_t){ GROUP_SOUND, "water", &sound->layers[SOUND_WATER], 0.0f, 4.0f, "factor" });
    add_param((param_t){ GROUP_SOUND, "insects", &sound->layers[SOUND_INSECTS], 0.0f, 4.0f, "factor" });
    add_param((param_t){ GROUP_SOUND, "birds", &sound->layers[SOUND_BIRDS], 0.0f, 4.0f, "factor" });
    add_param((param_t){ GROUP_SOUND, "bird calls", &sound->bird_calls, 0.0f, 2.0f, "how often they sing" });
    add_param((param_t){ GROUP_PLAYER, "speed", &ctx->player->speed, 0.1f, 5.0f, "factor" });
}

static void draw_params(group_t group) {
    for (int i = 0; i < state.num_params; i++) {
        const param_t* p = &state.params[i];
        if (p->group != group) {
            continue;
        }
        const bool changed = *p->value != p->initial;
        if (changed) {
            igPushStyleColorImVec4(ImGuiCol_Text, (ImVec4){ 1.0f, 0.82f, 0.40f, 1.0f });
        }
        igSliderFloatEx(p->name, p->value, p->lo, p->hi, "%.2f", ImGuiSliderFlags_AlwaysClamp);
        if (changed) {
            igPopStyleColor();
        }
        igSetItemTooltip("%s%sright click: reset to %.2f", p->help ? p->help : "", p->help ? "\n" : "",
                         (double)p->initial);
        if (igIsItemClickedEx(ImGuiMouseButton_Right)) {
            *p->value = p->initial;
        }
    }
}

static void copy_changes(void) {
    char text[2048] = "";
    int len = 0;
    for (int i = 0; i < state.num_params; i++) {
        const param_t* p = &state.params[i];
        if (*p->value != p->initial && len < (int)sizeof(text) - 64) {
            len += snprintf(text + len, 64, "%s = %.3f (was %.3f)\n", p->name, (double)*p->value, (double)p->initial);
        }
    }
    igSetClipboardText(text);
}

// see args.h
static void copy_args(const ui_context_t* ctx) {
    const player_t* p = ctx->player;
    char text[256];
    int len = snprintf(
        text, sizeof(text),
        ARG_FIRST "x=%.1f" ARG_NEXT "z=%.1f" ARG_NEXT "yaw=%.1f" ARG_NEXT "pitch=%.1f" ARG_NEXT "hour=%.2f" ARG_NEXT
        "day=%.0f" ARG_NEXT "weather=%.2f" ARG_NEXT "fog=%.2f",
        (double)p->pos.x, (double)p->pos.z, (double)vm_degrees(p->yaw), (double)vm_degrees(p->pitch),
        (double)ctx->settings->hour, (double)floorf(ctx->settings->day), (double)ctx->settings->weather,
        (double)ctx->settings->fog
    );
    if (p->fly) {
        const float height = p->pos.y - ground_height(p->pos.x, p->pos.z);
        snprintf(text + len, sizeof(text) - (size_t)len, ARG_NEXT "fly=%.1f", (double)fmaxf(height, 0.1f));
    }
    igSetClipboardText(text);
}

//=== windows ==================================================================
static void draw_player_info(const ui_context_t* ctx) {
    player_t* p = ctx->player;
    bool fly = p->fly;
    if (igCheckbox("fly", &fly)) {
        player_toggle_fly(p);
    }
    const vec2_t pos = vec2(p->pos.x, p->pos.z);
    const ground_info_t g = ground_info(pos.x, pos.y);
    const float slope = vm_degrees(acosf(vm_clamp(ground_normal(pos.x, pos.y, 1.0f).y, -1.0f, 1.0f)));
    const float altitude = heightmap_altitude(p->pos.y);
    igText("x=%.0f z=%.0f, %.0f m above the sea", (double)pos.x, (double)pos.y, (double)altitude);
    igText("ground: %s, slope: %.0f degrees", ui_map_land_name(pos), (double)slope);
    if (g.stream < GROUND_FAR) {
        igText("stream: %.1f m", (double)g.stream);
    }
}

static void draw_settings(const ui_context_t* ctx) {
    const float w = sapp_widthf(), h = sapp_heightf();
    // the web version has buttons in the upper right corner and links in the lower right corner
    const float y = state.top + fmaxf(10.0f, WEB_BUTTONS_HEIGHT - 8.0f);
    igSetNextWindowPos((ImVec2){ w - SETTINGS_WIDTH - 10.0f, y }, ImGuiCond_FirstUseEver);
    igSetNextWindowSize((ImVec2){ SETTINGS_WIDTH, h - y - 50.0f }, ImGuiCond_FirstUseEver);
    if (igBegin("Settings", &state.settings_open, 0)) {
        settings_t* s = ctx->settings;
        vegetation_params_t* v = vegetation_params();
        if (igButton("reset values")) {
            for (int i = 0; i < state.num_params; i++) {
                *state.params[i].value = state.params[i].initial;
            }
        }
        igSameLine();
        if (igButton("copy changes")) {
            copy_changes();
        }
        igSetItemTooltip("copies all changed values as text");
        igSameLine();
        if (igButton("copy view")) {
            copy_args(ctx);
        }
        igSetItemTooltip("copies the args for starting with this view");
        igPushItemWidth(-100.0f);
        if (igCollapsingHeader("show", ImGuiTreeNodeFlags_DefaultOpen)) {
            // a header has no ID scope of its own, and some labels are the same as the ones of the parameters
            igPushID("show");
            igCheckbox("terrain", &s->show.terrain);
            igCheckbox("buildings", &s->show.buildings);
            igCheckbox("trees", &v->trees);
            igCheckbox("grass and crops", &v->plants);
            igCheckbox("water", &s->show.water);
            igCheckbox("close shadows", &s->show.shadows);
            igCheckbox("debug view (V)", &render_params()->debug_view);
            igSetItemTooltip("only the geometry. Orange: blocks, blue: meshes, green: tiles");
            igPopID();
        }
        if (igCollapsingHeader("time and weather", ImGuiTreeNodeFlags_DefaultOpen)) {
            draw_params(GROUP_TIME);
        }
        if (igCollapsingHeader("light", ImGuiTreeNodeFlags_DefaultOpen)) {
            draw_params(GROUP_LIGHT);
        }
        if (igCollapsingHeader("image", ImGuiTreeNodeFlags_DefaultOpen)) {
            draw_params(GROUP_IMAGE);
        }
        if (igCollapsingHeader("plants", ImGuiTreeNodeFlags_DefaultOpen)) {
            static const char* names[RENDER_NUM_QUALITIES] = {
                [RENDER_QUALITY_LOW] = "low", [RENDER_QUALITY_MEDIUM] = "medium", [RENDER_QUALITY_HIGH] = "high",
            };
            for (render_quality_t i = 0; i < RENDER_NUM_QUALITIES; i++) {
                if (igButton(names[i])) {
                    render_set_quality(i);
                    sky_set_quality(i);
                    vegetation_set_quality(i);
                    terrain_set_quality(i);
                }
                igSameLine();
            }
            igTextUnformatted("quality");
            draw_params(GROUP_PLANTS);
        }
        if (igCollapsingHeader("sound", 0)) {
            draw_params(GROUP_SOUND);
        }
        if (igCollapsingHeader("player", 0)) {
            draw_params(GROUP_PLAYER);
            draw_player_info(ctx);
        }
        igPopItemWidth();
    }
    igEnd();
}

static int draw_places_menu(const char* name, place_type_t first, place_type_t last) {
    int res = -1;
    if (igBeginMenu(name)) {
        for (int i = 0; i < settlement_num_places(); i++) {
            const place_t* place = settlement_place(i);
            if (place->type >= first && place->type <= last && igMenuItem(place->name)) {
                res = i;
            }
        }
        igEndMenu();
    }
    return res;
}

static int draw_menu(const ui_context_t* ctx) {
    int place = -1;
    if (!igBeginMainMenuBar()) {
        return place;
    }
    if (igBeginMenu("Miriquidi")) {
        igMenuItemBoolPtr("settings", 0, &state.settings_open, true);
        igMenuItemBoolPtr("map", "M", &state.map_open, true);
        igMenuItemBoolPtr("culling", "K", &state.culling_open, true);
        igSeparator();
        igMenuItemBoolPtr("text", "H", &ctx->settings->text, true);
        igMenuItemBoolPtr("numbers", "I", &ctx->settings->stats, true);
        igSeparator();
        igMenuItemBoolPtr("hide the UI", "U", &state.hidden, true);
        igEndMenu();
    }
    if (igBeginMenu("Teleport")) {
        const int res[3] = {
            draw_places_menu("towns and villages", PLACE_TOWN, PLACE_VILLAGE),
            draw_places_menu("mountains", PLACE_MOUNTAIN, PLACE_MOUNTAIN),
            draw_places_menu("other places", PLACE_MONASTERY, PLACE_MINE),
        };
        for (int i = 0; i < 3; i++) {
            place = res[i] >= 0 ? res[i] : place;
        }
        igEndMenu();
    }
    if (igBeginMenu("Sokol")) {
        sgimgui_draw_menu("gfx");
        sappimgui_draw_menu("app");
        igEndMenu();
    }
    igTextDisabled(
        "  %.1f ms  chunks: %d  trees: %d   %s", sapp_frame_duration() * 1000.0, terrain_num_drawn(),
        vegetation_num_trees(), sapp_mouse_locked() ? "Esc: free the mouse" : "click: look around"
    );
    igEndMainMenuBar();
    return place;
}

//=== interface ================================================================
void ui_init(void) {
    sgimgui_setup(&(sgimgui_desc_t){ 0 });
    simgui_setup(&(simgui_desc_t){ .max_vertices = 128 * 1024, .logger.func = slog_func });
    sappimgui_setup();
    ui_map_init();
}

bool ui_event(const sapp_event* ev) {
    sappimgui_track_event(ev);
    const ImGuiIO* io = igGetIO();
    if (ev->type == SAPP_EVENTTYPE_KEY_DOWN && !ev->key_repeat && !io->WantTextInput) {
        switch (ev->key_code) {
            case SAPP_KEYCODE_U: state.hidden = !state.hidden; return true;
            case SAPP_KEYCODE_M: state.map_open = !state.map_open; return true;
            case SAPP_KEYCODE_K: state.culling_open = !state.culling_open; return true;
            default: break;
        }
    }
    const bool locked = sapp_mouse_locked() || state.hidden;
    if (locked && !state.locked) {
        // the UI doesn't get the event when the button is released
        for (int i = 0; i < SAPP_MAX_MOUSEBUTTONS; i++) {
            simgui_add_mouse_button_event(i, false);
        }
        simgui_add_mouse_pos_event(-FLT_MAX, -FLT_MAX);
    }
    state.locked = locked;
    if (locked) {
        return false;
    }
    simgui_handle_event(ev);
    switch (ev->type) {
        case SAPP_EVENTTYPE_KEY_DOWN:
        case SAPP_EVENTTYPE_CHAR:
            // walking is still possible while a window has the focus
            return io->WantTextInput;
        case SAPP_EVENTTYPE_MOUSE_DOWN:
        case SAPP_EVENTTYPE_MOUSE_MOVE:
        case SAPP_EVENTTYPE_MOUSE_SCROLL:
        case SAPP_EVENTTYPE_TOUCHES_BEGAN:
            return io->WantCaptureMouse;
        default:
            // when a key or button is released, the other side must know this too
            return false;
    }
}

ui_request_t ui_update(const ui_context_t* ctx) {
    ui_request_t res = { .place = -1 };
    if (state.num_params == 0) {
        init_params(ctx);
    }
    sappimgui_track_frame();
    simgui_new_frame(&(simgui_frame_desc_t){
        .width = sapp_width(),
        .height = sapp_height(),
        .delta_time = sapp_frame_duration(),
        .dpi_scale = sapp_dpi_scale(),
    });
    state.top = 0.0f;
    bool record = false;
    if (!state.hidden) {
        state.top = igGetFrameHeight() * sapp_dpi_scale();
        res.place = draw_menu(ctx);
        if (state.settings_open) {
            draw_settings(ctx);
        }
        if (state.map_open) {
            res.teleport = ui_map_window(&state.map_open, ctx->player, &res.pos);
        }
        if (state.culling_open) {
            record = ui_culling_window(&state.culling_open);
        }
        sgimgui_draw();
        sappimgui_draw();
    }
    // after the window, because it shows the last frame
    culling_begin_frame(record);
    simgui_flush();
    return res;
}

void ui_draw(void) {
    simgui_draw();
}

float ui_top(void) {
    return state.top;
}

void ui_shutdown(void) {
    sappimgui_shutdown();
    simgui_shutdown();
    sgimgui_shutdown();
}
