// LLM maintained
#pragma once
// The differences between the native version and the web page, see web/shell.html.

#if defined(__EMSCRIPTEN__)
#define IS_WEB (true)
#else
#define IS_WEB (false)
#endif
// size of the fullscreen button in the upper right corner of the web page, with its margin
#define WEB_BUTTON_SIZE (IS_WEB ? 50.0f : 0.0f)
