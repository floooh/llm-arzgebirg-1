// LLM maintained
#include "text/text.h"

static struct {
    lang_t lang;
} state;

lang_t text_lang(void) {
    return state.lang;
}

void text_set_lang(lang_t lang) {
    state.lang = lang;
}

const char* text_tr(const char* en, const char* de) {
    return state.lang == LANG_DE ? de : en;
}
