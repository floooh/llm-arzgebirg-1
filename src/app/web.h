// LLM maintained
#pragma once
// The differences between the native version and the web page, see web/shell.html.

#if defined(__EMSCRIPTEN__)
#define IS_WEB (true)
#else
#define IS_WEB (false)
#endif
// Size of the buttons for sound and fullscreen in the upper right corner of the web page, with their margin.
#define WEB_BUTTONS_WIDTH (IS_WEB ? 90.0f : 0.0f)
#define WEB_BUTTONS_HEIGHT (IS_WEB ? 50.0f : 0.0f)
