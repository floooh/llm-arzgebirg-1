// LLM maintained
#include "player/input.h"

#define LOOK_SPEED (0.0022f)
#define TOUCH_LOOK_SPEED (0.005f)
#define STICK_RADIUS (60.0f)

static struct {
    bool keys[SAPP_MAX_KEYCODES];
    bool dragging;
    vec2_t look;
    // the left half of a touch screen moves, the right half looks around
    struct { bool active; uintptr_t id; float x, y, start_x, start_y; } touch[2];
} state;

static void touch_event(const sapp_event* ev) {
    const float scale = sapp_dpi_scale();
    for (int i = 0; i < ev->num_touches; i++) {
        const sapp_touchpoint* p = &ev->touches[i];
        if (!p->changed) {
            continue;
        }
        for (int k = 0; k < 2; k++) {
            if (ev->type == SAPP_EVENTTYPE_TOUCHES_BEGAN) {
                const bool left = p->pos_x < 0.4f * sapp_widthf();
                if (!state.touch[k].active && left == (k == 0)) {
                    state.touch[k].active = true;
                    state.touch[k].id = p->identifier;
                    state.touch[k].x = state.touch[k].start_x = p->pos_x;
                    state.touch[k].y = state.touch[k].start_y = p->pos_y;
                }
            } else if (state.touch[k].active && state.touch[k].id == p->identifier) {
                if (ev->type != SAPP_EVENTTYPE_TOUCHES_MOVED) {
                    state.touch[k].active = false;
                    continue;
                }
                if (k == 1) {
                    state.look.x += (p->pos_x - state.touch[k].x) / scale * TOUCH_LOOK_SPEED;
                    state.look.y -= (p->pos_y - state.touch[k].y) / scale * TOUCH_LOOK_SPEED;
                }
                state.touch[k].x = p->pos_x;
                state.touch[k].y = p->pos_y;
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

input_state_t input_state(void) {
    input_state_t res = {
        .move = {
            key_axis(SAPP_KEYCODE_A, SAPP_KEYCODE_LEFT, SAPP_KEYCODE_D, SAPP_KEYCODE_RIGHT),
            key_axis(SAPP_KEYCODE_S, SAPP_KEYCODE_DOWN, SAPP_KEYCODE_W, SAPP_KEYCODE_UP),
        },
        .up = key_axis(SAPP_KEYCODE_Q, SAPP_KEYCODE_Q, SAPP_KEYCODE_E, SAPP_KEYCODE_SPACE),
        .look = state.look,
        .run = state.keys[SAPP_KEYCODE_LEFT_SHIFT] || state.keys[SAPP_KEYCODE_RIGHT_SHIFT],
        .jump = state.keys[SAPP_KEYCODE_SPACE],
    };
    if (state.touch[0].active) {
        const float r = STICK_RADIUS * sapp_dpi_scale();
        res.move.x = vm_clamp((state.touch[0].x - state.touch[0].start_x) / r, -1.0f, 1.0f);
        res.move.y = vm_clamp((state.touch[0].start_y - state.touch[0].y) / r, -1.0f, 1.0f);
        res.run = res.move.y > 0.95f;
    }
    state.look = vec2(0, 0);
    return res;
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
