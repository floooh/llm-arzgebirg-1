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
    // pines
    { { -2247, -4191, 1.7f, 8, 3 }, { -2246, -4197, 1.7f, 32, 2 }, 17.0f, 0.3f },
    // from the Schatzenstein to the south-west
    { { 1036, -5032, 60, 250, -6 }, { 990, -5000, 56, 218, -6 }, 17.6f, 0.3f },
    // sunset on the Hoher Hahn
    { { -3240, 755, 15, 284, -1 }, { -3262, 750, 20, 256, -1 }, 18.3f, 0.35f },
};

static struct {
    // DARKEN: the view of the player fades to black, WAIT: black, until everything is there
    enum { OFF, DARKEN, WAIT, MOVE } phase;
    float delay, idle, time;
    int shot, next_shot;
} state;

void attract_init(float first_delay, float delay) {
    state.delay = delay;
    state.idle = delay - first_delay;
}

static void begin_shot(int shot) {
    state.phase = WAIT;
    state.time = 0.0f;
    state.shot = shot % COUNTOF(shots);
    state.next_shot = state.shot + 1;
}

void attract_begin(void) {
    state.phase = DARKEN;
    state.time = 0.0f;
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
                attract_begin();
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

bool attract_view(attract_view_t* view) {
    if (state.phase != WAIT && state.phase != MOVE) {
        return false;
    }
    const shot_t* shot = &shots[state.shot];
    const pose_t* a = &shot->from;
    const pose_t* b = &shot->to;
    const float t = state.phase == MOVE ? state.time / SHOT_TIME : 0.0f;
    // doesn't follow the ground in between, that would shake the camera
    const float ya = ground_height(a->x, a->z) + a->height, yb = ground_height(b->x, b->z) + b->height;
    *view = (attract_view_t){
        .eye = vec3(mix(a->x, b->x, t), mix(ya, yb, t), mix(a->z, b->z, t)),
        .yaw = vm_radians(mix(a->yaw, b->yaw, t)),
        .pitch = vm_radians(mix(a->pitch, b->pitch, t)),
        .hour = shot->hour,
        .weather = shot->weather,
    };
    return true;
}
