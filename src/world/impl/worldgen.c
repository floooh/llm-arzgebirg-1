// LLM maintained
//
// Creates the world. This file only calls the other ones in the right order, and has the texts for the loading screen.
//
// The work is divided into tasks, and most tasks into steps, for instance one for each road. worldgen_step() runs a
// single step, so the caller can draw the progress in between. Each task needs the results of the ones before it:
//
// 1. terrain: decodes the elevation data.
// 2. water: finds the streams in it, and cuts their beds into the ground.
// 3. streets: the ones in towns and villages. They come before the roads, so that the roads use them.
// 4. roads: one after the other, the most important ones first. Later ones use the parts which already exist. They go
//    around steep slopes and rarely cross a stream, so they need the terrain and the water.
// 5. farmland: first, all roads get their final course and height, and the places for the bridges are known. Then the
//    land around each place is divided into fields.
// 6. buildings: the bridges, then everything at each place. Landmarks and charcoal kilns are last, because they look
//    for free space between the others.
// 7. ground: calculates height and roads for each pixel of the maps, from everything which has changed the ground.
// 8. land use: decides for each pixel what grows there.
// 9. horizon: height and land use around the map. Next to the border, it continues the land use of the map.
//
// The last step also adds the rocks and the small things in the fields, they need the land use. Then it frees the data
// which was only needed to create the world.
//
#include <stdio.h>
#include "world/worldgen.h"
#include "world/heightmap.h"
#include "world/streams.h"
#include "world/paths.h"
#include "world/settlement.h"
#include "procgen/building.h"
#include "world/landcover.h"
#include "world/impl/crags_internal.h"
#include "world/impl/heightmap_internal.h"
#include "world/impl/landcover_internal.h"
#include "world/impl/layout.h"
#include "world/impl/paths_internal.h"
#include "world/impl/scatter_internal.h"
#include "world/impl/settlement_internal.h"
#include "world/impl/streams_internal.h"

//=== steps ====================================================================
// in the order in which they run, see the start of this file
typedef enum {
    TASK_HEIGHTS,
    TASK_STREAMS,
    TASK_STREETS,
    TASK_ROADS,
    TASK_FARMLAND,
    TASK_BUILDINGS,
    TASK_GROUND,
    TASK_LANDCOVER,
    TASK_SURROUNDINGS,
    NUM_TASKS,
} task_t;

static struct {
    task_t task;            // the next step belongs to this task, NUM_TASKS when everything is done
    int step;               // of the current task
} state;

static const struct {
    const char* name;
    float time;             // rough share of the time, for the progress bar
} tasks[NUM_TASKS] = {
    [TASK_HEIGHTS] = { "terrain", 110.0f },
    [TASK_STREAMS] = { "water", 560.0f },
    [TASK_STREETS] = { "streets", 30.0f },
    [TASK_ROADS] = { "roads", 80.0f },
    [TASK_FARMLAND] = { "farmland", 400.0f },
    [TASK_BUILDINGS] = { "buildings", 140.0f },
    [TASK_GROUND] = { "ground", 260.0f },
    [TASK_LANDCOVER] = { "land use", 990.0f },
    [TASK_SURROUNDINGS] = { "horizon", 590.0f },
};

// Number of steps of a task. The additional ones for farmland and buildings are the work before and after the places.
static int num_steps(task_t task) {
    switch (task) {
        case TASK_STREETS: return layout_num_places();
        case TASK_ROADS: return layout_num_roads();
        case TASK_FARMLAND: return layout_num_places() + 1;
        case TASK_BUILDINGS: return layout_num_places() + 2;
        case TASK_GROUND: return LANDCOVER_NUM_STEPS / 2;
        case TASK_LANDCOVER: return LANDCOVER_NUM_STEPS / 2;
        case TASK_SURROUNDINGS: return LANDCOVER_NUM_OUTER_STEPS;
        default: return 1;
    }
}

// Runs a single step of a task.
static void run(task_t task, int step) {
    switch (task) {
        case TASK_HEIGHTS:
            heightmap_init();
            break;
        case TASK_STREAMS:
            streams_init();
            break;
        case TASK_STREETS:
            if (step == 0) {
                paths_init();
                settlement_init_places();
            }
            settlement_init_streets(step);
            break;
        case TASK_ROADS:
            settlement_init_road(step);
            break;
        case TASK_FARMLAND:
            if (step == 0) {
                paths_finish();
            } else {
                settlement_init_farmland(step - 1);
            }
            break;
        case TASK_BUILDINGS:
            if (step == 0) {
                settlement_init_bridges();
            } else if (step <= layout_num_places()) {
                settlement_init_buildings(step - 1);
            } else {
                settlement_init_landmarks();
                settlement_init_kilns();
            }
            break;
        case TASK_GROUND:
            landcover_init(step);
            break;
        case TASK_LANDCOVER:
            landcover_init(step + LANDCOVER_NUM_STEPS / 2);
            break;
        case TASK_SURROUNDINGS:
            landcover_init_outer(step);
            break;
        case NUM_TASKS:
            break;
    }
}

