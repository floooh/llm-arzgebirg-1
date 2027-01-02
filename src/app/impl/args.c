// LLM maintained
#include <string.h>
#include "sokol_args.h"
#include "app/args.h"
#include "base/parse.h"

// A link can contain any number. These ones always fit into an int, also after a multiplication.
#define MAX_VALUE (1e6f)

static arg_number_t parse_number(const char* name) {
    const float value = vm_clamp(parse_float(sargs_value(name)), -MAX_VALUE, MAX_VALUE);
    return (arg_number_t){ .is_set = sargs_exists(name), .value = value };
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
        .fov = parse_number("fov"),
        .hour = parse_number("hour"),
        .day = parse_number("day"),
        .weather = parse_number("weather"),
        .fog = parse_number("fog"),
        .fly = parse_number("fly"),
        .scale = parse_number("scale"),
        .quality = parse_number("quality"),
        .frames = parse_number("frames"),
        .map = parse_number("map"),
        .attract = parse_number("attract"),
        .sound = parse_number("sound"),
        .no_hud = 0 == strcmp(sargs_value("hud"), "off"),
        .stats = sargs_boolean("stats"),
        .walk = sargs_boolean("walk"),
        .debug = sargs_boolean("debug"),
        .touch = sargs_boolean("touch"),
    };
}
