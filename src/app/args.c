// LLM maintained
#include <string.h>
#include "sokol_args.h"
#include "app/args.h"

// NOTE: atof() would add about 8 KB (gzipped) to the web version
static float parse_float(const char* s) {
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

static arg_number_t parse_number(const char* name) {
    return (arg_number_t){ .is_set = sargs_exists(name), .value = parse_float(sargs_value(name)) };
}

args_t args_parse(int argc, char* argv[]) {
    sargs_setup(&(sargs_desc){ .argc = argc, .argv = argv });
    return (args_t){
        .place = sargs_value("place"),
        .lang = sargs_value("lang"),
        .shot = sargs_value("shot"),
        .x = parse_number("x"),
        .z = parse_number("z"),
        .yaw = parse_number("yaw"),
        .pitch = parse_number("pitch"),
        .hour = parse_number("hour"),
        .day = parse_number("day"),
        .weather = parse_number("weather"),
        .fly = parse_number("fly"),
        .scale = parse_number("scale"),
        .quality = parse_number("quality"),
        .frames = parse_number("frames"),
        .map = parse_number("map"),
        .attract = parse_number("attract"),
        .no_hud = 0 == strcmp(sargs_value("hud"), "off"),
        .stats = sargs_boolean("stats"),
        .walk = sargs_boolean("walk"),
    };
}