// Runs the next step, and moves on to the next task after the last one. Returns false when the world is complete,
// it must not be called again then.
bool worldgen_step(void) {
    run(state.task, state.step++);
    if (state.step == num_steps(state.task)) {
        state.task++;
        state.step = 0;
    }
    if (state.task == NUM_TASKS) {
        crags_init();
        scatter_init();
        settlement_free_temp();
        paths_free_temp();
        return false;
    }
    return true;
}

// Progress from 0 to 1. The tasks count with their rough share of the time, and the steps of a task are all the same.
float worldgen_progress(void) {
    float done = 0.0f, all = 0.0f;
    for (int i = 0; i < NUM_TASKS; i++) {
        const float part = (float)state.step / (float)num_steps(state.task);
        done += tasks[i].time * (i < (int)state.task ? 1.0f : (i == (int)state.task ? part : 0.0f));
        all += tasks[i].time;
    }
    return done / all;
}

//=== texts ====================================================================
// What is built at a place, for the loading screen.
static void describe_place(const place_plan_t* p, char* buf, size_t size) {
    const char* church = p->church.e > 0 ? ", church" : "";
    switch (p->type) {
        case PLACE_TOWN:
            snprintf(buf, size, "%s: town, church%s", p->name, p->town->num_walls > 0 ? ", wall" : "");
            break;
        case PLACE_VILLAGE:
            snprintf(buf, size, "%s: %d farms, mill%s", p->name, p->farms, church);
            break;
        case PLACE_MONASTERY: snprintf(buf, size, "%s: church, cloister, walls", p->name); break;
        case PLACE_FARM: snprintf(buf, size, "%s: farm of the castle", p->name); break;
        case PLACE_DESERTED: snprintf(buf, size, "%s: deserted", p->name); break;
        case PLACE_HAMMER: snprintf(buf, size, "%s: water wheel, charcoal", p->name); break;
        case PLACE_MINE: snprintf(buf, size, "%s: pits and heaps", p->name); break;
        case PLACE_MOUNTAIN: snprintf(buf, size, "%s: nothing to build", p->name); break;
    }
}

// Describes the step which comes next. It's drawn before the step runs, so one can see what is going on meanwhile.
worldgen_text_t worldgen_next(void) {
    if (state.task == NUM_TASKS) {
        return (worldgen_text_t){ .task = "" };
    }
    worldgen_text_t t = { .task = tasks[state.task].name };
    const int step = state.step, num = num_steps(state.task);
    const size_t size = sizeof(t.detail);
    switch (state.task) {
        case TASK_HEIGHTS: snprintf(t.detail, size, "unpacking the elevation model"); break;
        case TASK_STREAMS: snprintf(t.detail, size, "following the rain down to the rivers"); break;
        case TASK_STREETS: snprintf(t.detail, size, "%s", layout_place(step)->name); break;
        case TASK_ROADS: snprintf(t.detail, size, "%d/%d %s", step + 1, num, layout_road(step)->name); break;
        case TASK_FARMLAND:
            if (step == 0) {
                snprintf(t.detail, size, "digging hollow ways");
            } else {
                snprintf(t.detail, size, "%s", layout_place(step - 1)->name);
            }
            break;
        case TASK_BUILDINGS:
            if (step == 0) {
                snprintf(t.detail, size, "%d bridges", paths_num_bridges());
            } else if (step < num - 1) {
                describe_place(layout_place(step - 1), t.detail, size);
            } else {
                snprintf(t.detail, size, "charcoal kilns in the forest");
            }
            break;
        case TASK_GROUND:
            snprintf(t.detail, size, "height and roads, %d of %d km2", step * 105 / num, 105);
            break;
        case TASK_LANDCOVER:
            snprintf(t.detail, size, "forest and fields, %d of %d km2", step * 105 / num, 105);
            break;
        case TASK_SURROUNDINGS: snprintf(t.detail, size, "20 km more in each direction"); break;
        case NUM_TASKS: break;
    }
    return t;
}

