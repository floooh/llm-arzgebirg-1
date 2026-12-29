// LLM maintained
//------------------------------------------------------------------------------
//  The Ore Mountains around Schwarzenberg in the 15th century. The terrain is
//  based on real elevation data, everything else is procedural.
//  The command line args are described in args.h.
//------------------------------------------------------------------------------
#include <string.h>
#if defined(__EMSCRIPTEN__)
#include <emscripten/emscripten.h>
#endif
#include "sokol_app.h"
#include "sokol_gfx.h"
#include "sokol_log.h"
#include "sokol_glue.h"
#include "sokol_debugtext.h"
#include "sokol_time.h"
#include "app/args.h"
#include "app/attract.h"
#include "app/input.h"
#include "app/lang.h"
#include "app/loading.h"
#include "app/logo.h"
#include "app/map.h"
#include "app/night.h"
#include "app/places.h"
#include "app/player.h"
#include "app/screenshot.h"
#include "app/settings.h"
#include "app/ui.h"
#include "buildings/buildings.h"
#include "buildings/props.h"
#include "buildings/collision.h"
#include "render/render.h"
#include "terrain/rocks.h"
#include "terrain/terrain.h"
#include "vegetation/vegetation.h"
#include "water/water.h"
#include "world/ground.h"
#include "world/heightmap.h"
#include "world/landcover.h"
#include "world/settlement.h"

#define MONTH (30.0f)               // days
#define TEXT_SCALE (2.0f)           // a whole number, otherwise the letters are uneven
#define CHUNKS_PER_FRAME (3)
#define MARGIN (12.0f)               // around the map
#define IDLE_TIME (30.0f)            // until the camera moves start
#define FOREST_ADAPTATION (1.25f)    // how much brighter a dark forest looks after a while

// today the garage of the fire department in Bermsgrün
static const utm_t start_pos = { 341930, 5598660 };
// outside of the map, 12 km away, and hidden behind a forest
static const utm_t fichtelberg = { 354695, 5588287 };

static struct {
    args_t args;
    bool loaded;
    bool was_locked;            // the mouse, before the map was opened
    bool touched;               // this is a touch screen
    player_t player;
    settings_t settings;
    attract_view_t view;        // of the player, or of the camera moves
    float sun_hour;             // when the sun map was updated
    float time, fade;
    float adaptation;
    int next_place;
    int frame, missing;
    bool was_missing;               // in the last frame
} state;

static void init(void) {
    sg_setup(&(sg_desc){
        .environment = sglue_environment(),
        // The caches fill up over time: terrain 1024, forest 1024, plants 256, water 512, all buildings from far away
        // about 1000, and then trees, rocks, props and the buildings nearby.
        .buffer_pool_size = 8192,
        .view_pool_size = 256,
        .uniform_buffer_size = 16 * 1024 * 1024,
        // Only about 40 bind groups are used, but two of them in the same slot replace each other in every frame. With
        // the default of 1024 slots this happens too often.
        .wgpu.bindgroups_cache_size = 4096,
        .logger.func = slog_func,
    });
    stm_setup();
    sdtx_setup(&(sdtx_desc_t){ .fonts[0] = sdtx_font_oric(), .logger.func = slog_func });
    ui_init();
    logo_init();
    if (state.args.quality.is_set) {
        render_set_quality((int)state.args.quality.value);
        vegetation_set_quality((int)state.args.quality.value);
    }
    if (state.args.scale.is_set) {
        render_params()->scale = vm_clamp(state.args.scale.value, 0.25f, 1.0f);
    }
    render_init();
    state.settings = (settings_t){
        .day = state.args.day.value,
        .hour = state.args.hour.is_set ? state.args.hour.value : 9.5f,
        .weather = state.args.weather.is_set ? sat(state.args.weather.value) : 0.5f,
        .fov = 62.0f,
        .text = true,
        .stats = state.args.stats,
        .show = { .terrain = true, .buildings = true, .water = true, .shadows = true },
    };
    state.sun_hour = -100.0f;
    state.player.speed = 1.0f;
}

