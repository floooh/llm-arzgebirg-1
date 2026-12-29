// LLM maintained
#pragma once
// The real layout of the area: positions of places, streets and roads. The sources are in docs/spec/places.md. This is
// only data, settlement.c and towns.c build the world from it.
#include "world/settlement.h"
#include "world/internal/coords.h"
#include "world/internal/settlement_internal.h"

// a street in a town, most of the houses are in a list of rows
typedef struct {
    utm_line_t line;
    float width;
    bool cottages;              // small houses on both sides
} town_street_t;

// a closed row of houses on the right side of the line
typedef struct {
    utm_line_t line;
    float depth;                // of the houses
} house_row_t;

struct town_t {
    const town_street_t* streets;
    int num_streets;
    const house_row_t* rows;
    int num_rows;
    // optional: a gate is where the end of a wall is also the start of the next one
    const utm_line_t* walls;
    int num_walls;
    utm_line_t ditch;
    utm_t church;
    float church_size;
    bool church_tower;
    float churchyard;           // radius of the wall around it, or 0
    utm_t market;               // the street is wider here
    float market_size;
    utm_t hall;                 // town hall, optional
    vec2_t hall_dir;            // where its gable looks to
};

typedef struct {
    const char* name;
    utm_line_t line;
    float width;
    bool free;                  // the course isn't known, so the points are only connected in the easiest way
    bool tracks;                // several tracks side by side on slopes
    float hollow;               // how deep it's worn into a slope
} road_t;

typedef struct {
    const char* name;
    landmark_type_t type;
    utm_t pos;
} landmark_plan_t;

int layout_num_places(void);
const place_plan_t* layout_place(int index);     // without `pos`
int layout_num_landmarks(void);
const landmark_plan_t* layout_landmark(int index);
int layout_num_roads(void);
const road_t* layout_road(int index);
const utm_line_t* layout_monastery_wall(void);