// Length of all streets and roads which exist so far, in meters.
static float paths_length(void) {
    const path_point_t* p = paths_points();
    float len = 0.0f;
    for (int i = 0; i < paths_num(); i++) {
        const path_t* path = paths_get(i);
        for (int k = path->first; k < path->first + path->num - 1; k++) {
            len += vm_distance(p[k].pos, p[k + 1].pos);
        }
    }
    return len;
}

// Length of all streams in meters.
static float streams_length(void) {
    const stream_point_t* p = streams_points();
    float len = 0.0f;
    for (int i = 0; i < streams_num(); i++) {
        const stream_t* s = streams_get(i);
        for (int k = s->first; k < s->first + s->num - 1; k++) {
            len += vm_distance(p[k].pos, p[k + 1].pos);
        }
    }
    return len;
}

// Number of buildings of one type.
static int count_buildings(building_type_t type) {
    int num = 0;
    for (int i = 0; i < settlement_num_buildings(); i++) {
        num += settlement_building(i)->building.type == type ? 1 : 0;
    }
    return num;
}

// Number of places with farmland around them, also the deserted ones.
static int count_farmland(void) {
    int num = 0;
    for (int i = 0; i < layout_num_places(); i++) {
        num += layout_place(i)->type <= PLACE_DESERTED ? 1 : 0;
    }
    return num;
}

// The lowest and the highest point of the map.
static void describe_heights(char* buf, size_t size) {
    const float* h = heightmap_data();
    float lo = 1e6f, hi = -1e6f;
    for (int i = 0; i < HEIGHTMAP_SIZE * HEIGHTMAP_SIZE; i++) {
        lo = fminf(lo, h[i]);
        hi = fmaxf(hi, h[i]);
    }
    snprintf(
        buf, size, "from %.0f to %.0f m above the sea",
        (double)heightmap_altitude(lo), (double)heightmap_altitude(hi)
    );
}

// How much of the map is forest, and how much of it are fields, also the harvested and fallow ones.
static void describe_landcover(char* buf, size_t size) {
    int forest = 0, fields = 0, num = 0;
    // a part of the map is enough
    for (int z = 0; z < LANDMAP_SIZE; z += 8) {
        for (int x = 0; x < LANDMAP_SIZE; x += 8) {
            const uint8_t* c = &landcover_maps()->control[(z * LANDMAP_SIZE + x) * 4];
            const land_type_t type = (land_type_t)(c[1] & 15);
            if (c[0] > 127) {
                forest++;
            } else if (type >= LAND_RYE && type <= LAND_FALLOW) {
                fields++;
            }
            num++;
        }
    }
    snprintf(buf, size, "%d %% forest, %d %% fields", 100 * forest / num, 100 * fields / num);
}

// Describes the result of a task. Only returns true directly after its last step, before the next task starts.
bool worldgen_result(worldgen_text_t* text) {
    if (state.step > 0 || state.task == 0) {
        return false;
    }
    const task_t task = state.task - 1;
    text->task = tasks[task].name;
    char* buf = text->detail;
    const size_t size = sizeof(text->detail);
    switch (task) {
        case TASK_HEIGHTS: describe_heights(buf, size); break;
        case TASK_STREAMS:
            snprintf(buf, size, "%d streams, %.0f km", streams_num(), (double)(0.001f * streams_length()));
            break;
        case TASK_STREETS:
            snprintf(buf, size, "%.0f km in towns and villages", (double)(0.001f * paths_length()));
            break;
        case TASK_ROADS:
            snprintf(buf, size, "%d roads, %.0f km with streets", num_steps(task), (double)(0.001f * paths_length()));
            break;
        case TASK_FARMLAND: snprintf(buf, size, "around %d places", count_farmland()); break;
        case TASK_BUILDINGS:
            snprintf(
                buf, size, "%d houses, %d churches, %d mills",
                count_buildings(BUILDING_FARMHOUSE) + count_buildings(BUILDING_TOWNHOUSE),
                count_buildings(BUILDING_CHURCH), count_buildings(BUILDING_MILL)
            );
            break;
        case TASK_GROUND: snprintf(buf, size, "%d million points", LANDMAP_SIZE * LANDMAP_SIZE / 1000000); break;
        case TASK_LANDCOVER: describe_landcover(buf, size); break;
        case TASK_SURROUNDINGS: snprintf(buf, size, "from Zwickau to the valley of the Eger"); break;
        case NUM_TASKS: break;
    }
    return true;
}
