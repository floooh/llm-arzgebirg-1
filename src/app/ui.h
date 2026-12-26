// LLM maintained
#pragma once
// The debug UI of miriquidi-ui: windows for changing parameters, a map, and the debug windows of the sokol headers. In
// the normal version, all functions are empty.
#include "sokol_app.h"
#include "app/player.h"
#include "app/settings.h"

typedef struct {
    settings_t* settings;
    player_t* player;
    float frame_ms;
} ui_context_t;

// what the user wants to do
typedef struct {
    int place;              // go to this place, or -1
    bool teleport;
    vec2_t pos;
} ui_request_t;

#if defined(MIRIQUIDI_UI)
#define UI_ENABLED (true)
void ui_init(void);
// returns true if the event was for the UI
bool ui_event(const sapp_event* ev);
// must be called outside of a render pass
ui_request_t ui_update(const ui_context_t* ctx);
void ui_draw(void);
// height of the menu in pixels
float ui_top(void);
void ui_shutdown(void);
#else
#define UI_ENABLED (false)
static inline void ui_init(void) { }
static inline bool ui_event(const sapp_event* ev) { (void)ev; return false; }
static inline ui_request_t ui_update(const ui_context_t* ctx) { (void)ctx; return (ui_request_t){ .place = -1 }; }
static inline void ui_draw(void) { }
static inline float ui_top(void) { return 0.0f; }
static inline void ui_shutdown(void) { }
#endif