//=== places ===================================================================
// on the next street
static vec2_t arrival_point(int index) {
    const place_t* place = settlement_place(index);
    vec2_t best = place->pos;
    float best_dist = 1e6f;
    for (int i = 0; i < 400; i++) {
        const float a = (float)i * 2.4f, r = 2.5f * sqrtf((float)i);
        const vec2_t p = vec2(place->pos.x + r * cosf(a), place->pos.y + r * sinf(a));
        const ground_info_t g = ground_info(p.x, p.y);
        const float d = r + 60.0f * fmaxf(g.road + 1.0f, 0.0f) + (g.stream < 1.0f ? 500.0f : 0.0f);
        if (d < best_dist) {
            best_dist = d;
            best = p;
        }
    }
    return best;
}

static bool is_in_forest(vec2_t pos) {
    float sum = 0.0f;
    const int num = 64;
    for (int i = 0; i < num; i++) {
        const float a = (float)i * 2.4f, r = 7.5f * sqrtf((float)i);
        sum += landcover_forest(pos.x + r * cosf(a), pos.y + r * sinf(a));
    }
    return sum > 0.5f * (float)num;
}

static void go_to_place(int index) {
    const vec2_t pos = arrival_point(index);
    player_place(&state.player, pos.x, pos.y, 0.0f);
    map_follow();
    state.fade = 1.0f;
}

static void teleport(vec2_t pos) {
    player_t* p = &state.player;
    const float height = p->fly ? fmaxf(p->pos.y - ground_height(p->pos.x, p->pos.z), 1.0f) : 0.0f;
    player_place(p, pos.x, pos.y, height);
    state.fade = 1.0f;
}

// The player continues on the ground where the camera is now, with the same light.
static void start_here(const attract_view_t* view) {
    player_t* p = &state.player;
    p->fly = false;
    player_place(p, view->eye.x, view->eye.z, 0.0f);
    p->yaw = wrap_angle(view->yaw);
    // from the air, the camera looks down
    p->pitch = fmaxf(view->pitch, 0.0f);
    state.settings.day = view->day;
    state.settings.hour = view->hour;
    state.settings.weather = view->weather;
}

static void go_to_next_place(void) {
    // there's nothing to see in the forest, for instance on most mountains
    const int num = settlement_num_places();
    for (int i = 0; i < num; i++) {
        state.next_place = (state.next_place + 1) % num;
        if (!is_in_forest(arrival_point(state.next_place))) {
            break;
        }
    }
    go_to_place(state.next_place);
}

static float yaw_towards(vec2_t target) {
    return atan2f(target.x - state.player.pos.x, state.player.pos.z - target.y);
}

static void init_player(void) {
    const args_t* args = &state.args;
    state.player.yaw = vm_radians(args->yaw.value);
    state.player.pitch = vm_radians(args->pitch.value);
    state.player.fly = args->fly.is_set;
    // -1 is the normal start, the next place is Schwarzenberg then
    const int start = places_find(args->place);
    const bool has_pos = args->x.is_set && args->z.is_set;
    state.next_place = start;
    if (has_pos) {
        player_place(&state.player, args->x.value, args->z.value, 0.0f);
    } else if (start >= 0) {
        go_to_place(start);
    } else {
        const vec2_t pos = world_from_utm_m(start_pos);
        player_place(&state.player, pos.x, pos.y, 0.0f);
    }
    state.fade = 1.0f;
    if (!args->yaw.is_set) {
        if (start == 0) {
            // along the street in Schwarzenberg
            state.player.yaw = vm_radians(95.0f);
        } else {
            const bool is_default = start < 0 && !has_pos;
            state.player.yaw = yaw_towards(is_default ? world_from_utm_m(fichtelberg) : settlement_place(0)->pos);
        }
    }
    if (args->fly.is_set) {
        player_place(&state.player, state.player.pos.x, state.player.pos.z, args->fly.value);
    }
}

