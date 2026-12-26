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
#include "app/args.h"
#include "app/attract.h"
#include "app/input.h"
#include "app/logo.h"
#include "app/places.h"
#include "app/player.h"
#include "app/screenshot.h"
#include "app/settings.h"
#include "app/ui.h"
#include "buildings/buildings.h"
#include "buildings/collision.h"
#include "procgen/materials.h"
#include "render/render.h"
#include "terrain/terrain.h"
#include "vegetation/vegetation.h"
#include "water/water.h"
#include "world/ground.h"
#include "world/heightmap.h"
#include "world/landcover.h"
#include "world/settlement.h"
#include "world/worldgen.h"

#define TEXT_SCALE (2.0f)           // a whole number, otherwise the letters are uneven
#define CHUNKS_PER_FRAME (3)
#define LOAD_TIME_PER_FRAME (0.03)
#define IDLE_TIME (30.0f)            // until the camera moves start
#define FOREST_ADAPTATION (1.75f)    // how much brighter a dark forest looks after a while
#define START_PLACE "Hoher Hahn"     // a hill in Bermsgrün, the view is towards Schwarzenberg

static struct {
    args_t args;
    enum { LOAD_WORLD, LOAD_MATERIALS, LOAD_PLANTS, LOAD_BUILDINGS, LOAD_SCENE, LOAD_DONE } load;
    int load_step;
    float progress;
    const char* load_text;
    player_t player;
    settings_t settings;
    attract_view_t view;        // of the player, or of the camera moves
    float sun_hour;             // when the sun map was updated
    float time, fade;
    float adaptation;
    int next_place;
    int frame, missing;
    float frame_ms;
} state;

