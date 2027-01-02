// LLM maintained
#include "sound/impl/space.h"

#define MAX_PAN (0.85f)     // one ear also hears a bit of what is on the other side
#define NEAR_DIST (3.0f)    // closer sounds move to the middle, they'd jump from one side to the other otherwise

direction_t space_direction(vec3_t eye, float yaw, vec3_t pos) {
    const vec3_t d = vm_sub(pos, eye);
    const float flat = fmaxf(sqrtf(d.x * d.x + d.z * d.z), 1e-3f), dist = vm_length(d);
    // yaw 0 looks to the north, which is -z
    const float side = (d.x * cosf(yaw) + d.z * sinf(yaw)) / flat;
    const float front = (d.x * sinf(yaw) - d.z * cosf(yaw)) / flat;
    const float pan = MAX_PAN * side * flat / (dist + NEAR_DIST);
    const float angle = 0.25f * VECMATH_PI * (1.0f + pan);
    return (direction_t){
        .pan = { .left = cosf(angle), .right = sinf(angle) },
        .front = front,
        .distance = dist,
    };
}

float space_cutoff(const direction_t* d) {
    const float behind = 0.5f - 0.5f * d->front;
    return 20000.0f / (1.0f + d->distance / 55.0f) * (1.0f - 0.35f * behind);
}
