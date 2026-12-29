// LLM maintained
#pragma once
// Builds large rocks: blocks of gneiss and columns of basalt. Several rocks can form a group, so all positions are in
// the coordinates of the mesh. The planes are the solid shape, for the collision.
#include "procgen/mesh.h"
#include "base/rng.h"

#define ROCK_BLOCKS (5)
#define ROCK_PLANES (10)

typedef struct { vec3_t normal; float dist; } rock_plane_t;

// Solid rock: several blocks around the same center. Each of them is the space between planes, because rock breaks
// along its joints. A ray from the center only leaves the body once, this makes the mesh simple.
typedef struct {
    vec3_t center;
    vec3_t u, n, v;                 // downhill, up, along the slope
    vec3_t size;                    // half size in these directions
    int seed;
    rock_plane_t planes[ROCK_BLOCKS][ROCK_PLANES];
} rock_gneiss_t;

// A column of basalt, or a part of one which has fallen down. The planes are its sides and both ends.
#define ROCK_SIDES (8)
typedef struct {
    vec3_t center;
    float radius;
    int num_sides;
    // Side i is between the corners i and i + 1, counter-clockwise when seen from the top.
    vec3_t top[ROCK_SIDES], bottom[ROCK_SIDES];
    float hidden[ROCK_SIDES];       // the lower part of a side is behind the next column, 1: all of it
    float open[ROCK_SIDES];         // 0: this corner is a gap between two columns, 1: it's outside
    float shade;
    rock_plane_t planes[ROCK_PLANES];
} rock_basalt_t;

// size of the triangles, the lowest one is without the smaller cracks
typedef enum {
    ROCK_DETAIL_FULL,
    ROCK_DETAIL_MEDIUM,
    ROCK_DETAIL_LOW,
    NUM_ROCK_DETAILS,
} rock_detail_t;

// Normal of the layers of the gneiss, it's the same everywhere. The number is also in rock.glsl
vec3_t rock_layers(void);
// adds the planes and the seed, everything else must be set
void rock_init_gneiss(rock_gneiss_t* rock, rng_t* rng);
// calculates the center, the radius and the planes from the corners
void rock_init_basalt(rock_basalt_t* column);
// part of a broken column which lies on the ground at 'pos'
rock_basalt_t rock_broken_basalt(vec3_t pos, float size, uint32_t seed);
void rock_gneiss_mesh(mesh_t* m, const rock_gneiss_t* rock, mesh_ground_t ground, rock_detail_t detail);
void rock_basalt_mesh(mesh_t* m, const rock_basalt_t* column, mesh_ground_t ground, rock_detail_t detail);
