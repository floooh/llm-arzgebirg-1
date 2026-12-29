// LLM maintained
#include "world/world.h"
#include "world/internal/coords.h"

vec2_t world_from_utm(int e, int n) {
    return coords_from_utm((utm_t){ e, n });
}
