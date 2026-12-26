// LLM maintained
#include "world/worldgen.h"
#include "world/heightmap.h"
#include "world/streams.h"
#include "world/ground.h"
#include "world/paths.h"
#include "world/settlement.h"
#include "world/landcover.h"

static void add_streams_to_ground(void) {
    const stream_point_t* p = streams_points();
    for (int k = 0; k < streams_num(); k++) {
        const stream_t* s = streams_get(k);
        for (int i = s->first; i < s->first + s->num - 1; i++) {
            ground_add(&(ground_feature_t){
                .type = GROUND_STREAM,
                .a = p[i].pos,
                .b = p[i + 1].pos,
                .ha = p[i].level,
                .hb = p[i + 1].level,
                .radius = 0.25f * (p[i].width + p[i + 1].width),
            });
        }
    }
}

enum {
    STEP_HEIGHTMAP,
    STEP_STREAMS,
    STEP_ROADS,
    STEP_BUILDINGS = STEP_ROADS + SETTLEMENT_NUM_ROAD_STEPS,
    STEP_LANDCOVER,
    STEP_DONE = STEP_LANDCOVER + LANDCOVER_NUM_STEPS,
};

bool worldgen_step(float* progress, const char** text) {
    static int step;
    if (step == STEP_HEIGHTMAP) {
        heightmap_init();
        *text = "raising mountains";
    } else if (step == STEP_STREAMS) {
        streams_init();
        add_streams_to_ground();
        paths_init();
        *text = "filling rivers";
    } else if (step < STEP_BUILDINGS) {
        settlement_init_roads(step - STEP_ROADS);
        *text = "building roads";
    } else if (step < STEP_LANDCOVER) {
        paths_finish();
        settlement_init_farmland();
        settlement_init_buildings();
        *text = "founding villages";
    } else if (step < STEP_DONE) {
        landcover_init(step - STEP_LANDCOVER);
        *text = "planting forests";
    }
    step++;
    *progress = (float)step / (float)STEP_DONE;
    if (step == STEP_DONE) {
        settlement_free_temp();
        streams_free_temp();
        paths_free_temp();
        return false;
    }
    return true;
}
