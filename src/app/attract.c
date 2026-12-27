// LLM maintained
#include "app/attract.h"
#include "world/ground.h"

#define SHOT_TIME (18.0f)
#define FADE_TIME (1.5f)
#define MAX_WAIT (3.0f)         // for missing trees and houses

typedef struct {
    float x, z, height;         // height above the ground
    float yaw, pitch;           // degrees
} pose_t;

typedef struct {
    pose_t from, to;
    float hour, weather;
} shot_t;

// far and near views alternate, without rivers and houses at close range
static const shot_t shots[] = {
    // over the forest to a village and its fields, morning, the sun is behind the camera
    { { 3000, -2000, 110, 238, -8 }, { 2920, -1920, 105, 270, -8 }, 7.0f, 0.25f },
    // sideways between the trees
    { { 3051, -4303, 1.7f, 114, 4 }, { 3049, -4297.5f, 1.7f, 104, 4 }, 15.7f, 0.1f },
    // from the Scheibenberg to the west, evening
    { { 5047, -453, 30, 272, -5 }, { 4990, -450, 34, 242, -4 }, 17.9f, 0.25f },
    // a clearing
    { { -1338, -4720, 1.7f, 45, 2 }, { -1332, -4724, 1.9f, 74, 3 }, 10.0f, 0.4f },
    // mist in the valleys at the end of the night, above the Hoher Hahn
    { { -3240, 755, 320, 26, -7 }, { -3190, 660, 320, 54, -7 }, 4.2f, 0.3f },
    // a pasture in the evening
    { { -2236, -4172, 1.7f, 8, 3 }, { -2235, -4178, 1.7f, 32, 2 }, 17.0f, 0.3f },
    // from the Schatzenstein to the south-west
    { { 1036, -5032, 60, 250, -6 }, { 990, -5000, 56, 218, -6 }, 17.6f, 0.3f },
    // sunset on the Hoher Hahn
    { { -3240, 755, 15, 284, -1 }, { -3262, 750, 20, 256, -1 }, 18.3f, 0.35f },
    // flowers on a pasture
    { { -60, -3940, 1.5f, 335, 3 }, { -64, -3944, 1.4f, 357, 3 }, 16.5f, 0.25f },
    // morning mist between the hills east of Schwarzenberg
    { { -260, -400, 62, 278, -7 }, { -330, -410, 58, 250, -7 }, 6.5f, 0.3f },
    // firs
    { { 2993, 3887, 1.7f, 8, 4 }, { 2990, 3883, 1.7f, 32, 4 }, 9.0f, 0.25f },
    // the last fields before the forest
    { { 4290, -4676, 30, 234, -6 }, { 4245, -4655, 24, 208, -5 }, 10.0f, 0.3f },
    // old forest on a slope
    { { 4065, 4216, 1.7f, 32, 5 }, { 4062, 4212, 1.7f, 8, 6 }, 9.0f, 0.25f },
    // sunrise behind the Scheibenberg
    { { 3560, -730, 30, 66, 0 }, { 3625, -690, 32, 92, 0 }, 5.4f, 0.3f },
    // birches
    { { -420, -3420, 1.7f, 8, 4 }, { -416, -3424, 1.7f, 30, 4 }, 9.0f, 0.25f },
    // a cloudy day
    { { -1400, 1690, 32, 188, -5 }, { -1420, 1740, 28, 214, -5 }, 14.0f, 0.9f },
    // a glade
    { { 2133, 1547, 1.7f, 34, 3 }, { 2137, 1543, 1.7f, 10, 3 }, 9.0f, 0.25f },
    // down into the valley, morning
    { { -210, 2230, 42, 6, -6 }, { -190, 2170, 38, 34, -6 }, 8.0f, 0.3f },
    // single trees on the Spiegelwald
    { { -1716, -3690, 9, 214, -3 }, { -1708, -3696, 10, 188, -3 }, 10.0f, 0.4f },
    // the valleys are full of mist, dawn
    { { 350, 1550, 200, 316, -10 }, { 430, 1420, 195, 344, -10 }, 5.0f, 0.3f },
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

void attract_update(float dt, int missing) {
    state.time += dt;
    switch (state.phase) {
        case OFF:
            state.idle += dt;
            if (state.delay > 0.0f && state.idle > state.delay) {
                attract_begin(true);
            }
            break;
        case DARKEN:
            if (state.time > FADE_TIME) {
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
            if (state.time > SHOT_TIME) {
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

// 't' is 0 at the start and 1 at the end
static attract_view_t shot_view(const shot_t* shot, float t) {
    const pose_t* a = &shot->from;
    const pose_t* b = &shot->to;
    // doesn't follow the ground in between, that would shake the camera
    const float ya = ground_height(a->x, a->z) + a->height, yb = ground_height(b->x, b->z) + b->height;
    return (attract_view_t){
        .eye = vec3(mix(a->x, b->x, t), mix(ya, yb, t), mix(a->z, b->z, t)),
        .yaw = vm_radians(mix(a->yaw, b->yaw, t)),
        .pitch = vm_radians(mix(a->pitch, b->pitch, t)),
        .hour = shot->hour,
        .weather = shot->weather,
    };
}

bool attract_view(attract_view_t* view) {
    if (state.phase != WAIT && state.phase != MOVE) {
        return false;
    }
    *view = shot_view(&shots[state.shot], state.phase == MOVE ? state.time / SHOT_TIME : 0.0f);
    return true;
}

bool attract_middle(attract_view_t* view) {
    if (state.phase != MOVE) {
        return false;
    }
    *view = shot_view(&shots[state.shot], 0.5f);
    return true;
}
