// LLM maintained
#pragma once
// Parts of the plan of a house which only building.c needs, see house_plan() for the plan itself. The rules are
// from "Houses" in docs/spec/places.md.
#include "world/building.h"
#include "world/house.h"

#define HOUSE_BASE (0.30f)          // height of the stones below the walls

// farmhouse, barn, shed, granary, smithy, town house, mill
bool house_has_plan(building_type_t type);

// For building_boxes(): parts of the ground floor which nobody can walk through, without their height.
#define HOUSE_MAX_BOXES (HOUSE_MAX_ZONES + 5)
int house_boxes(const building_t* b, building_box_t* boxes);
