// LLM maintained
#pragma once
// The world itself: elevation, streams, roads, settlements, land use. No rendering. This is the only public header, for
// everything which reads the finished world. The functions which create it are in the private headers.
//
// Coordinates: x is east, y is up, z is south, in meters. The origin is the center of the map.
//
// First all types with their constants, then all functions, and inline helpers at the end.
#include "base/common.h"

#define WORLD_SIZE (10240.0f)
#define WORLD_HALF (0.5f * WORLD_SIZE)
// The surroundings are only for the view, 20 km in each direction.
#define OUTER_HALF (5.0f * WORLD_HALF)

//=== types: creating the world ================================================
typedef struct {
    const char* task;       // one or two words
    char detail[80];        // UTF-8. At most 36 characters fit on a phone
} worldgen_text_t;

//=== types: ground ============================================================
#define HEIGHTMAP_SIZE (2048)

// What lies on the ground at a mine or a charcoal kiln. Old pits and heaps are covered with grass and trees.
typedef enum { SPOIL_STONE, SPOIL_RED, SPOIL_COAL, SPOIL_SLAG, SPOIL_OLD } spoil_t;

typedef struct {
    float height;
    // The part of the height which needs vertices with a small distance: ruts, and the banks of streams. Terrain which
    // is drawn with less detail leaves it out.
    float fine;
    float worn;         // 0: grass, 1: bare earth in a rut
    float shore;        // like 'stream', but with the irregular line of the real shore
    float road;         // distance to the edge of the next road or pad, negative inside, at most GROUND_FAR
    float stream;       // the same for the next stream
    float pad;
    float spoil;        // 0 to 1: bare stones
    spoil_t spoil_type;
} ground_info_t;

#define GROUND_FAR (12.0f)
// 'fine' is 0 further away than this from the edge of a road, and from the shore. Terrain with more detail can end here
// without a step.
#define GROUND_FINE_ROAD (1.5f)
#define GROUND_FINE_SHORE (2.5f)

//=== types: streams and roads =================================================
typedef struct {
    vec2_t pos;
    float level;        // height of the water surface
    float width;
} stream_point_t;

typedef struct {
    int first, num;     // points, from the mouth upwards
    float area;         // catchment area at the mouth, in square kilometers of the real terrain
} stream_t;

typedef struct {
    vec2_t pos;
    float height;
} path_point_t;

typedef struct {
    int first, num;
    float width;
    float hollow;       // how deep it's worn into the ground on slopes
    bool is_street;     // in the middle of a village
    bool tracks;        // several tracks side by side on slopes
    bool is_track;      // one of the additional tracks
} path_t;

//=== types: places ============================================================
typedef enum {
    PLACE_TOWN,
    PLACE_VILLAGE,      // farms in a row along a street, with long strips of land behind them
    PLACE_MONASTERY,
    PLACE_FARM,         // large farm of a castle, with fields all around
    PLACE_DESERTED,     // village without people, the forest takes the fields back
    PLACE_HAMMER,       // iron works or smelter with a water wheel
    PLACE_MINE,
    PLACE_MOUNTAIN,     // only a name, and maybe a clearing
} place_type_t;

typedef struct {
    const char* name;
    place_type_t type;
    vec2_t pos;
} place_t;

// Something famous, or the place of a legend. It has a symbol on the map.
typedef enum {
    LANDMARK_TREE,
    LANDMARK_MONUMENT,
    LANDMARK_CHAPEL,            // only the walls
    LANDMARK_KILN,
    LANDMARK_SHAFT,             // of a small mine
    LANDMARK_GALLOWS,
    LANDMARK_BRIDGE,            // the closest one
    LANDMARK_HEART,             // a stone in the river
    LANDMARK_POOL,              // also in the river, nothing is visible
    LANDMARK_LEGEND,            // only the position
} landmark_type_t;

typedef struct {
    const char* name;
    landmark_type_t type;
    vec2_t pos;
} landmark_t;

// Plants with a fixed position: linden in front of the church, fruit trees, hops, ...
typedef struct {
    vec2_t pos;
    float scale;
    bool fruit, hop;
    const char* name;           // only for famous ones
} village_tree_t;

