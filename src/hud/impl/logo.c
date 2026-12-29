// LLM maintained
#include <stdint.h>
#include "sokol_gfx.h"
#include "hud/logo.h"
#include "render/gfx_texture.h"
#include "base/common.h"
#include "logo.glsl.h"

// "Made with" in single pixels, then the logo in blocks of 2x2 pixels, plus one pixel for the shadow
#define BLOCK (2)
#define TEXT_COLUMNS (41)
#define COLUMNS (38)
#define ROWS (7)
#define LOGO_X (TEXT_COLUMNS + 6)
#define WIDTH (LOGO_X + BLOCK * COLUMNS + 1)
#define HEIGHT (BLOCK * ROWS + 1)
#define MARGIN (12.0f)      // the size and the margin are also in web/shell.html

static struct {
    sg_pipeline pip;
    sg_bindings bind;
} state;

static const char* text[ROWS] = {
    "#...#.........#................#..#..#...",
    "##.##.........#...................#..#...",
    "#.#.#..##...###..##......#...#.#.###.###.",
    "#.#.#....#.#..#.#..#.....#...#.#..#..#..#",
    "#...#..###.#..#.####.....#.#.#.#..#..#..#",
    "#...#.#..#.#..#.#........#.#.#.#..#..#..#",
    "#...#..###..###..###......#.#..#..##.#..#",
};

static const char* pattern[ROWS] = {
    ".####....###...###..##...###...####...",
    "##..##..##.##...##..##..##.##...##....",
    "##.....##...##..##.##..##...##..##....",
    ".####..##...##..####...##...##..##....",
    "....##.##...##..##.##..##...##..##...#",
    "##..##..##.##...##..##..##.##...##..##",
    ".####....###...###..##...###...#######",
};

static bool is_set(int x, int y) {
    if (x < 0 || y < 0 || y >= BLOCK * ROWS || x >= LOGO_X + BLOCK * COLUMNS) {
        return false;
    }
    if (x >= LOGO_X) {
        return pattern[y / BLOCK][(x - LOGO_X) / BLOCK] == '#';
    }
    // both stand on the same line
    const int text_y = y - (BLOCK - 1) * ROWS;
    return x < TEXT_COLUMNS && text_y >= 0 && text[text_y][x] == '#';
}

void logo_init(void) {
    static const uint8_t colors[ROWS][3] = {
        { 0xFF, 0x70, 0x43 }, { 0xFF, 0xA7, 0x26 }, { 0xFF, 0xEE, 0x58 }, { 0xD4, 0xE1, 0x57 },
        { 0x9C, 0xCC, 0x65 }, { 0x66, 0xBB, 0x6A }, { 0x42, 0xA5, 0xF5 },
    };
    static const uint8_t text_color[3] = { 235, 235, 225 };
    static const uint8_t shadow[3] = { 0x11, 0x14, 0x16 };
    static uint8_t pixels[HEIGHT][WIDTH][4];
    for (int y = 0; y < HEIGHT; y++) {
        for (int x = 0; x < WIDTH; x++) {
            const bool front = is_set(x, y), back = is_set(x - 1, y) || is_set(x, y - 1) || is_set(x - 1, y - 1);
            const uint8_t* color = x < LOGO_X ? text_color : colors[clampi(y / BLOCK, 0, ROWS - 1)];
            for (int i = 0; i < 3; i++) {
                pixels[y][x][i] = front ? color[i] : shadow[i];
            }
            pixels[y][x][3] = front || back ? 255 : 0;
        }
    }
    const gfx_texture_t tex = gfx_texture_create(&(gfx_texture_desc_t){
        .width = WIDTH,
        .height = HEIGHT,
        .data = pixels,
        .size = sizeof(pixels),
        .label = "logo",
    });
    state.bind.views[VIEW_logo_map] = tex.view;
    state.bind.samplers[SMP_logo_smp] = sg_make_sampler(&(sg_sampler_desc){ .label = "logo-sampler" });
    state.pip = sg_make_pipeline(&(sg_pipeline_desc){
        .shader = sg_make_shader(logo_shader_desc(sg_query_backend())),
        .label = "logo-pipeline",
    });
}

void logo_draw(int framebuffer_height, float scale) {
    const float w = WIDTH * scale, h = HEIGHT * scale, margin = MARGIN * scale;
    sg_apply_viewportf(margin, (float)framebuffer_height - margin - h, w, h, true);
    sg_apply_pipeline(state.pip);
    sg_apply_bindings(&state.bind);
    sg_draw(0, 3, 1);
}
