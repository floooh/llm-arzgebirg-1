// LLM maintained
#pragma once
// Command line args, or URL args in the browser (?place=Raschau&hour=18):
//
//  place=[name]    start at this place, umlauts are written as ae, oe, ue. On the command line, names with spaces need
//                  quotes: "place='Hoher Hahn'" (default: the fire station of today in Bermsgrün)
//  x=, z=          start position in meters, the center of the map is 0,0
//  yaw=, pitch=    view direction in degrees, yaw 0 is north, 90 is east
//  fov=            vertical field of view in degrees, a small one is like a camera with a long lens (default: 62)
//  hour=           time of day, 0 to 24. The time and the weather stand still then (default: a day takes 1 hour)
//  day=            days after 28 August 1450, for another phase of the moon. 0 to 29 (default: 0)
//  weather=        0: clear sky, 1: heavy clouds. With this or fog=, the weather doesn't change (default: 0.5)
//  fog=            0: none, 0.5: the valleys are full of it, 1: everywhere (default: 0)
//  fly=            start in flying mode, at this height above the ground
//  scale=          resolution of the 3D scene, 0.25 to 1
//  quality=        0: low, 1: medium, 2: high. For phones and slow computers (default: high, but plants are medium)
//  hud=off         hide the text
//  sound=          volume, 0: off, 1: normal. Always off with shot= (default: 1)
//  lang=de         German map and text. The start page of the web version always sets lang= (default: en)
//  touch=on        show the controls for fingers, for testing. The web page knows by itself if it's a touch screen
//  map=            start with the open map, the value is the zoom in pixels per meter, for instance 0.12
//  stats=on        show timing and other numbers
//  attract=        camera moves while nobody plays. 0: never, 1 to 49: start with this view at once (2.5: in the
//                  middle of the second one)
//  debug=on        only the geometry, with different colors for each block, mesh and tile
//  walk=on         walk straight ahead, for testing
//  shot=[file]     write an image as TGA file and quit (only with Metal)
//  frames=         number of frames before the image is written
#include "base/common.h"

typedef struct { bool is_set; float value; } arg_number_t;

typedef struct {
    const char* place;
    const char* lang;
    const char* shot;
    arg_number_t x, z, yaw, pitch, fov, hour, day, weather, fog, fly, scale, quality, frames, attract, map, sound;
    bool no_hud, stats, walk, debug, touch;
} args_t;

args_t args_parse(int argc, char* argv[]);