//=== types: buildings =========================================================
typedef enum {
    BUILDING_FARMHOUSE,         // STYLE_PLAIN: small, STYLE_TIMBER: rich, with two storeys
    BUILDING_BARN,
    BUILDING_SHED,
    BUILDING_GRANARY,
    BUILDING_SMITHY,
    BUILDING_OVEN,              // for bread, away from the house
    BUILDING_TOWNHOUSE,         // the gable at -x is at the street, with STYLE_PLAIN the long side at +z
    BUILDING_CHURCH,            // small turret on the roof, or STYLE_TOWER. STYLE_TIMBER: with a storey of logs
    BUILDING_ABBEY,             // big church without a tower
    BUILDING_HALL,              // stone building, or STYLE_TIMBER
    BUILDING_KEEP,
    BUILDING_TOWER,
    BUILDING_GATE,
    BUILDING_WALL,              // with battlements, or STYLE_PLAIN. STYLE_ROUGH: field stones without mortar
    BUILDING_MILL,              // wheel at the -z side, STYLE_TIMBER: with a hammer
    BUILDING_BRIDGE,
    BUILDING_WEIR,              // logs across a river, x is along the weir, +z is downstream
    BUILDING_KILN,              // charcoal: STYLE_DEFAULT burns, STYLE_TIMBER is only half finished
    BUILDING_MINE,              // roof above a shaft, STYLE_TIMBER: hut of boards, STYLE_TOWER: cone of wood
    BUILDING_ORE,               // a pile of it
    BUILDING_CONE_HUT,          // of the charcoal burners: poles covered with bark and turf
    BUILDING_RUIN,              // walls of a farm house, STYLE_PLAIN: only the foundation, STYLE_TOWER: a chapel
    BUILDING_MONUMENT,          // a column of white marble with an urn
    BUILDING_HEART,             // a large stone in the river
    BUILDING_WELL,
    BUILDING_CROSS,             // of stone at a road, STYLE_TIMBER: large and of wood, in a graveyard
    BUILDING_GRAVE,             // west to east, the head is at -x. See graveyard_mesh.c for the styles
    BUILDING_CHARNEL,           // a small house for the bones from old graves
    BUILDING_GALLOWS,           // the court is at +z. See gallows_mesh.h for the styles
    BUILDING_FENCE,             // two poles, STYLE_PLAIN: pales, STYLE_TIMBER: woven
    BUILDING_STALL,
    BUILDING_WOODPILE,
    BUILDING_HAYSTACK,
    BUILDING_DUNGHEAP,
    BUILDING_GARDEN,            // beds with vegetables and a fence, the gate is at +z. STYLE_PLAIN: herbs
    BUILDING_CLOISTER,          // the walk around the garth. The halls around it are separate, the fountain is at +z
    BUILDING_BREWHOUSE,         // with a malt kiln
    BUILDING_BARRELS,
    BUILDING_BEEHIVES,          // of straw, below a small roof
    BUILDING_CART,
    NUM_BUILDING_TYPES,
} building_type_t;

typedef enum {
    STYLE_DEFAULT,
    STYLE_TOWER,
    STYLE_TIMBER,               // the upper storey is half-timbered
    STYLE_PLAIN,
    STYLE_ROUGH,
    STYLE_STONE,                // the bridge below the castle
} building_style_t;

// The ridge of the roof is along the local x axis, the front is at +z. A road over a bridge is also along x.
typedef struct {
    building_type_t type;
    building_style_t style;
    vec3_t pos;
    float yaw;
    float w, d, h;              // size of the walls, 'h' isn't always in meters, see world_building_height()
    float drop;                 // walls: height difference between the two ends, bridges: height above the water
    bool simple;                // town houses: in a small town, looks more like a farm house
    bool mirrored;              // houses: the parlour is at +x instead of -x, bridges: the river comes from -z
    uint32_t seed;
} building_t;

// A solid part of a building in local coordinates, nobody can walk through it.
#define BUILDING_MAX_BOXES (16)
typedef struct {
    vec2_t lo, hi;
    float bottom, top;          // relative to the position of the building, or to the road on a bridge
} building_box_t;

