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
#include "app/screenshot.h"
#include "app/settings.h"
#include "app/web.h"
#include "buildings/buildings.h"
#include "collision/collision.h"
#include "hud/hud.h"
#include "hud/loading.h"
#include "hud/logo.h"
#include "hud/ui.h"
#include "map/map.h"
#include "night/night.h"
#include "player/attract.h"
#include "player/camera.h"
#include "player/input.h"
#include "player/player.h"
#include "player/travel.h"
#include "render/render.h"
#include "sky/sky.h"
#include "sky/weather.h"
#include "sound/sound.h"
#include "terrain/terrain.h"
#include "text/lang.h"
#include "vegetation/vegetation.h"
#include "water/water.h"
#include "world/heightmap.h"

#define MONTH (30.0f)       // days
// The day is longer than the night, and gets a larger part of the time
#define SUNRISE (5.5f)
#define SUNSET (18.5f)
#define DAY_PART (0.7f)
#define IDLE_TIME (30.0f)   // until the camera moves start
#define BLACK (0.9f)        // darker than this: nobody sees when everything is created at once
#define LEAVE_TIME (0.25f)  // the picture gets dark before a jump
#define MAX_SILENCE (1.0f)  // then the jump doesn't wait for the end of the sound any more

// A jump to another place. It starts when the picture is black and the sound is silent.
typedef enum {
    JUMP_NONE,
    JUMP_TO_PLACE,
    JUMP_TO_NEXT_PLACE,
    JUMP_TO_POS,
    JUMP_TO_PLAYER,         // the end of the camera moves
    JUMP_TO_VIEW,           // the same, but the player continues there
} jump_type_t;

typedef struct {
    jump_type_t type;
    int place;              // for settlement_place()
    vec2_t pos;
    bool map_follows;       // the map shows the new place in the middle
    camera_t view;
} jump_t;

static struct {
    args_t args;
    bool loaded;
    bool was_locked;            // the mouse, before the map was opened
    bool is_touch;              // this is a touch screen
    bool has_sound;             // the sound device is open
    player_t player;
    settings_t settings;
    float time, fade;
    jump_t jump;
    float jump_time;            // since it was requested
    int frame;
    int missing;                // things which weren't created yet in the last frame
} state;

//=== start ====================================================================
// Phones and tablets. Otherwise, it's only known after the first touch.
static bool is_touch_screen(void) {
#if defined(__EMSCRIPTEN__)
    return emscripten_run_script_int("matchMedia('(pointer: coarse)').matches ? 1 : 0") != 0;
#else
    return false;
#endif
}

static render_quality_t quality_arg(render_quality_t default_quality) {
    const arg_number_t* arg = &state.args.quality;
    return arg->is_set ? (render_quality_t)clampi((int)arg->value, 0, RENDER_NUM_QUALITIES - 1) : default_quality;
}

// Links and screenshots always show the same picture.
static void init_time(void) {
    const args_t* args = &state.args;
    const bool is_fixed = args->hour.is_set || args->shot[0];
    state.settings.day_length = is_fixed ? 0.0f : 60.0f;
    state.settings.weather_change = is_fixed || args->weather.is_set || args->fog.is_set ? 0.0f : 1.0f;
}

