// LLM maintained
#include "app/player.h"
#include "world/world.h"
#include "world/ground.h"
#include "buildings/collision.h"
#include "vegetation/vegetation.h"

#define EYE_HEIGHT (1.70f)
// much faster than in reality, otherwise the way to the next village is too long
#define WALK_SPEED (7.5f)
#define RUN_SPEED (15.0f)
#define FLY_SPEED (22.0f)
#define FLY_FAST (160.0f)
#define JUMP_SPEED (4.6f)
#define GRAVITY (11.0f)
#define MAX_PITCH (1.5f)
#define RADIUS (0.35f)
#define BORDER (WORLD_HALF - 50.0f)

// the next position which isn't inside of a building
static vec2_t free_place(float x, float z) {
    for (int i = 0; i < 400; i++) {
        const float a = (float)i * 2.4f, r = 1.2f * sqrtf((float)i);
        vec3_t pos = vec3(x + r * cosf(a), 0.0f, z + r * sinf(a));
        pos.y = ground_height(pos.x, pos.z);
        if (collision_push(&pos, RADIUS)) {
            return vec2(pos.x, pos.z);
        }
    }
    return vec2(x, z);
}

void player_place(player_t* p, float x, float z, float height) {
    const vec2_t place = height > 0.0f ? vec2(x, z) : free_place(x, z);
    p->pos = vec3(place.x, collision_floor(place.x, place.y, 1e6f) + height, place.y);
    p->vel = vec3(0, 0, 0);
    p->eye = p->pos.y + EYE_HEIGHT;
}

static void fly(player_t* p, const input_state_t* in, float dt) {
    const float speed = p->speed * (in->run ? FLY_FAST : FLY_SPEED);
    const vec3_t fwd = vec3(sinf(p->yaw) * cosf(p->pitch), sinf(p->pitch), -cosf(p->yaw) * cosf(p->pitch));
    const vec3_t right = vec3(cosf(p->yaw), 0.0f, sinf(p->yaw));
    vec3_t want = mad3(vm_mul(fwd, in->move.y * speed), right, in->move.x * speed);
    want.y += in->up * speed;
    p->vel = vm_lerp(p->vel, want, dampf(6.0f, dt));
    p->pos = mad3(p->pos, p->vel, dt);
    p->pos.y = fmaxf(p->pos.y, ground_height(p->pos.x, p->pos.z) - EYE_HEIGHT + 0.5f);
    p->eye = p->pos.y + EYE_HEIGHT;
    p->on_ground = false;
}

static void walk(player_t* p, const input_state_t* in, float dt) {
    const ground_info_t ground = ground_info(p->pos.x, p->pos.z);
    const vec3_t n = ground_normal(p->pos.x, p->pos.z, 0.4f);
    const vec2_t dir = vec2(
        sinf(p->yaw) * in->move.y + cosf(p->yaw) * in->move.x,
        -cosf(p->yaw) * in->move.y + sinf(p->yaw) * in->move.x
    );
    // climbing is slower, but not the short banks of a stream, or a bridge above them
    const bool flat = ground.stream < 2.5f || p->pos.y > ground.height + 0.1f;
    const float climb = flat ? 0.0f : -(n.x * dir.x + n.z * dir.y);
    float speed = p->speed * (in->run ? RUN_SPEED : WALK_SPEED);
    speed *= 1.0f - 0.75f * smooth(0.25f, 0.75f, climb);
    const float len = fmaxf(1.0f, vm_length(dir));
    const float grip = dampf(p->on_ground ? 12.0f : 1.5f, dt);
    p->vel.x = mix(p->vel.x, dir.x / len * speed, grip);
    p->vel.z = mix(p->vel.z, dir.y / len * speed, grip);
    if (in->jump && p->on_ground) {
        p->vel.y = JUMP_SPEED;
        p->on_ground = false;
    }
    p->vel.y -= GRAVITY * dt;
    vec3_t pos = mad3(p->pos, p->vel, dt);
    vegetation_push(&pos, RADIUS);
    if (!collision_push(&pos, RADIUS)) {
        pos.x = p->pos.x;
        pos.z = p->pos.z;
    }
    pos.x = vm_clamp(pos.x, -BORDER, BORDER);
    pos.z = vm_clamp(pos.z, -BORDER, BORDER);
    const float floor_y = collision_floor(pos.x, pos.z, p->pos.y + 0.6f);
    // stay on the ground when walking downhill
    const bool stick = p->on_ground && p->vel.y <= 0.0f && pos.y - floor_y < 0.5f;
    if (pos.y <= floor_y || stick) {
        pos.y = floor_y;
        p->vel.y = 0.0f;
        p->on_ground = true;
    } else {
        p->on_ground = false;
    }
    const float dist = vm_distance(vec2(pos.x, pos.z), vec2(p->pos.x, p->pos.z));
    p->pos = pos;
    p->stride += dist * (in->run ? 1.2f : 1.9f);
    p->bob = mix(p->bob, p->on_ground ? sat(dist / fmaxf(dt, 1e-4f) / RUN_SPEED * 2.0f) : 0.0f, dampf(6.0f, dt));
    p->eye = mix(p->eye, p->pos.y + EYE_HEIGHT, dampf(14.0f, dt));
}

void player_toggle_fly(player_t* p) {
    p->fly = !p->fly;
    if (!p->fly) {
        // could be above or inside of a building
        const vec2_t place = free_place(p->pos.x, p->pos.z);
        p->pos.x = place.x;
        p->pos.z = place.y;
        p->pos.y = fmaxf(p->pos.y, ground_height(place.x, place.y));
    }
}

void player_update(player_t* p, const input_state_t* in, float dt) {
    p->yaw = wrap_angle(p->yaw + in->look.x);
    p->pitch = vm_clamp(p->pitch + in->look.y, -MAX_PITCH, MAX_PITCH);
    if (p->fly) {
        fly(p, in, dt);
    } else {
        walk(p, in, dt);
    }
}

vec3_t player_eye(const player_t* p) {
    const float bob = p->fly ? 0.0f : p->bob;
    return vec3(
        p->pos.x + cosf(p->yaw) * 0.018f * bob * sinf(0.5f * p->stride),
        p->eye + 0.030f * bob * sinf(p->stride),
        p->pos.z + sinf(p->yaw) * 0.018f * bob * sinf(0.5f * p->stride)
    );
}