// What is left of the walls of a ruin, in local coordinates.
#define RUIN_THICKNESS (0.65f)
#define RUIN_MAX_WALLS (8)
#define RUIN_DOOR (1.7f)            // width of the gap
typedef struct {
    vec2_t a, b;
    float height;
    float door;                 // position from a to b, 0 to 1. Negative: there's none
    int windows;
    bool gable;
} ruin_wall_t;

// Sizes which the meshes and the solid parts have in common.
#define GATE_WIDTH (3.8f)           // of the passage
#define STONE_PARAPET (0.42f)       // of the stone bridge
#define STONE_PIER (2.3f)           // in the middle of the river
#define STONE_CUTWATER (2.0f)       // in front of the pier, on the side where the river comes from
#define GALLOWS_POSTS (3)
#define CLOISTER_WALK (3.2f)        // width
#define CLOISTER_WALL (0.45f)       // thickness of the wall with the arches
#define CLOISTER_BAYS (7)           // on each side, the one in the middle is a door
#define CLOISTER_PIER (0.55f)       // between two arches
#define CLOISTER_FOUNTAIN (4.4f)    // size of the fountain house
#define CLOISTER_BASIN (1.05f)      // radius

//=== types: plans of houses ===================================================
// Which rooms a house has, what the walls are made of, and the shape of its roof. It only depends on the building_t.
typedef enum {
    WALL_NONE,          // only posts
    WALL_LOGS,
    WALL_BOARDS,        // vertical
    WALL_CLAY,          // with straw, on a frame which isn't visible
    WALL_STONE,
    WALL_FRAME,         // half-timbered
} wall_type_t;

typedef enum {
    ROOM_PARLOUR,       // the only one with a stove and with good windows
    ROOM_HALL,          // with the main door, and the open fire for the kitchen
    ROOM_STABLE,
    ROOM_CHAMBER,
    ROOM_SHOP,          // of a craftsman, with a wide window to the street
    ROOM_BAY,           // for hay and sheaves
    ROOM_FLOOR,         // for threshing, a cart can go through
    ROOM_OPEN,          // no wall in the front
} room_t;

typedef struct {
    float x0, x1;
    room_t room;
    wall_type_t wall;
} zone_t;

#define HOUSE_MAX_ZONES (6)

typedef struct {
    float x0, x1, z0, z1;           // ground floor
    float base;                     // the walls start here
    float top;                      // of the ground floor
    zone_t zones[HOUSE_MAX_ZONES];  // from x0 to x1
    int num_zones;
    int front;                      // where the main door is: 0 is +z, 3 is -x
    bool posts;                     // stands on posts, like a granary
    bool whitewash;                 // lime on stone and clay
    bool umgebinde;                 // posts around the parlour carry the roof
    int storeys;                    // above the ground floor
    float storey;                   // height
    wall_type_t upper;
    float jetty;                    // each one extends this far over the one below, at the front
    int braces;                     // pattern of a half-timbered wall, 0 to 2
    // roof, the ridge is along x
    bool thatch;
    float rise;
    float hip0, hip1;               // at x0 and x1. 0: gable, 1: the roof goes down to the walls
    float eave;
    float sag;                      // of the ridge, it's old
    wall_type_t gable;
    int smoke_holes;                // like small dormers
    bool chimney;
    // lower part along the back, below the same roof
    float aisle, aisle_x0, aisle_x1;
    wall_type_t aisle_wall;
} house_t;

//=== types: land use ==========================================================
#define LANDMAP_SIZE (2048)
#define LANDMAP_CELL (WORLD_SIZE / LANDMAP_SIZE)
// the surroundings, this also contains the area of the world itself
#define OUTERMAP_SIZE (1024)
#define CANOPY_MAX (32.0f)          // height of the trees for the value 255
#define ROAD_DIST_MIN (-4.0f)       // range of the distances
#define ROAD_DIST_MAX (12.0f)

