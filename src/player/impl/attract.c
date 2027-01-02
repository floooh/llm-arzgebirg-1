// LLM maintained
#include "player/attract.h"
#include "world/ground.h"
#include "text/lang.h"

#define SHOT_TIME (18.0f)
#define FADE_TIME (1.5f)
#define MAX_WAIT (3.0f)         // for missing trees and houses
#define MAX_SILENCE (1.0f)      // for the end of the sound

typedef struct {
    float x, z, height;         // height above the ground
    float yaw, pitch;           // degrees
} pose_t;

// the camera looks at a landmark and moves around it
typedef struct {
    float angle;                // where the camera is, seen from the landmark, 0: north, 90: east
    float dist, height;         // height above the ground of the landmark
} orbit_t;

typedef struct {
    pose_t from, to;
    float hour, weather, fog;
    float day;                  // for the moon, see settings.h
    // only for landmarks, instead of `from` and `to`
    const char* name[NUM_LANGS];
    float x, z, top;            // top: height of the point in the middle of the picture
    orbit_t orbit[2];
} shot_t;

// Views of the landscape and of the landmarks alternate, now and then it's night. Buildings don't look good at close
// range, so most landmarks are only shown from the air.
static const shot_t shots[] = {
    // Always the first one: over the starting point in Bermsgrün, from the fields of the village to the Fichtelberg.
    // The light is the same as for the player at the start.
    { { -3012, 952, 45, 92, -9 }, { -2942, 1008, 26, 132, -5 }, 9.5f, 0.5f },
    // over the forest to a village and its fields, morning, the sun is behind the camera
    { { 3000, -2000, 110, 238, -8 }, { 2920, -1920, 105, 270, -8 }, 7.5f, 0.25f },
    { .name = { "The castle of Schwarzenberg", "Die Burg Schwarzenberg" },
      .x = -2044, .z = -522, .top = 8,
      .orbit = { { 115, 215, 60 }, { 148, 200, 66 } }, .hour = 8.6f, .weather = 0.20f },
    // over the Schwarzwasser and a bridge
    { { -2227, -1346, 11, 60, -10 }, { -2232, -1360, 9, 80, -8 }, 10.0f, 0.4f },
    // the full moon behind the gallows
    { .name = { "The Galgenberg, a hill with gallows", "Der Galgenberg" },
      .x = -2687, .z = -702, .top = 5.5f,
      .orbit = { { 296, 25, 4 }, { 272, 12, 1.6f } }, .hour = 19.8f, .weather = 0.2f, .fog = 0.5f, .day = 25 },
    // night: the Milky Way in the south, seen from the Hoher Hahn, with Mars and Jupiter
    { { -3240, 755, 30, 212, 21 }, { -3228, 745, 27, 190, 25 }, 20.4f, 0.05f },
    { .name = { "The monastery of Grünhain", "Das Kloster Grünhain" },
      .x = -611, .z = -3895, .top = 6,
      .orbit = { { 208, 172, 66 }, { 160, 150, 58 } }, .hour = 14.5f, .weather = 0.20f },
    // from the Scheibenberg to the west, evening
    { { 5047, -453, 30, 272, -5 }, { 4990, -450, 34, 242, -4 }, 17.4f, 0.25f },
    { .name = { "Markersbach and its church", "Markersbach und seine Kirche" },
      .x = 2319, .z = -51, .top = 6,
      .orbit = { { 208, 190, 62 }, { 240, 175, 56 } }, .hour = 9.0f, .weather = 0.25f },
    // a clearing in the morning fog, with rays of light between the trees
    { { -1356, -4706, 1.7f, 84, 6 }, { -1350, -4708, 1.9f, 114, 7 }, 8.0f, 0.15f, 0.6f },
    { .name = { "Mines at the Roter Berg", "Bergwerke am Roten Berg" },
      .x = -2428, .z = 1317, .top = 2,
      .orbit = { { 300, 190, 62 }, { 332, 175, 58 } }, .hour = 15.5f, .weather = 0.30f },
    // hills above the fog at the end of the night, over the Hoher Hahn
    { { -3240, 755, 320, 26, -7 }, { -3190, 660, 320, 54, -7 }, 4.7f, 0.3f, 0.5f },
    { .name = { "The town of Schwarzenberg", "Die Stadt Schwarzenberg" },
      .x = -2150, .z = -541, .top = 6,
      .orbit = { { 248, 300, 110 }, { 218, 275, 98 } }, .hour = 16.5f, .weather = 0.25f },
    // the moon rises
    { { -260, -400, 66, 44, 4 }, { -330, -410, 60, 66, 5 }, 21.2f, 0.25f },
    // the long strips of the farmers of Hermannsdorf
    { { 4720, -4080, 120, 342, -14 }, { 4640, -4120, 110, 12, -13 }, 14.0f, 0.0f },
    { .name = { "The Scheibenberg and its columns of basalt", "Der Scheibenberg und seine Basaltsäulen" },
      .x = 5045, .z = -497, .top = 14,
      .orbit = { { 332, 118, 14 }, { 298, 92, 6 } }, .hour = 16.5f, .weather = 0.25f },
    // a pasture in the evening
    { { -2236, -4150, 1.7f, 16, 3 }, { -2232, -4153, 1.7f, 40, 2 }, 16.5f, 0.3f },
    { .name = { "The church of Raschau", "Die Kirche von Raschau" },
      .x = 293, .z = -88, .top = 4,
      .orbit = { { 135, 170, 54 }, { 166, 160, 50 } }, .hour = 10.0f, .weather = 0.20f },
    // from the Schatzenstein to the south-west
    { { 1036, -5032, 60, 250, -6 }, { 990, -5000, 56, 218, -6 }, 17.1f, 0.3f },
    { .name = { "Elterlein, on the salt road", "Elterlein, an der Salzstraße" },
      .x = 2255, .z = -3690, .top = 3,
      .orbit = { { 108, 195, 50 }, { 76, 178, 44 } }, .hour = 8.6f, .weather = 0.20f },
    // sunset on the Hoher Hahn
    { { -3240, 755, 15, 284, -1 }, { -3262, 750, 20, 256, -1 }, 17.8f, 0.35f },
    { .name = { "Schwarzenberg from the north", "Schwarzenberg von Norden" },
      .x = -2063, .z = -524, .top = 6,
      .orbit = { { -20, 240, 72 }, { 12, 225, 66 } }, .hour = 17.5f, .weather = 0.25f },
    // flowers on a pasture
    { { -60, -3940, 1.5f, 335, 3 }, { -64, -3944, 1.4f, 357, 3 }, 16.0f, 0.25f },
    { .name = { "The church of Beierfeld", "Die Kirche von Beierfeld" },
      .x = -1975, .z = -2414, .top = 4,
      .orbit = { { 222, 170, 54 }, { 194, 160, 50 } }, .hour = 16.0f, .weather = 0.20f },
    // morning fog between the hills east of Schwarzenberg
    { { -260, -400, 62, 278, -7 }, { -330, -410, 58, 250, -7 }, 7.0f, 0.3f, 0.35f },
    { .name = { "Schwarzenberg at night", "Schwarzenberg bei Nacht" },
      .x = -2150, .z = -541, .top = 28,
      .orbit = { { 266, 225, 50 }, { 242, 205, 44 } }, .hour = 23.0f, .weather = 0.25f },
    { .name = { "The Ottenstein", "Der Ottenstein" },
      .x = -1985, .z = -690, .top = -6,
      .orbit = { { 212, 98, 10 }, { 176, 82, 5 } }, .hour = 9.5f, .weather = 0.20f },
    // rays of light in the forest on the Katzenstein
    { { 4727, 4908, 1.7f, 88, 8 }, { 4730, 4909, 1.8f, 120, 7 }, 8.0f, 0.1f, 0.7f },
    { .name = { "Hammer Erla, an iron works", "Das Hammerwerk Erla" },
      .x = -2170, .z = 935, .top = 2,
      .orbit = { { 256, 160, 64 }, { 286, 150, 60 } }, .hour = 14.5f, .weather = 0.20f },
    // the last fields before the forest
    { { 4290, -4676, 44, 234, -9 }, { 4245, -4655, 40, 208, -8 }, 10.0f, 0.3f },
    { .name = { "The monastery and the town of Grünhain", "Kloster und Stadt Grünhain" },
      .x = -805, .z = -3884, .top = 4,
      .orbit = { { 112, 480, 140 }, { 88, 455, 132 } }, .hour = 9.1f, .weather = 0.20f },
    // old forest on a slope
    { { 4065, 4216, 1.7f, 32, 5 }, { 4062, 4212, 1.7f, 8, 6 }, 9.0f, 0.25f },
    // Orion and Sirius before the end of the night
    { { 1036, -5032, 40, 118, 14 }, { 1010, -5010, 44, 142, 16 }, 3.6f, 0.15f },
    { .name = { "The church of Lauter", "Die Kirche von Lauter" },
      .x = -4747, .z = -2523, .top = 4,
      .orbit = { { 136, 170, 54 }, { 166, 160, 50 } }, .hour = 9.5f, .weather = 0.20f },
    // sunrise behind the Scheibenberg
    { { 3560, -730, 30, 66, 0 }, { 3625, -690, 32, 92, 0 }, 5.9f, 0.3f },
    { .name = { "The smelter at the salt road", "Die Schmelzhütte an der Salzstraße" },
      .x = 302, .z = -4146, .top = 2,
      .orbit = { { 182, 165, 66 }, { 212, 155, 62 } }, .hour = 14.5f, .weather = 0.20f },
    // cleared land where the forest grows back
    { { -414, -3422, 1.7f, 12, 4 }, { -410, -3426, 1.7f, 34, 4 }, 9.0f, 0.25f },
    { .name = { "Breitenbrunn, high in the forest", "Breitenbrunn, hoch oben im Wald" },
      .x = -3010, .z = 4440, .top = 4,
      .orbit = { { 284, 230, 80 }, { 312, 215, 74 } }, .hour = 16.0f, .weather = 0.20f },
    // a cloudy day
    { { -1400, 1690, 32, 188, -5 }, { -1420, 1740, 28, 214, -5 }, 14.0f, 0.9f },
    { .name = { "The castle farm and Schwarzenberg", "Das Vorwerk und Schwarzenberg" },
      .x = -1609, .z = -271, .top = 5,
      .orbit = { { 112, 260, 78 }, { 88, 245, 72 } }, .hour = 9.0f, .weather = 0.25f },
    // the Schwarzwasser in the light of the moon
    { { -2143, -1368, 10, 270, -6 }, { -2145, -1382, 9, 288, -5 }, 1.5f, 0.3f },
    // a glade
    { { 2133, 1547, 1.7f, 34, 3 }, { 2137, 1543, 1.7f, 10, 3 }, 9.0f, 0.25f },
    { .name = { "Mines at the Fürstenberg", "Bergwerke am Fürstenberg" },
      .x = -37, .z = -1821, .top = 2,
      .orbit = { { 170, 185, 66 }, { 200, 175, 62 } }, .hour = 14.5f, .weather = 0.30f },
    // down into the valley, morning
    { { -210, 2230, 42, 6, -6 }, { -190, 2170, 38, 34, -6 }, 8.6f, 0.3f },
    { .name = { "Grünstädtel and its chapel", "Grünstädtel und seine Kapelle" },
      .x = -600, .z = 219, .top = 4,
      .orbit = { { 196, 170, 54 }, { 168, 160, 50 } }, .hour = 13.5f, .weather = 0.20f },
    // single trees on the Spiegelwald
    { { -1716, -3690, 9, 214, -3 }, { -1708, -3696, 10, 188, -3 }, 10.0f, 0.4f },
    { .name = { "The Teufelstein, high above the river", "Der Teufelstein, hoch über dem Fluss" },
      .x = -3462, .z = -2795, .top = -10,
      .orbit = { { 125, 112, 24 }, { 158, 94, 16 } }, .hour = 10.5f, .weather = 0.25f },
    // the valleys are full of mist, dawn
    { { 350, 1550, 200, 316, -10 }, { 430, 1420, 195, 344, -10 }, 5.5f, 0.3f },
    { .name = { "The Totenstein", "Der Totenstein" },
      .x = -2200, .z = -795, .top = -8,
      .orbit = { { 78, 108, 20 }, { 112, 90, 11 } }, .hour = 9.0f, .weather = 0.20f },
};