static void init_attract(void) {
    const args_t* args = &state.args;
    // a link to a view should show that view
    const bool is_default = !args->place[0] && !args->x.is_set && !args->z.is_set && !args->yaw.is_set
        && !args->pitch.is_set && !args->fly.is_set && !args->hour.is_set && !args->day.is_set
        && !args->weather.is_set;
    if (args->attract.is_set) {
        if (args->attract.value >= 1.0f) {
            attract_init(IDLE_TIME);
            attract_start(args->attract.value);
        }
    } else if (!UI_ENABLED && !args->walk && !args->shot[0]) {
        attract_init(IDLE_TIME);
        if (is_default) {
            attract_begin(false);
        }
    }
}

//=== loading ==================================================================
static void init_scene(void) {
    terrain_init();
    water_init();
    collision_init();
    map_init();
    night_init();
    lang_set(0 == strcmp(state.args.lang, "de") ? LANG_DE : LANG_EN);
    init_player();
    init_attract();
    if (state.args.map.is_set) {
        map_open(true);
        map_set_zoom(state.args.map.value);
    }
}

//=== frame ====================================================================
// the font has no space between the lines
static void next_line(float space) {
    sdtx_crlf();
    sdtx_move_y(space);
}

static void text_color(bool shadow, uint8_t r, uint8_t g, uint8_t b) {
    if (shadow) {
        sdtx_color4b(0, 0, 0, 150);
    } else {
        sdtx_color3b(r, g, b);
    }
}

static void draw_text(bool shadow, float top) {
    const player_t* p = &state.player;
    const settings_t* s = &state.settings;
    const attract_view_t* v = &state.view;
    const bool map = map_is_open(), hint = s->text && !map && !attract_active();
    // the shadow is one pixel of the font to the right and below
    const float offset = shadow ? 0.125f : 0.0f;
    sdtx_origin(1.5f + offset, top + (map ? PLACES_HEIGHT + 1.0f : 1.5f) + offset);
    sdtx_home();
    if (map) {
        static const char* dirs[NUM_LANGS][8] = {
            { "N", "NE", "E", "SE", "S", "SW", "W", "NW" },
            { "N", "NO", "O", "SO", "S", "SW", "W", "NW" },
        };
        // there's space for 27 characters
        static const char* keys[][NUM_LANGS] = {
            { "Tab   close the map",        "Tab   Karte schließen" },
            { "WASD  walk (Shift: run)",    "WASD  gehen, Shift: rennen" },
            { "Space jump",                 "Leer  springen" },
            { "F     fly (E/Q: up, down)",  "F     fliegen (E/Q: Höhe)" },
            { "N     next place",           "N     nächster Ort" },
            { "T/G   time of day",          "T/G   Tageszeit" },
            { "C     attract mode",         "C     Rundflug" },
            { "H     text on/off",          "H     Text an/aus" },
            { "",                           "" },
            { "Map: drag, mouse wheel,",    "Karte: ziehen, Mausrad," },
            { "double click: go there",     "Doppelklick: dorthin" },
        };
        const int dir = (int)floorf(p->yaw / (0.25f * VECMATH_PI) + 8.5f) & 7;
        const place_t* place = places_nearest(vec2(p->pos.x, p->pos.z));
        text_color(shadow, 255, 236, 190);
        sdtx_puts(place ? places_ascii_name(place->name) : "Miriquidi");
        next_line(0.5f);
        text_color(shadow, 235, 235, 225);
        const int altitude = (int)heightmap_altitude(p->pos.y);
        sdtx_printf(
            "%02d:%02d  %s  %d m", (int)s->hour, (int)(s->hour * 60.0f) % 60, dirs[lang_get()][dir], altitude
        );
        next_line(1.0f);
        for (int i = 0; i < COUNTOF(keys) && !state.touched; i++) {
            sdtx_puts(places_ascii_name(keys[i][lang_get()]));
            next_line(0.4f);
        }
        if (state.touched) {
            sdtx_puts(tr("Tap here to close it", "Zum Schliessen hier tippen"));
        }
        next_line(0.5f);
    }
    if (hint) {
        text_color(shadow, 235, 235, 225);
        sdtx_puts(state.touched ? tr("Tap here for the map", "Hier tippen: Karte") :
                                  tr("Tab   map and help", "Tab   Karte und Hilfe"));
        next_line(1.0f);
    }
    if (s->stats) {
        text_color(shadow, 255, 255, 255);
        sdtx_printf(
            "%.1f ms  chunks: %d  trees: %d  missing: %d", sapp_frame_duration() * 1000.0, terrain_num_drawn(),
            vegetation_num_trees(), state.missing
        );
        next_line(0.4f);
        sdtx_printf(
            "x: %.1f y: %.1f z: %.1f yaw: %.0f pitch: %.0f", v->eye.x, v->eye.y, v->eye.z, vm_degrees(v->yaw),
            vm_degrees(v->pitch)
        );
    }
}