// the numbers are also used in terrain.glsl
typedef enum {
    LAND_WILD = 0,      // forest floor or natural grass
    LAND_MEADOW = 1,
    LAND_PASTURE = 2,
    LAND_RYE = 3,
    LAND_OATS = 4,
    LAND_STUBBLE = 5,   // harvested
    LAND_PLOWED = 6,
    LAND_FALLOW = 7,
    LAND_GARDEN = 8,
    LAND_YARD = 9,
    LAND_SPOIL = 10,    // bare stones and mud at a mine, black earth at a charcoal kiln
    LAND_CLEARED = 11,  // stumps, weeds and young birches
    NUM_LAND_TYPES,
} land_type_t;

typedef struct {
    // R: forest density, G: land type (low 4 bits) and furrow direction, B: distance to roads, A: distance to streams
    uint8_t* control;
    uint8_t* albedo;    // sRGB color seen from far away, A: height of the trees
    uint8_t* normal;    // XZ: normal, Y: brightness of the ambient light, A: distance to buildings
    float* height;      // of the ground
} landmaps_t;

typedef struct {
    float slope;
    float sun;          // 1: the slope looks to the south or south-west, -1: to the north
} land_shape_t;

//=== types: small things in the fields ========================================
typedef enum {
    SCATTER_SHOCK,      // sheaves which dry in the field
    SCATTER_HAYCOCK,
    SCATTER_STONES,     // collected from the fields
    SCATTER_DUNG,
    SCATTER_RUBBLE,     // on the heaps of a mine
    SCATTER_WOOD,       // logs, stacked up at a path. The long side is along x
    SCATTER_BRUSHWOOD,  // bundles of twigs, the same
    NUM_SCATTER_TYPES,
} scatter_type_t;

typedef struct {
    float x, z;
    float yaw;          // direction of the furrows, or random
    uint16_t seed;
    uint8_t type;
} scatter_t;

//=== types: rocks =============================================================
#define CRAG_BLOCKS (5)
#define CRAG_PLANES (10)

typedef struct { vec3_t normal; float dist; } crag_plane_t;

// Several blocks around the same center. Each of them is the space between planes, because rock breaks along its
// joints. A ray from the center only leaves the body once, this makes the mesh simple.
typedef struct {
    vec3_t center;
    vec3_t u, n, v;                 // downhill, up, along the slope
    vec3_t size;                    // half size in these directions
    int seed;
    crag_plane_t planes[CRAG_BLOCKS][CRAG_PLANES];
} crag_body_t;

// A column of basalt, or a part of one which has fallen down. The planes are its sides and both ends.
#define CRAG_SIDES (8)
typedef struct {
    vec3_t center;
    float radius;
    int num_sides, section;
    // Side i is between the corners i and i + 1, counter-clockwise when seen from the top.
    vec3_t top[CRAG_SIDES], bottom[CRAG_SIDES];
    float hidden[CRAG_SIDES];       // the lower part of a side is behind the next column, 1: all of it
    float open[CRAG_SIDES];         // 0: this corner is a gap between two columns, 1: it's outside
    float shade;
    crag_plane_t planes[CRAG_PLANES];
} crag_column_t;

typedef struct {
    const char* name;               // can be NULL
    int first, num;                 // bodies
    int first_column, num_columns;
    vec3_t center;
    float radius;
} crag_t;

//=== creating the world =======================================================
// Everything is created in many small steps, so that the progress can be drawn in between. Returns false when done.
bool world_gen_step(void);
float world_gen_progress(void);         // 0 to 1
worldgen_text_t world_gen_next(void);   // what the next step will do
// Returns true if the last step has finished a task, `text` is the result of the whole task.
bool world_gen_result(worldgen_text_t* text);

// a real position in ETRS89 / UTM zone 33 in full meters, E 3xxxxx, N 5xxxxxx
vec2_t world_from_utm(int e, int n);

//=== ground ===================================================================
// The final height of the ground: real elevation data, changed by roads, stream beds and leveled building sites, plus
// small bumps. Everything uses the same functions: terrain meshes, plants, buildings and the player.
float world_ground_height(float x, float z);
ground_info_t world_ground_info(float x, float z);
vec3_t world_ground_normal(float x, float z, float step);

