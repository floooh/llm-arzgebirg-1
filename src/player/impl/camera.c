// LLM maintained
#include "player/camera.h"
#include "player/attract.h"
#include "collision/collision.h"
#include "world/ground.h"
#include "world/landcover.h"

#define FOREST_ADAPTATION (1.25f)   // how much brighter a dark forest looks after a while

static struct {
    camera_t camera;
    float adaptation;
} state;

// The eye needs a moment to see something in a dark forest.
static void update_adaptation(float dt, float fade) {
    const vec3_t eye = state.camera.eye;
    float forest = 0.0f;
    for (int i = 0; i < 9; i++) {
        const float r = 11.0f;
        forest += landcover_forest(eye.x + r * (float)(i % 3 - 1), eye.z + r * (float)(i / 3 - 1)) / 9.0f;
    }
    // not above the trees
    forest *= smooth(16.0f, 7.0f, eye.y - ground_height(eye.x, eye.z));
    const float to = mix(1.0f, FOREST_ADAPTATION, smooth(0.45f, 0.95f, forest));
    const bool now = state.adaptation == 0.0f || fade > 0.9f;
    state.adaptation = now ? to : mix(state.adaptation, to, 1.0f - expf(-1.6f * dt));
}

void camera_update(const player_t* p, const settings_t* s, float dt, float fade) {
    if (!attract_view(&state.camera)) {
        state.camera = (camera_t){
            .eye = player_eye(p),
            .yaw = p->yaw,
            .pitch = p->pitch,
            .day = s->day,
            .hour = s->hour,
            .weather = s->weather,
            .fog = s->fog,
        };
    }
    update_adaptation(dt, fade);
}

const camera_t* camera_get(void) {
    return &state.camera;
}

float camera_clearance(void) {
    const vec3_t eye = state.camera.eye;
    // on a slope, the ground is closer than the height
    const float height = (eye.y - ground_height(eye.x, eye.z)) * ground_normal(eye.x, eye.z, 1.0f).y;
    return fmaxf(fminf(height, collision_distance(eye)), 0.0f);
}

float camera_adaptation(void) {
    return state.adaptation;
}