// in the middle of the screen, 'y' is in characters
static void draw_centered(const char* text, float y, float width, uint8_t r, uint8_t g, uint8_t b, float alpha) {
    // whole pixels, otherwise the letters are blurred
    const float x = roundf(0.5f * (width - 8.0f * (float)strlen(text))) / 8.0f;
    const uint8_t a = (uint8_t)(255.0f * alpha);
    sdtx_origin(0.0f, 0.0f);
    sdtx_pos(x + 0.125f, y + 0.125f);
    sdtx_color4b(0, 0, 0, a);
    sdtx_puts(text);
    sdtx_pos(x, y);
    sdtx_color4b(r, g, b, a);
    sdtx_puts(text);
}

static void draw_attract_text(float width, float height, float top) {
    float bottom = 4.0f;
    if (width < 50.0f * 8.0f) {
        // smaller letters on a phone, and above the logo and the links
        bottom = 11.5f;
        width *= TEXT_SCALE;
        height *= TEXT_SCALE;
        top *= TEXT_SCALE;
        sdtx_canvas(width, height);
    }
    bottom = floorf(height) / 8.0f - bottom;
    const char* hint = tr("Click or tap to walk here", "Klicken oder tippen: hier losgehen");
    draw_centered(hint, bottom, width, 235, 235, 225, 1.0f);
    attract_view_t view;
    if (attract_middle(&view)) {
        const places_text_t text = places_describe(view.eye, view.yaw, view.name);
        const float alpha = 1.0f - attract_fade(), y = top + (state.settings.stats ? 5.0f : 1.5f);
        draw_centered(text.where, y, width, 255, 236, 190, alpha);
        draw_centered(text.looking, y + 1.5f, width, 235, 235, 225, alpha);
    }
}

static void draw_hud(void) {
    const float scale = TEXT_SCALE * sapp_dpi_scale();
    const player_t* p = &state.player;
    const float width = sapp_widthf() / scale, height = sapp_heightf() / scale;
    // in units of characters, below the menu
    const float top = ui_top() / (8.0f * scale);
    if (map_is_open()) {
        places_draw(&(places_view_t){
            .pos = vec2(p->pos.x, p->pos.z), .yaw = p->yaw, .pitch = p->pitch,
            .fov = vm_radians(state.settings.fov), .width = width, .height = height, .top = top,
            .right = WEB_BUTTON_SIZE / (8.0f * TEXT_SCALE),
        });
    }
    sdtx_canvas(width, height);
    draw_text(true, top);
    draw_text(false, top);
    if (state.settings.text && attract_active()) {
        draw_attract_text(width, height, top);
    }
    sdtx_draw();
}

static void toggle_map(void) {
    const bool open = !map_is_open();
    if (open) {
        state.was_locked = sapp_mouse_locked();
        sapp_lock_mouse(false);
    } else if (state.was_locked) {
        sapp_lock_mouse(true);
    }
    map_open(open);
}

