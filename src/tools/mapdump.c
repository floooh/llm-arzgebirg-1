// LLM maintained
//------------------------------------------------------------------------------
//  Development tool: creates the world without any rendering, prints how long
//  this takes, and writes a map as a TGA image: mapdump [file] [x z size]
//------------------------------------------------------------------------------
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "world/world.h"
#include "world/ground.h"
#include "world/streams.h"
#include "world/paths.h"
#include "world/settlement.h"
#include "procgen/building.h"
#include "world/landcover.h"
#include "world/scatter.h"
#include "world/worldgen.h"

#define SIZE (1600)
static uint8_t pixels[SIZE * SIZE * 3];

static double now(void) {
    return (double)clock() / CLOCKS_PER_SEC;
}

int main(int argc, char* argv[]) {
    double start = now(), task_start = start;
    bool more = true;
    float slowest = 0.0f;
    while (more) {
        const double t = now();
        more = worldgen_step();
        slowest = fmaxf(slowest, (float)(now() - t) * 1000.0f);
        worldgen_text_t text;
        if (worldgen_result(&text)) {
            printf(
                "%-10s %5.0f ms, slowest step %3.0f ms: %s\n", text.task, (now() - task_start) * 1000.0,
                (double)slowest, text.detail
            );
            task_start = now();
            slowest = 0.0f;
        }
    }
    printf("total: %.0f ms\n", (now() - start) * 1000.0);
    printf(
        "streams: %d (%d points), paths: %d, buildings: %d, trees: %d, in the fields: %d\n",
        streams_num(), streams_num_points(), paths_num(), settlement_num_buildings(),
        settlement_num_trees(), scatter_num()
    );
    int counts[NUM_BUILDING_TYPES] = { 0 };
    for (int i = 0; i < settlement_num_buildings(); i++) {
        counts[settlement_building(i)->building.type]++;
    }
    for (int i = 0; i < NUM_BUILDING_TYPES; i++) {
        printf("%d:%d ", i, counts[i]);
    }
    printf("\n");
    if (argc < 2) {
        return 0;
    }
    const float cx = argc > 4 ? strtof(argv[2], 0) : 0.0f, cz = argc > 4 ? strtof(argv[3], 0) : 0.0f;
    const float size = argc > 4 ? strtof(argv[4], 0) : WORLD_SIZE;
    const landmaps_t* maps = landcover_maps();
    for (int y = 0; y < SIZE; y++) {
        for (int x = 0; x < SIZE; x++) {
            const float px = cx + (((float)x + 0.5f) / SIZE - 0.5f) * size,
                        pz = cz + (((float)y + 0.5f) / SIZE - 0.5f) * size;
            const int mx = clampi((int)((px + WORLD_HALF) / LANDMAP_CELL), 0, LANDMAP_SIZE - 1);
            const int mz = clampi((int)((pz + WORLD_HALF) / LANDMAP_CELL), 0, LANDMAP_SIZE - 1);
            const uint8_t* a = &maps->albedo[(mz * LANDMAP_SIZE + mx) * 4];
            const ground_info_t g = ground_info(px, pz);
            const float s = size / SIZE;
            const float rise = g.height - ground_height(px - s, pz - s);
            const float light = sat(0.75f + 0.8f * rise / (1.4f * s)) + 0.25f;
            float c[3] = { (float)a[0] * light, (float)a[1] * light, (float)a[2] * light };
            if (g.stream < 0.0f) {
                c[0] = 40.0f;
                c[1] = 90.0f;
                c[2] = 190.0f;
            } else if (g.road < 0.0f) {
                c[0] = c[1] = 210.0f;
                c[2] = 150.0f;
            }
            uint8_t* dst = &pixels[((SIZE - 1 - y) * SIZE + x) * 3];
            for (int i = 0; i < 3; i++) {
                dst[2 - i] = (uint8_t)fminf(c[i], 255.0f);
            }
        }
    }
    for (int i = 0; i < settlement_num_buildings(); i++) {
        const placed_building_t* placed = settlement_building(i);
        const building_t* b = &placed->building;
        const float step = fmaxf(0.4f * size / SIZE, 0.25f);
        for (float z = -0.5f * b->d; z <= 0.5f * b->d; z += step) {
            for (float x = -0.5f * b->w; x <= 0.5f * b->w; x += step) {
                const vec2_t p = placed_to_world(placed, x, z);
                const int ix = (int)(((p.x - cx) / size + 0.5f) * SIZE), iy = (int)(((p.y - cz) / size + 0.5f) * SIZE);
                if (ix >= 0 && ix < SIZE && iy >= 0 && iy < SIZE) {
                    uint8_t* dst = &pixels[((SIZE - 1 - iy) * SIZE + ix) * 3];
                    const uint32_t h = (uint32_t)b->type * 0x5A3C71u;
                    dst[0] = (uint8_t)(h & 127);
                    dst[1] = (uint8_t)((h >> 8) & 127);
                    dst[2] = 220;
                }
            }
        }
    }
    FILE* f = fopen(argv[1], "wb");
    const uint8_t header[18] = {
        [2] = 2, [12] = SIZE & 255, [13] = SIZE >> 8, [14] = SIZE & 255, [15] = SIZE >> 8, [16] = 24
    };
    fwrite(header, 1, sizeof(header), f);
    fwrite(pixels, 1, sizeof(pixels), f);
    fclose(f);
    return 0;
}
