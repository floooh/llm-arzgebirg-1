# Miriquidi

A walkable piece of the Ore Mountains around Schwarzenberg in the 15th century. The terrain uses real elevation data,
everything else is procedural. Written in C with the sokol headers, runs natively and in the browser with WebGL2.

Read `docs/spec/README.md` before larger changes. When a change affects something described in `docs/spec/`, update it
in the same change, especially `docs/spec/status.md`.

## Build and run

```
./fibs config macos-ninja-release   # the default. Also: macos-ninja-debug, with validation
./fibs build
./fibs run miriquidi                # or miriquidi-ui, with the debug UI
```

- Other backends, defined in `fibs.ts`: `emsc-wgpu-*` (WebGPU), `emsc-wgpu-basic-*` (WebGPU, but draws like the WebGL2
  version), `win-vk-*` and `linux-vk-*` (Vulkan).
- `./fibs emsdk install` is needed once for the web version.
- `./fibs webpage build` builds the complete web page with all three web versions in `.fibs/webpage/`, the active config
  stays the same. `./fibs webpage serve` shows it in the browser.
- After changing `fibs.ts` (for instance for a new source file), run `./fibs config [name]` again.
- There are two versions, see "Two versions" in `docs/spec/rendering.md`: WebGL2, and `compute` with storage buffers for
  WebGPU and Vulkan. With Metal, `macos-basic-*` is the first one and `macos-*` the second one.
- `macos-xcode-*` and `macos-basic-xcode-*` create an Xcode project, `./fibs open` opens it.
- `macos-sanitize-ninja-debug` and `macos-basic-sanitize-ninja-debug` have ASan and UBSan, `macos-analyze-xcode-debug`
  and `macos-basic-analyze-xcode-debug` run the static analyzer of clang on each file, see "Check your changes".
- Metal is the reference on macOS. WebGL2 must be tested in a real browser, there's no native GL config.
- Don't edit anything in `.fibs/`, and don't edit `ext/vecmath.h`.
- All command line args (URL args in the browser) are described in `src/app/args.h`.

## Check your changes

- Debug build without warnings and without validation errors from sokol: `MTL_DEBUG_LAYER=1` also enables the
  validation of Metal.
- After larger changes in C code, run the program with the `macos-sanitize-ninja-debug` config: walk, fly, open the map,
  visit several places. `mapdump` creates the whole world in a few seconds. An error in memory stops the program,
  undefined behavior only prints `runtime error`. `UBSAN_OPTIONS=print_stacktrace=1` shows where it comes from. Don't
  use `strict_string_checks=1`, ASan then stops in the PDF code of macOS, which loads an icon for the window.
- Building with `macos-analyze-xcode-debug` prints the warnings of the static analyzer. Only files which are compiled
  again are checked. Our own code has no warnings, the ones from Dear ImGui can be ignored. If a warning is wrong
  because the callers rule this case out, add an `assert()` as a hint.
- Take a picture and look at it: `miriquidi shot=/path/file.tga place=Raschau hour=18 hud=off`. This needs Metal.
- `tools/screenshots.py` takes the pictures in `docs/images/` again, with the views in `docs/spec/screenshots.md`. Add
  each new picture there.
- `mapdump file.tga [x z size]` draws a map without the renderer, for changes in `src/world/`. It's in
  `tools/`, next to the scripts which create the data, and only uses `world` and `procgen`.
- `sounddump file.wav` writes what one hears at a place, or the calls of one animal, and `tools/spectrogram.py` makes
  pictures of it, see "Checking the sounds" in `docs/spec/sound.md`. Use it instead of playing sounds, and start the
  program with `sound=0` for tests.
- `miriquidi-ui` has sliders for many values. Values which are worth to change are parameters, see "Debug UI" in
  `docs/spec/rendering.md`.
- `stats=on` shows the frame time, `walk=on` walks straight ahead.

## Measure GPU time on a Mac

Milliseconds can't be compared, because the GPU changes its clock all the time: from 1296 down to 389 MHz on an M1 Pro.
With the limit of the display, or only a pause of a few milliseconds between two frames, the same frame takes up to
twice as long. **Compare clock cycles instead** (GPU time x real clock), they stay the same within about 2 %.