// Right of the text and below the names. On a small screen, it covers one of them.
static void update_map(float dt) {
    const float scale = sapp_dpi_scale(), margin = MARGIN * scale, w = sapp_widthf(), h = sapp_heightf();
    const float line = 8.0f * TEXT_SCALE * scale;
    map_view_t view = {
        .lo = { 28.5f * line, ui_top() + (PLACES_HEIGHT + 0.25f) * line },
        // above the links of the web page
        .hi = { w - margin, h - (IS_WEB ? 50.0f * scale : margin) },
        .scale = scale,
        .pos = { state.player.pos.x, state.player.pos.z },
        .yaw = state.player.yaw,
        .half_fov = atanf(render_view()->tan_x),
    };
    if (h < 520.0f * scale) {
        view.lo = vec2(0.42f * w, fmaxf(margin, WEB_BUTTON_SIZE * scale));
    } else if (view.hi.x - view.lo.x < 380.0f * scale) {
        view.lo = vec2(margin, view.lo.y + 6.0f * line);
        view.hi.y = h - (IS_WEB ? 100.0f : 46.0f) * scale;
    }
    view.lo.x = fmaxf(view.lo.x, view.hi.x - 1.4f * (view.hi.y - view.lo.y));
    map_update(&view, dt);
    vec2_t target;
    if (map_target(&target)) {
        teleport(target);
    }
}

// the space around the eye without anything solid, see render_frame_t
static float clearance(vec3_t eye) {
    // on a slope, the ground is closer than the height
    const float height = (eye.y - ground_height(eye.x, eye.z)) * ground_normal(eye.x, eye.z, 1.0f).y;
    const float dist = fminf(height, collision_distance(eye));
    return fmaxf(fminf(dist, vegetation_distance(eye, COLLISION_MAX_DISTANCE)), 0.0f);
}

static void draw(float dt) {
    const settings_t* s = &state.settings;
    const attract_view_t* v = &state.view;
    const float fade = fmaxf(state.fade, attract_fade());
    render_begin_frame(&(render_frame_t){
        .eye = v->eye,
        .yaw = v->yaw,
        .pitch = v->pitch,
        .fov = vm_radians(s->fov),
        .clearance = clearance(v->eye),
        .ground = heightmap_sample(v->eye.x, v->eye.z),
        .day = (int)v->day,
        .hour = v->hour,
        .weather = v->weather,
        .time = state.time,
        .fade = state.args.shot[0] ? 0.0f : fade,
        .adaptation = state.adaptation,
    });
    // the day changes the position of the moon
    const float sun_hour = 24.0f * v->day + v->hour;
    if (fabsf(state.sun_hour - sun_hour) > 0.01f) {
        state.sun_hour = sun_hour;
        sunmap_update(render_sun_dir());
    }
    // everything is created at once when the screen is black
    const bool all = fade > 0.9f;
    state.missing = terrain_update(v->eye, all ? 1000 : CHUNKS_PER_FRAME);
    state.missing += water_update(v->eye, all ? 1000 : 2);
    state.missing += vegetation_update(v->eye, all);
    state.missing += buildings_update(v->eye, all ? 1000 : 1);
    state.missing += props_update(v->eye, all ? 1000 : 1);
    state.missing += rocks_update(v->eye, all ? 1000 : 1);
    for (int i = 0; i < SHADOW_NUM; i++) {
        if (!render_begin_shadow_pass(i)) {
            continue;
        }
        if (s->show.shadows) {
            vegetation_draw(RENDER_SHADOW, i);
            rocks_draw(RENDER_SHADOW);
        }
        if (s->show.shadows && s->show.buildings) {
            buildings_draw(RENDER_SHADOW);
            // smaller than a pixel in the wide shadow map
            if (i != SHADOW_WIDE) {
                props_draw(RENDER_SHADOW);
            }
        }
        render_end_shadow_pass();
    }
    if (render_begin_ground_pass()) {
        vegetation_draw(RENDER_GROUND, 0);
        render_end_ground_pass();
    }
    // a chunk of the terrain may have been missing in the last picture
    const bool changed = all || state.missing > 0 || state.was_missing;
    state.was_missing = state.missing > 0;
    if (render_begin_soil_pass(changed)) {
        terrain_draw_soil(vegetation_params()->plant_range);
        render_end_soil_pass();
    }
    render_begin_scene_pass();
    if (s->show.buildings) {
        buildings_draw(RENDER_SCENE);
        props_draw(RENDER_SCENE);
    }
    if (s->show.terrain) {
        rocks_draw(RENDER_SCENE);
        terrain_draw(vegetation_params()->plant_range);
    }
    vegetation_draw(RENDER_SCENE, 0);
    render_sky();
    if (s->show.water) {
        water_draw();
    }
    night_draw(state.time);
    const int shot_frame = state.args.frames.is_set ? (int)state.args.frames.value : 30;
    const bool shot = state.args.shot[0] && state.frame == shot_frame;
    render_begin_display_pass(shot ? screenshot_pass() : 0);
    if (!state.args.no_hud) {
        draw_hud();
        map_draw();
        logo_draw(sapp_height(), sapp_dpi_scale());
        ui_draw();
    }
    sg_end_pass();
    sg_commit();
    if (shot) {
        screenshot_write(state.args.shot);
        sapp_request_quit();
    }
    state.fade = fmaxf(0.0f, state.fade - 1.5f * dt);
    state.frame++;
}