// Only the elevation data, see tools/elevation.py. Meters above the lowest point of the map
const float* world_heightmap_data(void);
// Smooth interpolation. Outside of the map, this is data with a much lower resolution (100 m), up to OUTER_HALF.
float world_heightmap_sample(float x, float z);
// height above sea level for a world space y coordinate
float world_heightmap_altitude(float y);

//=== streams and roads ========================================================
int world_streams_num(void);
const stream_t* world_streams_get(int index);
const stream_point_t* world_streams_points(void);
int world_streams_num_points(void);

int world_paths_num(void);
const path_t* world_paths_get(int index);
const path_point_t* world_paths_points(void);

//=== places ===================================================================
int world_num_places(void);
const place_t* world_place(int index);
int world_num_landmarks(void);
const landmark_t* world_landmark(int index);
int world_num_village_trees(void);
const village_tree_t* world_village_tree(int index);

//=== buildings ================================================================
int world_num_buildings(void);
const building_t* world_building(int index);
// height of the walls in meters
float world_building_height(const building_t* b);
// Returns 0 if a building isn't solid. 'boxes' needs space for BUILDING_MAX_BOXES.
int world_building_boxes(const building_t* b, building_box_t* boxes);
// only for farmhouses, barns, sheds, granaries, smithies, town houses and mills
void world_house_plan(const building_t* b, house_t* h);
// 'walls' needs space for RUIN_MAX_WALLS
int world_ruin_walls(const building_t* b, ruin_wall_t* walls);
// Height of the road above both ends, the stone bridge is higher in the middle.
float world_bridge_height(const building_t* b, float x);
bool world_bridge_has_rails(const building_t* b);
// distance from the middle to the wall which holds the arch on the bank
float world_stone_bridge_bank(const building_t* b);

//=== land use =================================================================
const landmaps_t* world_landcover_maps(void);
const landmaps_t* world_landcover_outer_maps(void);
// from the maps
land_type_t world_landcover_type(float x, float z);
float world_landcover_forest(float x, float z);
float world_landcover_hedge(float x, float z);
vec3_t world_landcover_color(float x, float z);
// height of the trees from far away, 255 is CANOPY_MAX
uint8_t world_landcover_canopy(float x, float z);
// distances to the next road and stream, from ROAD_DIST_MIN to ROAD_DIST_MAX
float world_landcover_road(float x, float z);
float world_landcover_stream(float x, float z);
land_shape_t world_landcover_shape(float x, float z);
// 0: only broadleaf trees, 1: only conifers
float world_landcover_spruce(float x, float z, float height);
float world_landcover_crop_height(land_type_t type);

// only a list of positions, src/buildings/props.c draws them
int world_scatter_num(void);
const scatter_t* world_scatter_get(int index);

//=== rocks ====================================================================
int world_crags_num(void);
const crag_t* world_crags_get(int index);
const crag_body_t* world_crags_body(int index);
const crag_column_t* world_crags_column(int index);
// normal of the layers, it's the same everywhere. The number is also in terrain/rock.glsl
vec3_t world_crags_layers(void);
// Distance to the next rock, negative inside, at most 10. Can be too small, but never too large.
float world_crags_distance(vec3_t pos);
// top of the rock at this position, or 'height' if there's none, or only one which is higher than 'max_y'
float world_crags_top(float x, float z, float height, float max_y);
// moves a person out of the rocks, returns true if the position has changed
bool world_crags_push(vec3_t* pos, float radius);

//=== inline helpers ===========================================================
// from local coordinates
static inline vec2_t world_building_to_world(const building_t* b, float x, float z) {
    const float c = cosf(b->yaw), s = sinf(b->yaw);
    return vec2(b->pos.x + x * c + z * s, b->pos.z - x * s + z * c);
}

// the posts of the gallows in local coordinates, the first two are in the front
static inline vec2_t world_gallows_post(const building_t* b, int i) {
    return i == 2 ? vec2(0.0f, -0.4f * b->d) : vec2(i == 0 ? -0.42f * b->w : 0.42f * b->w, 0.36f * b->d);
}
