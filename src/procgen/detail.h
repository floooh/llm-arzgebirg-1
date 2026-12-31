// LLM maintained
#pragma once
// Builds small things which exist many times and make a place more interesting: pales, stones, logs, vegetables.
// Buildings and props don't have them in their own mesh, only a list with their positions.
#include "procgen/mesh.h"

#define DETAIL_NUM_STONES (4)
#define DETAIL_NUM_BILLETS (3)
#define DETAIL_NUM_FIELD_STONES (2)
#define DETAIL_NUM_PALES (4)
#define DETAIL_NUM_BANKS (3)
#define DETAIL_BANK_LENGTH (3.4f)
#define DETAIL_HEAP_LENGTH (3.9f)
#define DETAIL_PALES_LENGTH (1.92f)
typedef enum {
    DETAIL_PALE,                // a single one, 1 m high
    DETAIL_STONE,               // the first one of the field stones, each is about 1 m in all directions
    DETAIL_BILLET = DETAIL_STONE + DETAIL_NUM_STONES,   // the first one of the split logs, for the size see DETAIL_LOG
    DETAIL_LOG = DETAIL_BILLET + DETAIL_NUM_BILLETS,    // along y, 1 m in all directions
    DETAIL_BIRCH_LOG,
    DETAIL_BUNDLE,              // of twigs, along x, 1.5 m long
    DETAIL_STACK,               // all logs of a stack, along z. Only for the distance, the other mesh is empty
    DETAIL_FIELD_STONE,         // like DETAIL_STONE, but not from a wall. In a DETAIL_BANK or DETAIL_HEAP
    DETAIL_SHOCK = DETAIL_FIELD_STONE + DETAIL_NUM_FIELD_STONES,    // sheaves which dry in the field, 1.6 m high
    DETAIL_HAYSTACK,            // around a pole, 3 m wide, and also 3 m high without the pole
    DETAIL_HAYCOCK,             // 1 m high, and the same radius
    DETAIL_DUNG,                // the same
    DETAIL_GRAVE,               // a mound with grass, the same size
    DETAIL_NEW_GRAVE,           // of soil
    DETAIL_CROSS,               // of wood, 1 m high, the arms are along z
    DETAIL_CABBAGE,
    DETAIL_ONION,
    DETAIL_CARROT,
    DETAIL_BEAN,
    DETAIL_HEMP,
    DETAIL_SAGE,                // from here on: herbs
    DETAIL_RUE,
    DETAIL_FENNEL,
    DETAIL_LOVAGE,
    DETAIL_MINT,
    DETAIL_IRIS,
    DETAIL_POPPY,
    DETAIL_TANSY,
    DETAIL_HYSSOP,
    DETAIL_MALLOW,
    DETAIL_YARROW,
    DETAIL_MARIGOLD,
    DETAIL_LILY,                // the last herb
    // The first one of the sections of a fence, along x, DETAIL_PALES_LENGTH long and 1 m high. A fence has far too
    // many pales to draw each of them on its own.
    DETAIL_PALES,
    DETAIL_RUBBLE = DETAIL_PALES + DETAIL_NUM_PALES,    // like DETAIL_FIELD_STONE, but nothing replaces it
    // The first one of the parts of a bank with all of its stones, along x, DETAIL_BANK_LENGTH long. Only for the
    // distance, close to the camera there are DETAIL_FIELD_STONE.
    DETAIL_BANK = DETAIL_RUBBLE + DETAIL_NUM_FIELD_STONES,
    DETAIL_HEAP = DETAIL_BANK + DETAIL_NUM_BANKS,       // the same, but both ends are low, DETAIL_HEAP_LENGTH long
    NUM_DETAIL_TYPES,
} detail_type_t;

typedef struct {
    detail_type_t type;
    vec3_t pos;
    vec4_t rot;                 // quaternion
    vec3_t scale;
    float slope;                // how much y rises along x, from -1 to 1. Everything vertical stays vertical
    uint32_t tint;              // 0xRRGGBB, 0x808080 is neutral
    float variation;            // 0 to 1, for another part of the texture
} detail_t;

typedef struct {
    detail_t* items;
    int num, cap;
} detail_list_t;

void detail_list_free(detail_list_t* list);
// The foot is at 0, but stones and wood are centered. 'simple' is for the distance.
void detail_mesh(mesh_t* m, detail_type_t type, bool simple);