static void update_ui(void) {
    const ui_request_t request = ui_update(&(ui_context_t){
        .settings = &state.settings, .player = &state.player,
    });
    if (request.place >= 0 || request.teleport) {
        attract_input();
    }
    if (request.place >= 0) {
        state.next_place = request.place;
        go_to_place(request.place);
    } else if (request.teleport) {
        teleport(request.pos);
        map_follow();
    }
}

static void update_player(float dt) {
    input_state_t in = input_state();
    if (state.args.walk) {
        in.move.y = 1.0f;
        in.run = true;
    }
    // keys and fingers which don't move create no events, and somebody could look at the map
    if (vm_dot(in.move, in.move) > 0.0f || in.up != 0.0f || map_is_open()) {
        attract_input();
    }
    // small steps, so that the player doesn't get into a wall
    const int num = (int)(dt / 0.02f) + 1;
    for (int i = 0; i < num; i++) {
        player_update(&state.player, &in, dt / (float)num);
        in.look = vec2(0, 0);
    }
}

// The moon changes from night to night. After one month it starts again, so that it's always late summer.
static void pass_time(float hours) {
    settings_t* s = &state.settings;
    const float hour = s->hour + hours, days = floorf(hour / 24.0f);
    s->hour = hour - 24.0f * days;
    s->day = vm_fmod(s->day + days + MONTH, MONTH);
}

static void update_view(float dt) {
    attract_update(dt, state.missing);
    if (!attract_view(&state.view)) {
        state.view = (attract_view_t){
            .eye = player_eye(&state.player),
            .yaw = state.player.yaw,
            .pitch = state.player.pitch,
            .day = state.settings.day,
            .hour = state.settings.hour,
            .weather = state.settings.weather,
        };
    }
}

// The eye needs a moment to see something in a dark forest.
static void update_adaptation(float dt) {
    const vec3_t eye = state.view.eye;
    float forest = 0.0f;
    for (int i = 0; i < 9; i++) {
        const float r = 11.0f;
        forest += landcover_forest(eye.x + r * (float)(i % 3 - 1), eye.z + r * (float)(i / 3 - 1)) / 9.0f;
    }
    // not above the trees
    forest *= smooth(16.0f, 7.0f, eye.y - ground_height(eye.x, eye.z));
    const float to = mix(1.0f, FOREST_ADAPTATION, smooth(0.45f, 0.95f, forest));
    const bool now = state.adaptation == 0.0f || fmaxf(state.fade, attract_fade()) > 0.9f;
    state.adaptation = now ? to : mix(state.adaptation, to, 1.0f - expf(-1.6f * dt));
}

static void frame(void) {
    const float dt = fminf((float)sapp_frame_duration(), 0.1f);
    if (!state.loaded) {
        if (!loading_update()) {
            init_scene();
            state.loaded = true;
        }
        // the mouse must not turn the first view
        input_state();
        loading_draw(TEXT_SCALE);
        return;
    }
    state.time += dt;
    update_ui();
    // the time stands still for the player during the camera moves
    if (attract_active()) {
        // the player must not turn afterwards
        input_state();
    } else {
        pass_time(state.settings.day_speed * dt / 60.0f);
        update_player(dt);
    }
    update_view(dt);
    night_update(&(night_input_t){
        .eye = state.view.eye, .yaw = state.view.yaw, .hour = state.view.hour,
        .is_walking = !state.player.fly && !attract_active(),
    }, dt);
    update_adaptation(dt);
    update_map(dt);
    draw(dt);
}

