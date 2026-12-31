// LLM maintained
//
// The only conversion of coordinates which other directories need, everything else about them is in coords.h.
//
#include "world/world.h"
#include "world/impl/coords.h"

// Converts a real position to the coordinates of the world.
vec2_t world_from_utm(int e, int n) {
    return coords_from_utm((utm_t){ e, n });
}
