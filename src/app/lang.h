// LLM maintained
#pragma once
// The language of the map and of all other text for the player. Only the debug UI and the loading screen are always in
// English.

// this is also the order of translated texts in tables
typedef enum { LANG_EN, LANG_DE, NUM_LANGS } lang_t;

lang_t lang_get(void);
void lang_set(lang_t lang);
// chooses one of the two texts
const char* tr(const char* en, const char* de);
