// LLM maintained
#include "text/lang.h"

static struct {
    lang_t lang;
} state;

lang_t lang_get(void) {
    return state.lang;
}

void lang_set(lang_t lang) {
    state.lang = lang;
}

const char* tr(const char* en, const char* de) {
    return state.lang == LANG_DE ? de : en;
}