static void init(void) {
    sg_setup(&(sg_desc){
        .environment = sglue_environment(),
        // The caches fill up over time: terrain 2048, forest 1024, plants 256, water 512, all buildings from far away
        // about 1000, and then trees, rocks, props and the buildings nearby.
        .buffer_pool_size = 8192,
        // more than the default of 32, miriquidi-ui also needs some for the debug UI
        .shader_pool_size = 64,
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
    hud_init();
    state.is_touch = state.args.touch || is_touch_screen();
    const args_t* args = &state.args;
    render_init(&(render_init_t){
        .quality = quality_arg(RENDER_QUALITY_HIGH),
        .scale = args->scale.is_set ? vm_clamp(args->scale.value, 0.25f, 1.0f) : 1.0f,
    });
    render_params()->debug_view = args->debug;
    sky_init(&(sky_init_t){ .quality = quality_arg(RENDER_QUALITY_HIGH) });
    // fewer plants than possible if the arg isn't set
    vegetation_init(&(vegetation_init_t){ .quality = quality_arg(RENDER_QUALITY_MEDIUM) });
    state.settings = (settings_t){
        .day = args->day.value,
        .hour = args->hour.is_set ? args->hour.value : 9.5f,
        .weather = args->weather.is_set ? sat(args->weather.value) : 0.5f,
        .fog = sat(args->fog.value),
        .fov = args->fov.is_set ? vm_clamp(args->fov.value, 5.0f, 120.0f) : 62.0f,
        .text = true,
        .stats = args->stats,
        .sound = !(args->sound.is_set && args->sound.value <= 0.0f) && !args->shot[0],
        .show = { .terrain = true, .buildings = true, .water = true, .shadows = true },
    };
    init_time();
    state.player.speed = 1.0f;
}

static void init_attract(void) {
    const args_t* args = &state.args;
    if (args->attract.is_set) {
        if (args->attract.value >= 1.0f) {
            attract_init(IDLE_TIME);
            attract_start(args->attract.value);
        }
    } else if (!UI_ENABLED && !args->walk && !args->shot[0]) {
        attract_init(IDLE_TIME);
        // a link to a view should show that view
        const bool is_default = !args->place[0] && !args->x.is_set && !args->z.is_set && !args->yaw.is_set
            && !args->pitch.is_set && !args->fly.is_set && !args->hour.is_set && !args->day.is_set
            && !args->weather.is_set && !args->fog.is_set;
        if (is_default) {
            attract_begin(false);
        }
    }
}

// Without sound, the device isn't opened at all. Needs the complete world.
static void open_sound(void) {
    if (state.settings.sound && !state.has_sound) {
        state.has_sound = true;
        sound_init();
    }
}

static void set_sound(bool on) {
    state.settings.sound = on;
    float* volume = &soundscape_params()->volume;
    if (on && *volume <= 0.0f) {
        *volume = 1.0f;
    }
    if (state.loaded) {
        open_sound();
    }
#if defined(__EMSCRIPTEN__)
    // the button in web/shell.html
    emscripten_run_script(on ? "document.getElementById('sound')?.setAttribute('aria-pressed', 'true')"
        : "document.getElementById('sound')?.setAttribute('aria-pressed', 'false')");
#endif
}

static void toggle_sound(void) {
    // In a browser which still waits for a click, nobody has heard anything yet. This click starts the sound.
    set_sound(!state.settings.sound || sound_is_waiting());
}

static void init_sound(void) {
    const arg_number_t* arg = &state.args.sound;
    soundscape_params()->volume = arg->is_set ? vm_clamp(arg->value, 0.0f, 4.0f) : 1.0f;
    set_sound(state.settings.sound);
    open_sound();
}

static void init_scene(void) {
    terrain_init(&(terrain_init_t){ .quality = quality_arg(RENDER_QUALITY_HIGH) });
    water_init();
    collision_init();
    map_init();
    night_init();
    lang_set(0 == strcmp(state.args.lang, "de") ? LANG_DE : LANG_EN);
    travel_start(&state.player, &state.args);
    init_sound();
    state.fade = 1.0f;
    init_attract();
    if (state.args.map.is_set) {
        map_open(true);
        map_set_zoom(state.args.map.value);
    }
}

//=== drawing ==================================================================
// 1: black
static float darkness(void) {
    return fmaxf(state.fade, attract_fade());
}

static void begin_frame(void) {
    const camera_t* v = camera_get();
    const render_light_t light = sky_update(&(sky_frame_t){
        .eye = v->eye,
        .day = (int)v->day,
        .hour = v->hour,
        .weather = v->weather,
        .fog = v->fog,
        .time = state.time,
        .all = darkness() > BLACK,
    });
    render_begin_frame(&(render_frame_t){
        .eye = v->eye,
        .yaw = v->yaw,
        .pitch = v->pitch,
        .fov = vm_radians(state.settings.fov),
        .clearance = camera_clearance(),
        .ground = heightmap_sample(v->eye.x, v->eye.z),
        .light = light,
        .weather = v->weather,
        .time = state.time,
        .fade = state.args.shot[0] ? 0.0f : darkness(),
        .adaptation = camera_adaptation(),
    });
    terrain_update_sun(light.dir);
}

// Creates what is missing around the camera.
static void update_scene(void) {
    const vec3_t eye = camera_get()->eye;
    // everything is created at once when the screen is black
    const bool all = darkness() > BLACK;
    state.missing = terrain_update(eye, all);
    state.missing += water_update(eye, all);
    state.missing += vegetation_update(eye, all);
    state.missing += buildings_update(eye, all);
}

static void draw_shadows(void) {
    const settings_t* s = &state.settings;
    for (int i = 0; i < SHADOW_NUM; i++) {
        if (!render_begin_shadow_pass(i)) {
            continue;
        }
        // leaves have holes, they are last
        if (s->show.shadows && s->show.buildings) {
            buildings_draw(RENDER_SHADOW, i);
        }
        if (s->show.shadows) {
            terrain_draw(RENDER_SHADOW, i, vegetation_params()->plant_range);
            vegetation_draw(RENDER_SHADOW, i);
        }
        render_end_shadow_pass();
    }
}

// the maps from above
static void draw_ground(void) {
    if (render_begin_ground_pass()) {
        vegetation_draw(RENDER_GROUND, 0);
        render_end_ground_pass();
    }
    if (render_begin_soil_pass(terrain_near_changed())) {
        terrain_draw(RENDER_SOIL, 0, vegetation_params()->plant_range);
        render_end_soil_pass();
    }
}

static void draw_scene(void) {
    const settings_t* s = &state.settings;
    render_begin_scene_pass();
    if (s->show.buildings) {
        buildings_draw(RENDER_SCENE, 0);
    }
    vegetation_draw(RENDER_SCENE, 0);
    // The ground has the most expensive shader. After the plants, it doesn't run for what is hidden by them.
    if (s->show.terrain) {
        terrain_draw(RENDER_SCENE, 0, vegetation_params()->plant_range);
    }
    sky_draw();
    if (s->show.water) {
        water_draw();
    }
    night_draw(state.time);
}

// the scene with everything in front of it
static void draw_display(void) {
    const int shot_frame = state.args.frames.is_set ? (int)state.args.frames.value : 30;
    const bool shot = state.args.shot[0] && state.frame == shot_frame;
    render_begin_display_pass(shot ? screenshot_pass() : 0);
    if (!state.args.no_hud) {
        hud_draw(&(hud_t){
            .player = &state.player,
            .settings = &state.settings,
            .camera = camera_get(),
            .missing = state.missing,
            .is_touch = state.is_touch,
        });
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
}

// at the place of the camera, so the camera moves have sounds too
static void update_sound(void) {
    if (!state.has_sound) {
        return;
    }
    const camera_t* v = camera_get();
    sound_update(&(sound_frame_t){
        .eye = v->eye,
        .yaw = v->yaw,
        .hour = v->hour,
        .weather = v->weather,
        .fog = v->fog,
        .wind = render_params()->wind,
        .time = state.time,
        // It's off as long as everything can be created at once. This takes so long that the sound would get stuck.
    }, state.settings.sound ? sat(1.0f - darkness() / BLACK) : 0.0f);
}

static void draw(void) {
    begin_frame();
    update_scene();
    draw_shadows();
    draw_ground();
    draw_scene();
    draw_display();
}

//=== jumps ====================================================================
static void request_jump(const jump_t* jump) {
    if (state.jump.type == JUMP_NONE) {
        state.jump_time = 0.0f;
    }
    state.jump = *jump;
}

// The player continues on the ground where the camera is now, with the same light.
static void start_here(const camera_t* view) {
    player_t* p = &state.player;
    p->fly = false;
    player_place(p, view->eye.x, view->eye.z, 0.0f);
    p->yaw = wrap_angle(view->yaw);
    // from the air, the camera looks down
    p->pitch = fmaxf(view->pitch, 0.0f);
    state.settings.day = view->day;
    state.settings.hour = view->hour;
    state.settings.weather = view->weather;
    state.settings.fog = view->fog;
}

static void do_jump(const jump_t* jump) {
    attract_input();
    switch (jump->type) {
        case JUMP_TO_PLACE: travel_to_place(&state.player, jump->place); break;
        case JUMP_TO_NEXT_PLACE: travel_to_next_place(&state.player); break;
        case JUMP_TO_POS: travel_to(&state.player, jump->pos); break;
        case JUMP_TO_VIEW: start_here(&jump->view); break;
        default: break;
    }
    if (jump->map_follows) {
        map_follow();
    }
}

static void update_jump(float dt) {
    if (state.jump.type == JUMP_NONE) {
        return;
    }
    state.jump_time += dt;
    state.fade = fminf(state.fade + dt / LEAVE_TIME, 1.0f);
    if (state.fade == 1.0f && (sound_is_silent() || state.jump_time > MAX_SILENCE)) {
        do_jump(&state.jump);
        state.jump.type = JUMP_NONE;
    }
}

//=== frame ====================================================================
static void update_ui(void) {
    const ui_request_t request = ui_update(&(ui_context_t){
        .settings = &state.settings, .player = &state.player,
    });
    if (request.place < 0 && !request.teleport) {
        return;
    }
    request_jump(&(jump_t){
        .type = request.place >= 0 ? JUMP_TO_PLACE : JUMP_TO_POS,
        .place = request.place,
        .pos = request.pos,
        .map_follows = true,
    });
}

static void update_player(float dt) {
    input_state_t in = input_state(dt);
    if (state.args.walk) {
        in.move.y = 1.0f;
        in.run = true;
    }
    // keys and fingers which don't move create no events, and somebody could look at the map
    const bool is_moving = vm_dot(in.move, in.move) > 0.0f || vm_dot(in.look, in.look) > 1e-8f;
    if (is_moving || map_is_open()) {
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

// how many hours pass in a minute, the night is faster than the day
static float day_speed(void) {
    const float hour = state.settings.hour, length = state.settings.day_length;
    if (length <= 0.0f) {
        return 0.0f;
    }
    const bool is_day = hour > SUNRISE && hour < SUNSET;
    const float hours = is_day ? SUNSET - SUNRISE : 24.0f - (SUNSET - SUNRISE);
    return hours / (length * (is_day ? DAY_PART : 1.0f - DAY_PART));
}

// Slowly, because the weather at the start can be another one than the one of this hour. 'dt' is in seconds.
static void change_weather(float dt) {
    settings_t* s = &state.settings;
    const float step = 0.002f * s->weather_change * dt;
    if (step > 0.0f) {
        const weather_t to = weather_get(s->day, s->hour);
        s->weather += vm_clamp(to.clouds - s->weather, -step, step);
        s->fog += vm_clamp(to.fog - s->fog, -step, step);
    }
}

//=== actions ==================================================================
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

static void do_actions(const input_actions_t* act) {
    if (act->toggle_fly) {
        player_toggle_fly(&state.player);
    }
    if (act->toggle_map || (act->quit && map_is_open())) {
        toggle_map();
        return;
    }
    if (act->toggle_text) {
        state.settings.text = !state.settings.text;
    }
    if (act->toggle_stats) {
        state.settings.stats = !state.settings.stats;
    }
    if (act->toggle_debug) {
        render_params()->debug_view = !render_params()->debug_view;
    }
    if (act->next_place) {
        request_jump(&(jump_t){ .type = JUMP_TO_NEXT_PLACE, .map_follows = true });
    }
    if (act->camera_moves) {
        map_open(false);
        attract_begin(true);
    }
    if (act->hours != 0.0f) {
        pass_time(act->hours);
        // with a very large step it's the weather of this hour
        change_weather(state.settings.weather_change > 0.0f ? 1e6f : 0.0f);
    }
    // in the browser, ESC already unlocks the mouse
    if (act->quit && !IS_WEB) {
        if (sapp_mouse_locked()) {
            sapp_lock_mouse(false);
        } else {
            sapp_request_quit();
        }
    }
}

// the buttons next to the map do the same as the keys
static void do_map_button(void) {
    const map_button_t button = map_pressed_button();
    if (button == MAP_NO_BUTTON) {
        return;
    }
    if (button == MAP_BUTTON_SOUND) {
        // without a key
        toggle_sound();
        return;
    }
    do_actions(&(input_actions_t){
        .hours = button == MAP_BUTTON_LATER ? 0.25f : button == MAP_BUTTON_EARLIER ? -0.25f : 0.0f,
        .next_place = button == MAP_BUTTON_NEXT_PLACE,
        .camera_moves = button == MAP_BUTTON_CAMERA_MOVES,
        .toggle_fly = button == MAP_BUTTON_FLY,
        .toggle_text = button == MAP_BUTTON_TEXT,
        .toggle_map = button == MAP_BUTTON_CLOSE,
    });
}

// The ear hears ratios, so the slider isn't linear. The normal volume of 1 is at about 70 %.
static float slider_volume(float pos) {
    return 2.0f * pos * pos;
}

static float volume_slider(float volume) {
    return fminf(sqrtf(0.5f * volume), 1.0f);
}

static void update_map(float dt) {
    const hud_layout_t layout = hud_map_layout(state.is_touch);
    const map_view_t view = {
        .lo = layout.lo,
        .hi = layout.hi,
        .panel = layout.panel,
        .panel_width = layout.panel_width,
        .scale = sapp_dpi_scale(),
        .pos = { state.player.pos.x, state.player.pos.z },
        .altitude = heightmap_altitude(state.player.pos.y),
        .yaw = state.player.yaw,
        .half_fov = atanf(render_view()->tan_x),
        .hour = state.settings.hour,
        .is_flying = state.player.fly,
        .has_text = state.settings.text,
        .has_sound = state.settings.sound,
        .volume = state.settings.sound ? volume_slider(soundscape_params()->volume) : 0.0f,
        .is_touch = state.is_touch,
    };
    map_update(&view, dt);
    do_map_button();
    float volume;
    if (map_volume(&volume)) {
        soundscape_params()->volume = slider_volume(volume);
        if (state.settings.sound != (volume > 0.0f)) {
            set_sound(volume > 0.0f);
        }
    }
    vec2_t target;
    if (map_target(&target)) {
        request_jump(&(jump_t){ .type = JUMP_TO_POS, .pos = target });
    }
}

static void frame(void) {
    const float dt = fminf((float)sapp_frame_duration(), 0.1f);
    if (!state.loaded) {
        if (!loading_update()) {
            init_scene();
            state.loaded = true;
        }
        // the mouse must not turn the first view
        input_state(dt);
        loading_draw(HUD_TEXT_SCALE);
        return;
    }
    state.time += dt;
    update_ui();
    update_jump(dt);
    // the time stands still for the player during the camera moves
    if (attract_active()) {
        // the player must not turn afterwards
        input_state(dt);
    } else {
        pass_time(day_speed() * dt / 60.0f);
        change_weather(dt);
        update_player(dt);
    }
    attract_update(dt, state.missing, sound_is_silent());
    camera_update(&state.player, &state.settings, dt, darkness());
    const camera_t* v = camera_get();
    night_update(&(night_input_t){
        .eye = v->eye, .yaw = v->yaw, .hour = v->hour,
        .is_walking = !state.player.fly && !attract_active(),
    }, dt);
    update_map(dt);
    update_sound();
    draw();
    if (state.jump.type == JUMP_NONE) {
        state.fade = fmaxf(0.0f, state.fade - 1.5f * dt);
    }
    state.frame++;
}

//=== events ===================================================================
// returns true if nobody else needs the event
static bool handle_map(const sapp_event* ev) {
    if (map_event(ev)) {
        // not later in the frame, because the browser only locks the mouse during the event
        do_map_button();
        return true;
    }
    if (ev->type == SAPP_EVENTTYPE_TOUCHES_BEGAN) {
        state.is_touch = true;
        if (ev->num_touches == 1 && hud_is_button(ev->touches[0].pos_x, ev->touches[0].pos_y)) {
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

// Returns true if there was a camera move. This input doesn't do anything else then.
static bool end_camera_moves(const sapp_event* ev) {
    const float dark = attract_fade();
    camera_t view;
    if (attract_view(&view)) {
        // a key goes back to the player
        const bool is_click = ev->type == SAPP_EVENTTYPE_MOUSE_DOWN || ev->type == SAPP_EVENTTYPE_TOUCHES_BEGAN;
        if (state.jump.type == JUMP_NONE) {
            request_jump(&(jump_t){ .type = is_click ? JUMP_TO_VIEW : JUMP_TO_PLAYER, .view = view });
        }
        return true;
    }
    if (!attract_input()) {
        return false;
    }
    state.fade = dark;
    return true;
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
    if (input_is_action(ev) && end_camera_moves(ev)) {
        return;
    }
    do_actions(&act);
}

#if defined(__EMSCRIPTEN__)
// called by web/shell.html, the browser only allows this directly in the event of the button
EMSCRIPTEN_KEEPALIVE void toggle_fullscreen(void) {
    sapp_toggle_fullscreen();
}

EMSCRIPTEN_KEEPALIVE void page_toggle_sound(void) {
    toggle_sound();
}
#endif

static void cleanup(void) {
    sound_shutdown();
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
        .icon.sokol_default = !IS_WEB,  // the web page has its own, see web/shell.html
        .enable_clipboard = UI_ENABLED,
        .logger.func = slog_func,
    };
}
