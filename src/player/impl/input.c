// LLM maintained
#include "player/input.h"

#define LOOK_SPEED (0.0022f)
#define TOUCH_LOOK_SPEED (0.005f)
#define TURN_SPEED (1.6f)           // with the keys, in radians per second

static struct {
    bool keys[SAPP_MAX_KEYCODES];
    bool dragging;
    vec2_t look;
    float turn;                     // current speed with the keys, -1 to 1
    struct { input_stick_t stick; uintptr_t finger; } sticks[INPUT_NUM_STICKS];
} state;

static void move_finger(input_stick_id_t id, vec2_t pos) {
    input_stick_t* s = &state.sticks[id].stick;
    const float scale = sapp_dpi_scale(), radius = INPUT_STICK_RADIUS * scale;
    if (id == INPUT_STICK_LOOK) {
        state.look.x += (pos.x - s->pos.x) / scale * TOUCH_LOOK_SPEED;
        state.look.y -= (pos.y - s->pos.y) / scale * TOUCH_LOOK_SPEED;
        // only the way of the finger matters, so the ring can follow it
        const vec2_t d = vm_sub(pos, s->center);
        const float dist = vm_length(d);
        if (dist > radius) {
            s->center = vm_sub(pos, vm_mul(d, radius / dist));
        }
    }
    s->pos = pos;
}

static void touch_event(const sapp_event* ev) {
    for (int i = 0; i < ev->num_touches; i++) {
        const sapp_touchpoint* p = &ev->touches[i];
        if (!p->changed) {
            continue;
        }
        const vec2_t pos = vec2(p->pos_x, p->pos_y);
        for (input_stick_id_t k = 0; k < INPUT_NUM_STICKS; k++) {
            input_stick_t* s = &state.sticks[k].stick;
            if (ev->type == SAPP_EVENTTYPE_TOUCHES_BEGAN) {
                const bool left = pos.x < 0.4f * sapp_widthf();
                if (!s->active && left == (k == INPUT_STICK_MOVE)) {
                    *s = (input_stick_t){ .active = true, .center = pos, .pos = pos };
                    state.sticks[k].finger = p->identifier;
                }
            } else if (s->active && state.sticks[k].finger == p->identifier) {
                if (ev->type == SAPP_EVENTTYPE_TOUCHES_MOVED) {
                    move_finger(k, pos);
                } else {
                    s->active = false;
                }
            }
        }
    }
}

input_actions_t input_event(const sapp_event* ev) {
    input_actions_t res = { 0 };
    switch (ev->type) {
        case SAPP_EVENTTYPE_KEY_DOWN:
            state.keys[ev->key_code] = true;
            if (ev->key_repeat && ev->key_code != SAPP_KEYCODE_T && ev->key_code != SAPP_KEYCODE_G) {
                break;
            }
            switch (ev->key_code) {
                case SAPP_KEYCODE_C: res.camera_moves = true; break;
                case SAPP_KEYCODE_F: res.toggle_fly = true; break;
                case SAPP_KEYCODE_H: res.toggle_text = true; break;
                case SAPP_KEYCODE_I: res.toggle_stats = true; break;
                case SAPP_KEYCODE_N: res.next_place = true; break;
                case SAPP_KEYCODE_V: res.toggle_debug = true; break;
                case SAPP_KEYCODE_T: res.hours = 0.25f; break;
                case SAPP_KEYCODE_G: res.hours = -0.25f; break;
                case SAPP_KEYCODE_M:
                case SAPP_KEYCODE_TAB: res.toggle_map = true; break;
                case SAPP_KEYCODE_ESCAPE: res.quit = true; break;
                default: break;
            }
            break;
        case SAPP_EVENTTYPE_KEY_UP:
            state.keys[ev->key_code] = false;
            break;
        case SAPP_EVENTTYPE_MOUSE_DOWN:
            state.dragging = true;
            sapp_lock_mouse(true);
            break;
        case SAPP_EVENTTYPE_MOUSE_UP:
            state.dragging = false;
            break;
        case SAPP_EVENTTYPE_MOUSE_MOVE:
            if (sapp_mouse_locked() || state.dragging) {
                state.look.x += ev->mouse_dx * LOOK_SPEED;
                state.look.y -= ev->mouse_dy * LOOK_SPEED;
            }
            break;
        case SAPP_EVENTTYPE_UNFOCUSED:
            for (int i = 0; i < SAPP_MAX_KEYCODES; i++) {
                state.keys[i] = false;
            }
            state.dragging = false;
            break;
        case SAPP_EVENTTYPE_TOUCHES_BEGAN:
        case SAPP_EVENTTYPE_TOUCHES_MOVED:
        case SAPP_EVENTTYPE_TOUCHES_ENDED:
        case SAPP_EVENTTYPE_TOUCHES_CANCELLED:
            touch_event(ev);
            break;
        default:
            break;
    }
    return res;
}

static float key_axis(sapp_keycode neg, sapp_keycode neg2, sapp_keycode pos, sapp_keycode pos2) {
    const float a = state.keys[pos] || state.keys[pos2] ? 1.0f : 0.0f;
    const float b = state.keys[neg] || state.keys[neg2] ? 1.0f : 0.0f;
    return a - b;
}

input_state_t input_state(float dt) {
    const float turn = key_axis(SAPP_KEYCODE_Q, SAPP_KEYCODE_LEFT, SAPP_KEYCODE_E, SAPP_KEYCODE_RIGHT);
    // doesn't start and stop at once
    state.turn = mix(state.turn, turn, dampf(14.0f, dt));
    state.look.x += state.turn * TURN_SPEED * dt;
    input_state_t res = {
        .move = {
            key_axis(SAPP_KEYCODE_A, SAPP_KEYCODE_A, SAPP_KEYCODE_D, SAPP_KEYCODE_D),
            key_axis(SAPP_KEYCODE_S, SAPP_KEYCODE_DOWN, SAPP_KEYCODE_W, SAPP_KEYCODE_UP),
        },
        .look = state.look,
        .run = state.keys[SAPP_KEYCODE_LEFT_SHIFT] || state.keys[SAPP_KEYCODE_RIGHT_SHIFT],
        .jump = state.keys[SAPP_KEYCODE_SPACE],
    };
    const input_stick_t* s = &state.sticks[INPUT_STICK_MOVE].stick;
    if (s->active) {
        const float r = INPUT_STICK_RADIUS * sapp_dpi_scale();
        res.move.x = vm_clamp((s->pos.x - s->center.x) / r, -1.0f, 1.0f);
        res.move.y = vm_clamp((s->center.y - s->pos.y) / r, -1.0f, 1.0f);
        res.run = res.move.y > 0.95f;
    }
    state.look = vec2(0, 0);
    return res;
}

input_stick_t input_stick(input_stick_id_t id) {
    return state.sticks[id].stick;
}

bool input_is_action(const sapp_event* ev) {
    switch (ev->type) {
        case SAPP_EVENTTYPE_KEY_DOWN:
        case SAPP_EVENTTYPE_MOUSE_DOWN:
        case SAPP_EVENTTYPE_MOUSE_SCROLL:
        case SAPP_EVENTTYPE_TOUCHES_BEGAN:
        case SAPP_EVENTTYPE_TOUCHES_MOVED:
            return true;
        case SAPP_EVENTTYPE_MOUSE_MOVE:
            return sapp_mouse_locked();
        default:
            return false;
    }
}
