// LLM maintained
#pragma once
// A church with its graveyard. See "Graveyards" in docs/spec/places.md
#include "world/settlement.h"

typedef struct {
    vec2_t pos, street;
    float size;             // 1.0: 26 m long
    float yard;             // radius of a high wall around it, or 0
    bool tower;
    bool fortified;         // with a storey of logs
} church_t;
// at this position, or at the next one with enough space
bool church_add(const church_t* church);
// Around the last church. Graves are only where nothing else is, so houses at fixed positions must be added before.
void church_add_graveyard(void);
// The monks have simple graves in straight rows. 'hw' is along the graves, from west to east.
void church_add_graves_of_monks(vec2_t center, float yaw, float hw, float hd);
