// LLM maintained
#pragma once
// Where the small things in the fields are, props.c in src/buildings/ draws them.
#include "base/common.h"

typedef struct {
    float x, z;
    float yaw;          // direction of the furrows, or random
    uint16_t seed;
    uint8_t type;       // see prop_type_t
} scatter_t;

int scatter_num(void);
const scatter_t* scatter_get(int index);