// the text in the upper left corner is a button for fingers
static bool is_on_text(const sapp_event* ev) {
    const float line = 8.0f * TEXT_SCALE * sapp_dpi_scale();
    const float height = (map_is_open() ? PLACES_HEIGHT + 6.0f : 4.0f) * line;
    return ev->touches[0].pos_x < 28.0f * line && ev->touches[0].pos_y - ui_top() < height;
}

// returns true if nobody else needs the event
static bool handle_map(const sapp_event* ev) {
    if (map_event(ev)) {
        return true;
    }
    if (ev->type == SAPP_EVENTTYPE_TOUCHES_BEGAN) {
        state.touched = true;
        if (ev->num_touches == 1 && is_on_text(ev)) {
            toggle_map();
            return true;
        }
    }
    if (map_is_open() && ev->type == SAPP_EVENTTYPE_MOUSE_DOWN) {
        // a click next to the map: back to the world, this also locks the mouse
        map_open(false);
    }
    return false;
}

static void event(const sapp_event* ev) {
    if (ui_event(ev)) {
        return;
    }
    if (state.loaded && !attract_active() && handle_map(ev)) {
        return;
    }
    const input_actions_t act = input_event(ev);
    if (!state.loaded) {
        return;
    }
    // The key which has started the camera moves can still be down, and a locked mouse always moves a bit.
    if (attract_active() && (ev->key_repeat || ev->type == SAPP_EVENTTYPE_MOUSE_MOVE)) {
        return;
    }
    if (input_is_action(ev)) {
        const float dark = attract_fade();
        attract_view_t view;
        const bool was_away = attract_view(&view);
        if (attract_input()) {
            // a key goes back to the player, and this input doesn't do anything else
            const bool is_click = ev->type == SAPP_EVENTTYPE_MOUSE_DOWN || ev->type == SAPP_EVENTTYPE_TOUCHES_BEGAN;
            if (is_click && was_away) {
                start_here(&view);
            }
            state.fade = was_away ? 1.0f : dark;
            return;
        }
    }
    if (act.toggle_fly) {
        player_toggle_fly(&state.player);
    }
    if (act.toggle_map || (act.quit && map_is_open())) {
        toggle_map();
        return;
    }
    if (act.toggle_text) {
        state.settings.text = !state.settings.text;
    }
    if (act.toggle_stats) {
        state.settings.stats = !state.settings.stats;
    }
    if (act.next_place) {
        go_to_next_place();
    }
    if (act.camera_moves) {
        map_open(false);
        attract_begin(true);
    }
    pass_time(act.hours);
    // in the browser, ESC already unlocks the mouse
    if (act.quit && !IS_WEB) {
        if (sapp_mouse_locked()) {
            sapp_lock_mouse(false);
        } else {
            sapp_request_quit();
        }
    }
}

#if defined(__EMSCRIPTEN__)
// called by web/shell.html, the browser only allows this directly in the event of the button
EMSCRIPTEN_KEEPALIVE void toggle_fullscreen(void) {
    sapp_toggle_fullscreen();
}
#endif

static void cleanup(void) {
    ui_shutdown();
    sdtx_shutdown();
    sg_shutdown();
}

sapp_desc sokol_main(int argc, char* argv[]) {
    state.args = args_parse(argc, argv);
    return (sapp_desc){
        .init_cb = init,
        .frame_cb = frame,
        .cleanup_cb = cleanup,
        .event_cb = event,
        .width = 1280,
        .height = 720,
        .sample_count = 1,
        .high_dpi = false,
        .window_title = "Miriquidi",
        .html5.update_document_title = true,
        .icon.sokol_default = true,
        .enable_clipboard = UI_ENABLED,
        .logger.func = slog_func,
    };
}
