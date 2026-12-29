// LLM maintained
#include <stdio.h>
#include "sokol_app.h"
#include "sokol_gfx.h"
#include "sokol_debugtext.h"
#include "sokol_time.h"
#include "app/loading.h"
#include "app/logo.h"
#include "buildings/buildings.h"
#include "buildings/props.h"
#include "procgen/foliage.h"
#include "procgen/materials.h"
#include "render/render.h"
#include "terrain/rocks.h"
#include "text/places.h"
#include "vegetation/vegetation.h"
#include "world/settlement.h"
#include "world/worldgen.h"

#define TIME_PER_FRAME (24.0)       // milliseconds
#define MAX_LINES (16)
#define NUM_COLUMNS (52)            // width of the text, the longest lines are only a bit shorter
#define BAR_WIDTH (40)
#define NUM_ROWS (18)
#define NAME_WIDTH (11)

// after the world is created
typedef enum {
    TASK_TEXTURES,
    TASK_LEAVES,
    TASK_TREES,
    TASK_MESHES,
    NUM_TASKS,
} task_t;

static const struct {
    const char* name;
    float time;                     // rough share of the time, for the progress bar
} tasks[NUM_TASKS] = {
    [TASK_TEXTURES] = { "textures", 0.18f },
    [TASK_LEAVES] = { "leaves", 0.12f },
    [TASK_TREES] = { "trees", 0.05f },
    [TASK_MESHES] = { "houses", 0.03f },
};
#define WORLD_TIME (0.62f)

typedef struct {
    const char* name;
    char text[80];
} line_t;

static struct {
    bool world_done;
    task_t task;
    int step;
    line_t lines[MAX_LINES];        // finished tasks
    int num_lines;
} state;

static int num_steps(task_t task) {
    switch (task) {
        case TASK_TEXTURES: return MATERIALS_NUM_STEPS;
        case TASK_LEAVES: return FOLIAGE_NUM_STEPS;
        case TASK_TREES: return vegetation_num_steps();
        case TASK_MESHES: return BUILDINGS_NUM_STEPS;
        default: return 1;
    }
}

static void add_line(const char* name, const char* text) {
    if (state.num_lines < MAX_LINES) {
        line_t* line = &state.lines[state.num_lines++];
        line->name = name;
        snprintf(line->text, sizeof(line->text), "%s", text);
    }
}

static void finish_task(task_t task) {
    char buf[80] = "";
    switch (task) {
        case TASK_TEXTURES: {
            const material_views_t views = materials_views();
            render_set_materials(views.color, views.normal);
            snprintf(buf, sizeof(buf), "%d for ground, houses and bark", NUM_MATERIALS);
            break;
        }
        case TASK_LEAVES: snprintf(buf, sizeof(buf), "%d kinds of twigs and plants", NUM_FOLIAGE_CELLS); break;
        case TASK_TREES: snprintf(buf, sizeof(buf), "%d models", vegetation_num_steps() - 2); break;
        case TASK_MESHES: snprintf(buf, sizeof(buf), "done"); break;
        case NUM_TASKS: break;
    }
    add_line(tasks[task].name, buf);
}

static void run_step(void) {
    if (!state.world_done) {
        state.world_done = !worldgen_step();
        worldgen_text_t result;
        if (worldgen_result(&result)) {
            add_line(result.task, result.detail);
        }
        return;
    }
    switch (state.task) {
        case TASK_TEXTURES: materials_init(state.step); break;
        case TASK_LEAVES: foliage_init(state.step); break;
        case TASK_TREES: vegetation_init(state.step); break;
        case TASK_MESHES:
            buildings_init(state.step);
            if (state.step == 0) {
                props_init();
                rocks_init();
            }
            break;
        case NUM_TASKS: break;
    }
    if (++state.step == num_steps(state.task)) {
        finish_task(state.task++);
        state.step = 0;
    }
}

bool loading_update(void) {
    const uint64_t start = stm_now();
    const bool busy = state.task < NUM_TASKS;
    while (state.task < NUM_TASKS && stm_ms(stm_since(start)) < TIME_PER_FRAME) {
        run_step();
    }
    return busy;
}

static float progress(void) {
    if (!state.world_done) {
        return WORLD_TIME * worldgen_progress();
    }
    float res = WORLD_TIME;
    for (int i = 0; i < (int)state.task; i++) {
        res += tasks[i].time;
    }
    if (state.task < NUM_TASKS) {
        res += tasks[state.task].time * (float)state.step / (float)num_steps(state.task);
    }
    return res;
}

// What happens in the next frame, because the picture stays visible during that time.
static line_t next_line(void) {
    line_t line = { .name = "" };
    if (!state.world_done) {
        const worldgen_text_t next = worldgen_next();
        line.name = next.task;
        snprintf(line.text, sizeof(line.text), "%s", next.detail);
        return line;
    }
    if (state.task == NUM_TASKS) {
        line.name = "scene";
        snprintf(line.text, sizeof(line.text), "waking up");
        return line;
    }
    line.name = tasks[state.task].name;
    const char* detail = "";
    switch (state.task) {
        case TASK_TEXTURES: detail = materials_step_name(state.step); break;
        case TASK_LEAVES: detail = foliage_step_name(state.step); break;
        case TASK_TREES: detail = vegetation_step_name(state.step); break;
        case TASK_MESHES: detail = "walls and roofs"; break;
        case NUM_TASKS: break;
    }
    snprintf(line.text, sizeof(line.text), "%d/%d %s", state.step + 1, num_steps(state.task), detail);
    return line;
}

void loading_draw(float text_scale) {
    render_begin_loading_pass();
    float scale = text_scale * sapp_dpi_scale();
    if (sapp_widthf() / scale < 8.0f * (float)NUM_COLUMNS) {
        // smaller letters on a phone
        scale = sapp_dpi_scale();
    }
    const float w = sapp_widthf() / scale, h = sapp_heightf() / scale;
    sdtx_canvas(w, h);
    // the list grows downwards, the title doesn't move
    const float left = floorf(0.5f * (w / 8.0f - (float)NUM_COLUMNS));
    const float top = floorf(0.5f * (h / 8.0f - (float)NUM_ROWS));
    sdtx_origin(fmaxf(left, 1.0f), fmaxf(top, 1.0f));
    sdtx_home();
    sdtx_color3b(220, 205, 170);
    sdtx_puts("Miriquidi - Schwarzenberg, 1450\n\n");
    sdtx_color3b(130, 140, 110);
    for (int i = 0; i < BAR_WIDTH; i++) {
        sdtx_putc((float)i < progress() * (float)BAR_WIDTH ? '#' : '.');
    }
    sdtx_puts("\n\n");
    sdtx_color3b(95, 103, 82);
    for (int i = 0; i < state.num_lines; i++) {
        sdtx_printf("%-*s%s", NAME_WIDTH, state.lines[i].name, places_ascii_name(state.lines[i].text));
        // the font has no space between the lines
        sdtx_crlf();
        sdtx_move_y(0.4f);
    }
    const line_t next = next_line();
    sdtx_color3b(190, 185, 150);
    sdtx_printf("%-*s%s", NAME_WIDTH, next.name, places_ascii_name(next.text));
    sdtx_draw();
    logo_draw(sapp_height(), sapp_dpi_scale());
    sg_end_pass();
    sg_commit();
}