static struct {
    // DARKEN: the view of the player fades to black, WAIT: black, until everything is there
    enum { OFF, DARKEN, WAIT, MOVE } phase;
    float delay, idle, time;
    int shot, next_shot;
} state;

void attract_init(float delay) {
    state.delay = delay;
}

static void begin_shot(int shot) {
    state.phase = WAIT;
    state.time = 0.0f;
    state.shot = shot % COUNTOF(shots);
    state.next_shot = state.shot + 1;
}

void attract_begin(bool fade) {
    if (fade) {
        state.phase = DARKEN;
        state.time = 0.0f;
    } else {
        begin_shot(state.next_shot);
    }
}

void attract_start(float view) {
    const float index = vm_clamp(view - 1.0f, 0.0f, (float)COUNTOF(shots) - 0.01f);
    begin_shot((int)index);
    state.phase = MOVE;
    state.time = (index - floorf(index)) * SHOT_TIME;
}

bool attract_input(void) {
    const bool was_active = state.phase != OFF;
    state.phase = OFF;
    state.idle = 0.0f;
    return was_active;
}

void attract_update(float dt, int missing, bool is_silent) {
    state.time += dt;
    // the end of the phase, if the next view follows
    const float wait = is_silent ? 0.0f : MAX_SILENCE;
    switch (state.phase) {
        case OFF:
            state.idle += dt;
            if (state.delay > 0.0f && state.idle > state.delay) {
                attract_begin(true);
            }
            break;
        case DARKEN:
            if (state.time > FADE_TIME + wait) {
                begin_shot(state.next_shot);
            }
            break;
        case WAIT:
            // `missing` is still the one of the previous view in the first frame
            if ((state.time > 0.1f && missing == 0) || state.time > MAX_WAIT) {
                state.phase = MOVE;
                state.time = 0.0f;
            }
            break;
        case MOVE:
            if (state.time > SHOT_TIME + wait) {
                begin_shot(state.next_shot);
            }
            break;
    }
}