This is for experiments in a copy of the project, not for the program itself, because IOReport is a private API and
the time of a command buffer needs a change in `sokol_gfx.h`:

1. Draw offscreen into `screenshot_pass()` in a loop, not in the frame callback: no display, no limit, no pauses. Each
   frame needs its own `@autoreleasepool`, and the wait for its command buffer must be inside of it.
2. The GPU time of a frame is `GPUEndTime - GPUStartTime` of its `MTLCommandBuffer`, after `waitUntilCompleted`.
3. The real clock comes from IOReport, without root. Link with `-lIOReport` and the frameworks IOKit and
   CoreFoundation, and declare the functions yourself, there's no header:
   - `IOReportCopyChannelsInGroup()` with the group "GPU Stats" and the subgroup "GPU Performance States", then
     `IOReportCreateSubscription()`.
   - `IOReportCreateSamples()` before and after the measured frames, and `IOReportCreateSamplesDelta()` for both.
   - The channel `GPUPH` in it has the time in each state (`IOReportStateGetResidency()`). Leave out `OFF`, `IDLE` and
     `DOWN`. The others are P1, P2 and so on, from the lowest clock to the highest.
   - Their frequencies are in the I/O registry: `voltage-states9` of the `pmgr` device (`AppleARMIODevice`), pairs of
     32 bit values with Hz and mV. The first pair can be 0 Hz, then P1 is the second one.
   - The clock is the average of the frequencies, weighted with these times.
4. Compare two versions in the same process: old, new, old, with about 5 frames each after 4 frames to warm up. Use the
   median of each, and of at least 4 rounds. Differences below 4 % of a frame are noise.
5. Wait until nothing is loading (`state.missing == 0`), otherwise the first frames are too slow. To find single slow
   frames, walk with a fixed time step and look at the maximum, not only at the average.
6. For the time of each pass, use an `MTLCounterSampleBuffer` with timestamps at the start and end of the vertex and
   fragment stage. The passes overlap, so their sum is more than the frame.

Leaving out a system shows what it costs, but not what it's worth: also compare the pictures. An Apple GPU doesn't shade
hidden pixels, so other GPUs can behave differently, and WebGL2 has to be measured on its own.

A slow place for tests, with `hour=15 weather=0.3`: a creek in the forest (`x=-3826 z=-2761 yaw=178 pitch=-10`), with 11
to 13 million cycles. A normal view takes about 8 million at 1512x900 (6 ms at the full clock of an M1 Pro). For the
overdraw of plants, use the grain fields north of Grünhain (`x=-580 z=-3650 yaw=315` and `x=-340 z=-3890 yaw=315`).

## Structure

`src/main.c` is the program: the start, the main loop and the events.

Each directory in `src/` is a subsystem. The headers directly in it are its public interface, nothing else is there.
All source files, shaders and internal headers are in `impl/`, and only files of the same subsystem may include them:

```
src/world/ground.h                      public: height of the ground
src/world/impl/ground.c
src/world/impl/ground_internal.h        the rest of ground.c, for other files in src/world/
src/world/impl/towns.c, towns.h         a helper, nobody outside knows it
```

- Public functions start with the name of their header or of the thing they are about: `ground_height()` is in
  `world/ground.h`, `bridge_height()` in `procgen/building.h`.
- Only what another subsystem really uses is public.
- Order in a public header: types with their constants, then functions, then inline helpers.
- `render/common.glsl` and `sky/sky.glsl` are also public, the shaders of other subsystems include them.
- A subsystem has one task which fits into one sentence. Its size alone isn't a reason to split it.
- What something looks like (`procgen`), where it is (`world`) and how it's drawn are separate. Special cases like the
  monastery are parameters or types in `procgen`, it doesn't know their position.

Each subsystem may only include headers from the ones below it:

| Directory | Content |
| --- | --- |
| `hud` | what is in front of the picture of the world: text, logo, loading screen, debug UI |
| `player` | who looks at the world, and from where: input, walking, camera, camera moves |
| `collision` | keeps the player out of buildings, rocks and trees. No rendering |
| `sound` | what one hears: wind, water, insects and birds. Only its `sound.c` uses sokol |
| `map` | the hiking map of the player: drawing, font, texts for visitors. Doesn't use `render` and `gfx` |
| `vegetation`, `buildings`, `water`, `terrain` | what is drawn, and with how much detail, each with its own shaders |
| `sky` | what is in the sky, and what light comes from it: sun, moon, stars, clouds, colors of the light |
| `render` | how a picture of the world is made: passes, view, shadows, light in the air, shared shader code in `common.glsl` |
| `text` | language of the player, names and descriptions of places. No rendering |
| `world` | the world itself: elevation, streams, roads, settlements, land use. No rendering |
| `procgen` | what an oak, a house or a rock looks like: creates meshes and painted textures in memory. Knows nothing about places. No rendering |
| `app` | how the program is started and configured: args, settings, differences of the web page, screenshots |
| `gfx` | puts vertices and pixels on the GPU, and creates textures for render passes. Only uses sokol_gfx.h |
| `base` | math, random numbers, noise, numbers from text |

The public headers of `render` only use sokol_gfx.h, no other sokol headers. `procgen`, `text` and `world` don't use
sokol or `gfx` at all. `render` doesn't include anything from `world`.

## sokol rules

- WebGL2 is the lowest common denominator: no compute shaders, no storage buffers, no base instance, no views of
  single mip levels for textures. Exceptions are the files `*_compute.c` and `#if COMPUTE` in shaders.
- No reserved words of WGSL as names in shaders, for instance `from` or `macro`: sokol-shdc accepts them, but WebGPU
  fails at runtime.
- All sokol objects have a `.label`.
- Meshes from `procgen` are drawn with `render/objects.h`, see "Two versions" in `docs/spec/rendering.md`.
- Create textures from memory with `gfx_texture_create()`, and textures for render passes with `gfx_target_create()`.
  Exceptions are `map`, which uses sokol directly, and the impostors with their mip levels.
- Create pipelines for the scene and the shadow maps with `render_make_pipeline()`.
- Shaders with `common.glsl` can't use uniform block slots 0 and 1, view slots 0 to 4 and 13 to 15, and sampler slots 0
  to 3. With `fs_soil` (houses, trees and rocks) or `vs_soil` (plants) also not view slots 11 and 12, and sampler slot
  6. With `vs_block` also not uniform block slot 2. Storage buffers have the view slots from 16 on.
- Every vertex shader for the scene or shadow maps needs `@glsl_options fixup_clipspace`, and `to_clip()` for the
  position.
- Use the generated `ATTR_*`, `UB_*`, `VIEW_*` and `SMP_*` constants. Only shaders for `render/blocks.h`,
  `tiles.h` and `meshes.h` have fixed locations for their attributes, in the order of the vertex layout.
- Rendered textures are upside down in GL, see `cell_uv()` in `vegetation.glsl`. In C `origin_top_left` of
  `sg_query_features()` is false then.
- Data which changes in each frame goes into a buffer with `.write_transient`.

## C style

- C11 without compiler extensions (only the Metal part of `screenshot.c` is Objective-C). No new dependencies without
  asking. Dear ImGui is only for `miriquidi-ui`, only `src/hud/impl/ui*.c` use it.
- One `static struct { ... } state;` for each module, everything which isn't in the header is `static`.
- Data which stays for the whole run and has a known maximum size is a fixed array in `state`, with an `assert()` when
  it's full. The heap is for temporary data, for meshes and textures, and when the size comes from another list.
- One style for the same kind of thing, not a fixed array next to a pointer for two similar lists.
- An enum has its own type, and parameters and fields use this type instead of `int`.
- Names say what something is, and don't mean something else to a C programmer: `priority_queue_t`, not `heap_t`. In
  `world`, `place_...()` puts buildings and props somewhere, `add_...()` adds an item to a list or to the ground.
- No unused includes.
- Designated initializers, `const` for locals which don't change, `(void)` for empty parameter lists.
- `snake_case`, types end with `_t`, macros are `UPPER_CASE` with values in parentheses.
- 4 spaces, at most 120 characters, always braces, one statement per line (except short `case` lines).
- Math: `vm_*()` functions, at most two levels deep, more makes the generated code huge. Vectors are rows:
  `vm_mul(a, b)` is first a, then b.
- The first line of each file is `// LLM maintained`.
- Comments are short, in simple English, and explain why.
