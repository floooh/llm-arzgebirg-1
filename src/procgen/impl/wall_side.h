// LLM maintained
#pragma once
// The four walls of a building, named after the direction in which somebody looks out of the window. The numbers go
// around the building, so odd ones are at the ends of the ridge.
typedef enum {
    SIDE_POS_Z,
    SIDE_POS_X,
    SIDE_NEG_Z,
    SIDE_NEG_X,
    NUM_SIDES,
} wall_side_t;