static void init(void) {
    sg_setup(&(sg_desc){
        .environment = sglue_environment(),
        .buffer_pool_size = 4096,
        .view_pool_size = 256,
        .uniform_buffer_size = 16 * 1024 * 1024,
        .logger.func = slog_func,
    });
    sdtx_setup(&(sdtx_desc_t){ .fonts[0] = sdtx_font_oric(), .logger.func = slog_func });
    ui_init();
    logo_init();
    if (state.args.quality.is_set) {
        vegetation_set_quality((int)state.args.quality.value);
    }
    if (state.args.scale.is_set) {
        render_params()->scale = vm_clamp(state.args.scale.value, 0.25f, 1.0f);
    }
    render_init();
    state.settings = (settings_t){
        .hour = state.args.hour.is_set ? state.args.hour.value : 9.5f,
        .weather = state.args.weather.is_set ? sat(state.args.weather.value) : 0.5f,
        .fov = 62.0f,
        .help = true,
        .stats = state.args.stats,
        .show = { .terrain = true, .buildings = true, .water = true, .shadows = true },
    };
    state.sun_hour = -100.0f;
    state.player.speed = 1.0f;
    state.load_text = "";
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
    state.fade = 1.0f;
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

static void init_player(void) {
    const args_t* args = &state.args;
    state.player.yaw = vm_radians(args->yaw.value);
    state.player.pitch = vm_radians(args->pitch.value);
    state.player.fly = args->fly.is_set;
    int start = places_find(args->place);
    if (start < 0) {
        start = places_find(START_PLACE);
    }
    go_to_place(start);
    state.next_place = start;
    if (args->x.is_set && args->z.is_set) {
        player_place(&state.player, args->x.value, args->z.value, 0.0f);
    }
    if (!args->yaw.is_set) {
        // look at Schwarzenberg, or along the street if this is the start
        const vec2_t town = settlement_place(0)->pos;
        const float dx = town.x - state.player.pos.x, dz = town.y - state.player.pos.z;
        state.player.yaw = start == 0 ? vm_radians(95.0f) : atan2f(dx, -dz);
    }
    if (args->fly.is_set) {
        player_place(&state.player, state.player.pos.x, state.player.pos.z, args->fly.value);
    }
}

static void init_attract(void) {
    const args_t* args = &state.args;
    // a link to a view should show that view
    const bool is_default = !args->place[0] && !args->x.is_set && !args->z.is_set && !args->yaw.is_set
        && !args->pitch.is_set && !args->fly.is_set && !args->hour.is_set && !args->weather.is_set;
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
static void load_step(void) {
    switch (state.load) {
        case LOAD_WORLD:
            if (!worldgen_step(&state.progress, &state.load_text)) {
                state.load = LOAD_MATERIALS;
            }
            state.progress *= 0.6f;
            break;
        case LOAD_MATERIALS:
            state.load_text = "painting textures";
            materials_init(state.load_step++);
            state.progress = 0.6f + 0.35f * (float)state.load_step / MATERIALS_NUM_STEPS;
            if (state.load_step == MATERIALS_NUM_STEPS) {
                const material_views_t views = materials_views();
                render_set_materials(views.color, views.normal);
                state.load = LOAD_PLANTS;
                state.load_step = 0;
            }
            break;
        case LOAD_PLANTS:
            state.load_text = "growing trees";
            vegetation_init(state.load_step++);
            if (state.load_step == VEGETATION_NUM_STEPS) {
                state.load = LOAD_BUILDINGS;
                state.load_step = 0;
            }
            break;
        case LOAD_BUILDINGS:
            state.load_text = "building houses";
            buildings_init(state.load_step++);
            if (state.load_step == BUILDINGS_NUM_STEPS) {
                state.load = LOAD_SCENE;
            }
            break;
        case LOAD_SCENE:
            state.load_text = "waking up";
            terrain_init();
            water_init();
            collision_init();
            init_player();
            init_attract();
            state.load = LOAD_DONE;
            break;
        case LOAD_DONE:
            break;
    }
}

static void draw_loading(void) {
    render_begin_loading_pass();
    const float scale = TEXT_SCALE * sapp_dpi_scale();
    const float w = sapp_widthf() / scale, h = sapp_heightf() / scale;
    sdtx_canvas(w, h);
    sdtx_origin(0.5f * w / 8.0f - 16.0f, 0.5f * h / 8.0f - 2.0f);
    sdtx_color3b(220, 205, 170);
    sdtx_puts("Miriquidi - Schwarzenberg, 1450\n\n");
    sdtx_color3b(130, 140, 110);
    for (int i = 0; i < 32; i++) {
        sdtx_putc((float)i < state.progress * 32.0f ? '#' : '.');
    }
    sdtx_printf("\n%s", state.load_text);
    sdtx_draw();
    logo_draw(sapp_height(), sapp_dpi_scale());
    sg_end_pass();
    sg_commit();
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
    const bool help = s->help && !attract_active();
    // the shadow is one pixel of the font to the right and below
    const float offset = shadow ? 0.125f : 0.0f;
    sdtx_origin(1.5f + offset, top + (help ? PLACES_HEIGHT + 1.0f : 1.5f) + offset);
    sdtx_home();
    if (help) {
        static const char* dirs[8] = { "N", "NE", "E", "SE", "S", "SW", "W", "NW" };
        static const char* keys[] = {
            "WASD  walk (Shift: run)", "Space jump",        "F     fly (E/Q: up, down)",
            "N     next place",        "T/G   time of day", "C     attract mode",
            "H     hide text",
        };
        const int dir = (int)floorf(p->yaw / (0.25f * VECMATH_PI) + 8.5f) & 7;
        const place_t* place = places_nearest(vec2(p->pos.x, p->pos.z));
        text_color(shadow, 255, 236, 190);
        sdtx_puts(place ? places_ascii_name(place->name) : "Miriquidi");
        next_line(0.5f);
        text_color(shadow, 235, 235, 225);
        sdtx_printf(
            "%02d:%02d  %s  %d m", (int)s->hour, (int)(s->hour * 60.0f) % 60, dirs[dir],
            (int)heightmap_altitude(p->pos.y)
        );
        next_line(1.0f);
        for (int i = 0; i < COUNTOF(keys); i++) {
            sdtx_puts(keys[i]);
            next_line(0.4f);
        }
        next_line(0.5f);
    }
    if (s->stats) {
        text_color(shadow, 255, 255, 255);
        sdtx_printf(
            "%.1f ms  chunks: %d  trees: %d  missing: %d", state.frame_ms, terrain_num_drawn(), vegetation_num_trees(),
            state.missing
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
    draw_centered("Press a key, click or tap to walk", bottom, width, 235, 235, 225, 1.0f);
    attract_view_t view;
    if (attract_middle(&view)) {
        const places_text_t text = places_describe(view.eye, view.yaw);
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
    if (state.settings.help && !attract_active()) {
        places_draw(&(places_view_t){
            .pos = vec2(p->pos.x, p->pos.z), .yaw = p->yaw, .pitch = p->pitch,
            .fov = vm_radians(state.settings.fov), .width = width, .height = height, .top = top,
            .right = WEB_BUTTON_SIZE / (8.0f * TEXT_SCALE),
        });
    }
    sdtx_canvas(width, height);
    draw_text(true, top);
    draw_text(false, top);
    if (state.settings.help && attract_active()) {
        draw_attract_text(width, height, top);
    }
    sdtx_draw();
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
        .hour = v->hour,
        .weather = v->weather,
        .time = state.time,
        .fade = state.args.shot[0] ? 0.0f : fade,
        .adaptation = state.adaptation,
    });
    if (fabsf(state.sun_hour - v->hour) > 0.01f) {
        state.sun_hour = v->hour;
        sunmap_update(render_sun_dir());
    }
    // everything is created at once when the screen is black
    const bool all = fade > 0.9f;
    state.missing = terrain_update(v->eye, all ? 1000 : CHUNKS_PER_FRAME);
    state.missing += vegetation_update(v->eye, all);
    state.missing += buildings_update(v->eye, all ? 1000 : 1);
    for (int i = 0; i < SHADOW_NUM; i++) {
        render_begin_shadow_pass(i);
        if (s->show.shadows) {
            vegetation_draw(RENDER_SHADOW, i);
        }
        if (s->show.shadows && s->show.buildings) {
            buildings_draw(RENDER_SHADOW);
        }
        render_end_shadow_pass();
    }
    render_begin_scene_pass();
    if (s->show.buildings) {
        buildings_draw(RENDER_SCENE);
    }
    if (s->show.terrain) {
        terrain_draw();
    }
    vegetation_draw(RENDER_SCENE, 0);
    render_sky();
    if (s->show.water) {
        water_draw();
    }
    const int shot_frame = state.args.frames.is_set ? (int)state.args.frames.value : 30;
    const bool shot = state.args.shot[0] && state.frame == shot_frame;
    render_begin_display_pass(shot ? screenshot_pass() : 0);
    if (!state.args.no_hud) {
        draw_hud();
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
    player_t* p = &state.player;
    const ui_request_t request = ui_update(&(ui_context_t){
        .settings = &state.settings, .player = p, .frame_ms = state.frame_ms,
    });
    if (request.place >= 0 || request.teleport) {
        attract_input();
    }
    if (request.place >= 0) {
        state.next_place = request.place;
        go_to_place(request.place);
    } else if (request.teleport) {
        const float height = p->fly ? fmaxf(p->pos.y - ground_height(p->pos.x, p->pos.z), 1.0f) : 0.0f;
        player_place(p, request.pos.x, request.pos.y, height);
        state.fade = 1.0f;
    }
}

static void update_player(float dt) {
    input_state_t in = input_state();
    if (state.args.walk) {
        in.move.y = 1.0f;
        in.run = true;
    }
    // keys and fingers which don't move create no events
    if (vm_dot(in.move, in.move) > 0.0f || in.up != 0.0f) {
        attract_input();
    }
    // small steps, so that the player doesn't get into a wall
    const int num = (int)(dt / 0.02f) + 1;
    for (int i = 0; i < num; i++) {
        player_update(&state.player, &in, dt / (float)num);
        in.look = vec2(0, 0);
    }
}

static void update_view(float dt) {
    attract_update(dt, state.missing);
    if (!attract_view(&state.view)) {
        state.view = (attract_view_t){
            .eye = player_eye(&state.player),
            .yaw = state.player.yaw,
            .pitch = state.player.pitch,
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
    const float to = mix(1.0f, FOREST_ADAPTATION, smooth(0.35f, 0.95f, forest));
    const bool now = state.adaptation == 0.0f || fmaxf(state.fade, attract_fade()) > 0.9f;
    state.adaptation = now ? to : mix(state.adaptation, to, 1.0f - expf(-1.6f * dt));
}

static void frame(void) {
    const float dt = fminf((float)sapp_frame_duration(), 0.1f);
    if (state.load != LOAD_DONE) {
        // most steps take a few milliseconds
        for (int i = 0; i < 4 && state.load != LOAD_DONE; i++) {
            load_step();
        }
        // the mouse must not turn the first view
        input_state();
        draw_loading();
        return;
    }
    state.time += dt;
    state.frame_ms = mix(state.frame_ms, (float)sapp_frame_duration() * 1000.0f, 0.05f);
    update_ui();
    // the time stands still for the player during the camera moves
    if (attract_active()) {
        // the player must not turn afterwards
        input_state();
    } else {
        state.settings.hour = vm_fmod(state.settings.hour + state.settings.day_speed * dt / 60.0f, 24.0f);
        update_player(dt);
    }
    update_view(dt);
    update_adaptation(dt);
    draw(dt);
}

static void event(const sapp_event* ev) {
    if (ui_event(ev)) {
        return;
    }
    const input_actions_t act = input_event(ev);
    if (state.load != LOAD_DONE) {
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
            // back to the player, this input doesn't do anything else
            state.fade = was_away ? 1.0f : dark;
            return;
        }
    }
    if (act.toggle_fly) {
        player_toggle_fly(&state.player);
    }
    if (act.toggle_help) {
        state.settings.help = !state.settings.help;
    }
    if (act.toggle_stats) {
        state.settings.stats = !state.settings.stats;
    }
    if (act.next_place) {
        go_to_next_place();
    }
    if (act.camera_moves) {
        attract_begin(true);
    }
    state.settings.hour = vm_fmod(state.settings.hour + act.hours + 24.0f, 24.0f);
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