bool attract_active(void) {
    return state.phase != OFF;
}

float attract_fade(void) {
    switch (state.phase) {
        case DARKEN: return sat(state.time / FADE_TIME);
        case WAIT: return 1.0f;
        case MOVE: return 1.0f - sat(fminf(state.time, SHOT_TIME - state.time) / FADE_TIME);
        default: return 0.0f;
    }
}

static camera_t landmark_view(const shot_t* shot, float t) {
    const orbit_t *a = &shot->orbit[0], *b = &shot->orbit[1];
    const float angle = vm_radians(mix(a->angle, b->angle, t));
    const float dist = mix(a->dist, b->dist, t), height = mix(a->height, b->height, t);
    return (camera_t){
        .eye = vec3(
            shot->x + dist * sinf(angle), ground_height(shot->x, shot->z) + height, shot->z - dist * cosf(angle)
        ),
        .yaw = angle + VECMATH_PI,
        .pitch = -atan2f(height - shot->top, dist),
        .day = shot->day,
        .hour = shot->hour,
        .weather = shot->weather,
        .fog = shot->fog,
        .name = shot->name[lang_get()],
    };
}

// 't' is 0 at the start and 1 at the end
static camera_t shot_view(const shot_t* shot, float t) {
    if (shot->name[0]) {
        return landmark_view(shot, t);
    }
    const pose_t* a = &shot->from;
    const pose_t* b = &shot->to;
    // the short way, also across north
    const float turn = wrap_angle(vm_radians(b->yaw - a->yaw));
    // doesn't follow the ground in between, that would shake the camera
    const float ya = ground_height(a->x, a->z) + a->height, yb = ground_height(b->x, b->z) + b->height;
    return (camera_t){
        .eye = vec3(mix(a->x, b->x, t), mix(ya, yb, t), mix(a->z, b->z, t)),
        .yaw = vm_radians(a->yaw) + t * turn,
        .pitch = vm_radians(mix(a->pitch, b->pitch, t)),
        .day = shot->day,
        .hour = shot->hour,
        .weather = shot->weather,
        .fog = shot->fog,
    };
}

bool attract_view(camera_t* view) {
    if (state.phase != WAIT && state.phase != MOVE) {
        return false;
    }
    *view = shot_view(&shots[state.shot], state.phase == MOVE ? sat(state.time / SHOT_TIME) : 0.0f);
    return true;
}

bool attract_middle(camera_t* view) {
    if (state.phase != MOVE) {
        return false;
    }
    *view = shot_view(&shots[state.shot], 0.5f);
    return true;
}
