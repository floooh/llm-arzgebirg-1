// LLM maintained
#pragma once
// Numbers from text.

// Decimal numbers like -12.5, everything after the number is ignored. atof() would add about 8 KB (gzipped) to the web
// version.
static inline float parse_float(const char* s) {
    const float sign = *s == '-' ? -1.0f : 1.0f;
    if (*s == '-' || *s == '+') {
        s++;
    }
    float value = 0, scale = 1;
    for (; *s >= '0' && *s <= '9'; s++) {
        value = value * 10.0f + (float)(*s - '0');
    }
    if (*s == '.') {
        for (s++; *s >= '0' && *s <= '9'; s++) {
            scale *= 0.1f;
            value += (float)(*s - '0') * scale;
        }
    }
    return sign * value;
}
