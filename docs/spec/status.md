# Status

| Requirement | Status |
| --- | --- |
| R1 walkable terrain, 10x10 km | done |
| R2 real elevation data | done |
| R3 15th century, Schwarzenberg | done, see [history.md](history.md) |
| R4 laptop, WebGL2, GitHub Pages | done: https://floooh.github.io/llm-arzgebirg-1/, updated by starting the workflow `deploy.yml` |
| R5 few assets | done: three files with 480 KB, 83 KB and 54 KB |
| R6 look | done, see the ideas below |
| R7 terrain engine, rivers | done |
| R8 vegetation engine | done |
| R9 civilization engine | done |
| R10 sokol, C | done |
| R11 documentation | done |
| R12 walking speed | done, running is 15 m/s |
| R13 start | done |
| R14 real positions | done, also streets, roads, churches and mines, see [places.md](places.md). Data is in `src/world/impl/layout.c` |
| R15 names of places | done, in the direction where they are (`labels.c`). Towns and mountains are more important than villages |
| R16 greens and trees | done, see "Trees" in [rendering.md](rendering.md) and [colors.md](colors.md) |
| R17 DPI and text | done, see `HUD_TEXT_SCALE` in `src/hud/hud.h` |
| R18 rough place | done, see "Mood" in [rendering.md](rendering.md) |
| R19 forest cover | done from a coarse map, see [history.md](history.md). Detailed maps from 1586 or 1800 aren't used yet |
| R20 contrast | done, see `tonemap()` in `post.glsl` |
| R21 species and bark | done, see "Trees" in [rendering.md](rendering.md) and [history.md](history.md) |
| R22 logo | done, `src/hud/impl/logo.c` and `web/shell.html` |
| R23 debug UI | done, see "Debug UI" in [rendering.md](rendering.md), the start page has a link to it for each version |
| R24 attract mode | done, 49 views (5 at night) in `src/player/impl/attract.c`, see below |
| R25 light on plants | done, see "Light on leaves" in [rendering.md](rendering.md) |
| R26 look of the trees | done, the shapes were compared with photos |
| R27 ecosystems | done, see `src/vegetation/impl/habitat.c` and "Where trees grow" in [history.md](history.md) |
| R28 lines of trees | done, see "Where trees are planted" in [rendering.md](rendering.md) |
| R29 fullscreen button | done, `web/shell.html` calls `toggle_fullscreen()` in `src/main.c`. Not on iPhones |
| R30 surroundings | done, see "Surroundings" in [world.md](world.md). 20 km are measured in the game, 28 km in reality |
| R31 heights with 5 m | done, see "Elevation" in [world.md](world.md) |
| R32 light and air | done, see "Light", "Haze, fog and rays" and "Clouds" in [rendering.md](rendering.md), and [colors.md](colors.md). Not tested on phones |
| R33 structure of open land | done, see "Terrain" in [rendering.md](rendering.md). Not tested on phones |
| R34 narrow fields, small things | done, see "Land use" in [world.md](world.md) and "Buildings" in [rendering.md](rendering.md) |
| R35 rocks | done, see "Rocks" in [world.md](world.md) and "Terrain" in [rendering.md](rendering.md) |
| R36 layout of the fields | done, see "Settlements" in [world.md](world.md) |
| R37 Scheibenberg | done, see "Rocks" in [world.md](world.md). The famous part of the cliff is behind the border of the map |
| R38 inside of forests | done, see "Trees" in [rendering.md](rendering.md) |
| R39 roads and streams | done, see "Roads and streams" in [rendering.md](rendering.md). Not yet: the ground of villages and towns |
| R40 map | done, see "Map" in [rendering.md](rendering.md). Only three rivers have names |
| R41 texts for tourists | done, `src/map/impl/guide.c`, with legends from [Kö] in [places.md](places.md). Most rocks only have a general text |
| R42 large mine | done, see "Settlements" in [world.md](world.md) and "The large mine" in [places.md](places.md) |
| R43 deserted village | done, `init_deserted()` and `add_old_fields()` in `settlement.c` |
| R44 buildings | done, also plastered walls, dry stone walls, and a soft edge in the ground, see "Houses" in [world.md](world.md) and [places.md](places.md), "Buildings" in [rendering.md](rendering.md). Not yet: rooms which can be entered |
| R45 legends and landmarks | done, table in `layout.c`. No legend was found for the Eduardstein |
| R46 graveyards, gardens, orchards, Erla | done, see "Settlements" in [world.md](world.md). What's made up is in [places.md](places.md) |
| R47 German | done, see "Map" and "Web pages" in [rendering.md](rendering.md). The start page uses the language of the browser |
| R48 Galgenberg | done, `add_court_place()` in `settlement.c` |
| R49 stars | done, see "Night sky" in [rendering.md](rendering.md). The planets are only exact in the first night |
| R50 moon | done, see "Night sky" in [rendering.md](rendering.md), also its phases and the light |
| R51 text on the map | done, `fit_glyph()` in `map.c`, see "Map" in [rendering.md](rendering.md) |
| R52 bridges | done, `crossings.c` and `bridge_mesh.c`, see "Roads" in [world.md](world.md) and "Stone bridge" in [places.md](places.md). 2 of 52 bridges are at 74 and 75 degrees, the others are closer to 90 |
| R53 northern gate | done, the path climbs about 18 % (before: up to 80 %) |
| R54 haycocks and sheaves | done, `scatter.c` |
| R55 smaller logo | done, `logo.c` and `web/shell.html` |
| R56 Elterlein | done, also for Grünhain, see "Settlements" in [world.md](world.md) and "Elterlein" in [places.md](places.md) |
| R57 gardens in Schwarzenberg | done. The graveyard was already at the right place, inside of the wall |
| R58 bridge on the map | done, "Steinerne Brücke" in `layout.c` and `guide.c` |
| R59 monastery | done, `towns_init_monastery()` in `towns.c`, `monastery_mesh.c` and `garden_mesh.c`, see "Grünhain monastery" in [places.md](places.md). Since January 2027, the church and the cloister follow the plan of the excavations |
| R60 flowers | done, wig knapweed, harebell, yarrow and goldenrod, see "Flowers" in [history.md](history.md) |
| R61 pictures and other plants | done, see "Other plants" in [history.md](history.md) |
| R62 levels of detail | done, see "Trees" in [rendering.md](rendering.md). Birch, alder and apple still differ by up to 10 % |
| R63 spruces and firs | done, see "Variation" in [rendering.md](rendering.md) |
| R64 travel guide, British spelling | done, `guide.c` |
| R65 night picture | done |
| R66 old pictures of trees | done |
| R67 height of the grain | done, see "Medium distance" in [rendering.md](rendering.md) |
| R68 ball and cross on the spires | done, `spire_top()`, see "Churches" in [places.md](places.md) |
| R69 faster loading | done, see "Speed" in [world.md](world.md) |
| R70 day and weather | done, see "Day and weather" in [rendering.md](rendering.md) |
| R71 start page | done, `web/index.html`, see "Two versions" in [rendering.md](rendering.md) |
| R72 detail on the ground | tried and removed, see "No clutter on the ground" in [decisions.md](decisions.md). What's left are the short grass and the flowers beside the roads, see "Small plants" in [rendering.md](rendering.md) |
| R73 pages about history and generation | done, `web/history.html` and `web/making.html`, see "Web pages" in [rendering.md](rendering.md) |
| R74 phones and tablets | done, see "Touch screens" in [rendering.md](rendering.md). Works well on a Pixel 10a with Chrome, WebGPU and low quality |
| R75 buttons on the map screen | done, `add_panel()` in `map.c`, see "Map" in [rendering.md](rendering.md) |
| R76 sound | experiment in the branch `sound-experiment`, see [sound.md](sound.md). Not tested in a browser |
| R77 button and slider for the sound | done, `set_sound()` in `src/main.c`, `add_slider()` in `map.c`, `web/shell.html` |

## Attract mode

- Starts directly after loading, or after 30 seconds if the args select a view. Later always after 30 seconds without
  input. The C key starts it at once, also with `attract=0` and in `miriquidi-ui`.
- Doesn't start by itself with `attract=0`, `walk=on` and `shot=`, and not in `miriquidi-ui`, because there you often
  only look at a picture.
- The first view is always over the starting point in Bermsgrün, with the same light as the start.
- A click or a tap ends it, and the player continues on the ground below the camera, in the same direction and with the
  same time of day and weather (`start_here()`). A key also ends it, but goes back to where the player was before. Both
  do nothing else. Moving the mouse doesn't end it. While walking, only a locked mouse counts as input.
- The text at the top describes the middle of the camera move: the next place, and the town, mountain or village in
  this direction (`places_describe()`). The place isn't always visible, for instance in a forest.
- Until then, the player and the settings stay unchanged, only the camera, time of day and weather are different.
- Everything for the next view is created while the screen is black, this takes 150 to 220 ms in Chrome.
- Five views are at night: the Milky Way, the moonrise, Schwarzenberg, Orion, and the Schwarzwasser with its bridge. The
  bridge is also there at daytime, from the other side. The other views are from the time before R39 and R44.
- After the first view, views of the landscape and of landmarks (towns, castle, monastery, churches, mines, iron works,
  rocks, the gallows) alternate. For a landmark, the camera moves on a circle around it, and the text has its name.
- Landmarks are only shown from the air, from a distance of at least 140 m, only the rocks (80 to 110 m) and
  the gallows at dawn (20 to 30 m) are closer.

## Measured

For the amount of data in each frame see [optimizations.md](optimizations.md).

Apple M1 Pro, Chrome, 1280x720, WebGL2: 60 frames per second. Without the limit of the browser, a frame takes 5.4 to
8.3 ms (at 1600x813: start 6.2, beech forest 8.3, village 5.4). Loading takes 4.9 seconds on the CPU, 8.5 seconds
before R69 (average of 4 runs each). The flag `-msimd128` made no difference for loading and for the frames, but the
WASM file was 0.3 MB larger, so it isn't used. The other times here are from before the real layouts were added,
creating the world takes about 0.6 seconds longer since then, because of the surroundings and the heights with 5 m.
The new light, haze and clouds (R32) take 0.5 ms (start) to 2 ms (dense forest) longer at 1600x900, `quality=0` is
about 2 ms faster than the default. The shadows in the distance and the structure of open land (R33) take 1.7 ms
(start), 0.8 ms (dense forest) or 0.5 ms (start with `quality=0`) longer. With the structure in the maps instead of
the shader (R34), it's 0.6 to 0.8 ms faster again, including the narrow fields and the small things in them. Creating
the world takes 0.1 seconds longer. The rocks (R35) take 0.2 ms (start) to 0.5 ms (in front of the Ottenstein) longer.
In front of the Scheibenberg, the columns (R37) are 1.3 to 2 ms faster than the gneiss was before.

Forests with more space, high crowns and a bare floor (R38), native with Metal on the same computer at 1500x900,
without the limit of the display:

| milliseconds per frame | before | high crowns | closed canopy |
| --- | --- | --- | --- |
| firs (attract view 24) | 9.1 | 5.6 | 5.6 |
| old forest (28) | 7.7 | 5.9 | 6.6 |
| beeches (4) | 7.5 | 5.2 | 6.0 |
| glade (36) | 8.3 | 6.9 | 7.3 |
| start | 4.6 | 4.2 | 4.5 |

The last column is with wider crowns, no holes in the canopy, and a closed edge with bushes, which are 36 % more trees.
The largest single part was the first shadow map (1.4 ms, now 0.2 to 0.3 ms). Drawing the terrain after the trees, or
changing to simple meshes and impostors at a shorter distance, made no difference on this GPU.

Ruts, stream beds and stones (R39), also native at 1500x900: in a stream 9.0 ms (before: 6.8), in the Schwarzwasser 8.8
(6.8), at a creek in the forest 7.3 (6.2), on the salt road 4.5 (4.0), in a village street 4.5 (3.8), no difference in
the forest. A chunk of the terrain takes up to 0.8 ms on the CPU (before: 0.6).

The map (R40) takes about 0.3 ms on the GPU while it's open, and 40 ms at the start (native, 1500x900).

The new buildings (R44) and the wider rivers, native at 1500x900: in the market of Schwarzenberg 4.4 ms (before: 3.3),
above Beierfeld 5.3 (4.4), in Raschau 4.8 (5.5, but another view because the farms have moved). A mesh with all details
takes up to 1.6 ms on the CPU. Creating the world takes 2.7 seconds, the buildings are only 25 ms of it.

Where the time of a frame goes, native at 1500x900, measured by leaving out one part at a time (milliseconds):

| view | frame | terrain and rocks | trees and plants | without everything |
| --- | --- | --- | --- | --- |
| firs | 6.3 | 1.1 | 2.0 | 1.4 |
| start | 4.7 | 1.3 | 1.2 | 1.4 |
| creek in the forest | 10.4 | 3.0 | 2.4 | 1.4 |
| Schwarzenberg | 5.5 | 1.9 | 1.6 | 1.4 |

Shadows, water, sky, haze and buildings are mostly below 0.5 ms each. At the creek, the close shadow map takes 1.5 ms
and the water 1.2 ms. The CPU needs about 2 ms for a frame in Chrome.

The soil map (see "The edge in the ground" in [rendering.md](rendering.md)) was drawn again in each frame while anything
was loading. Now it's only drawn when the ground nearby has changed, and has 256x256 pixels instead of 1024x1024.
Running for 20 s, in million clock cycles of the GPU (see "Measure GPU time on a Mac" in `AGENTS.md`), at 1512x900:

| | average | slowest frame | frames which take 2 million cycles more than their neighbors |
| --- | --- | --- | --- |
| Raschau, with clutter | 9.3 | 16.9 | 135 of 1200 |
| Raschau, without clutter, with the new soil map and short grass | 8.5 | 11.8 | 5 |
| Grünhain, with clutter | 12.1 | 20.0 | 220 |
| Grünhain, without clutter, with the new soil map and short grass | 10.9 | 16.0 | 15 |

The night sky (R49) stays at 60 frames per second in Chrome (1280x720), its cost on the GPU wasn't measured.

The download has 2.1 MB, or 1.1 MB with HTTP compression. `miriquidi-ui` has 2.8 MB.

## Not tested

- the Vulkan configs (`linux-vk-*`, `win-vk-*`): only the shaders were compiled, on macOS
- Windows and Linux, other browsers than Chrome, integrated Intel or AMD GPUs
- iPhones, iPads, and phones which are slower than a Pixel 10a

## Next

- Low quality is meant for phones. Since 1 January 2027 it needs only half of the GPU time in the forest, see "Low
  quality on a small screen" in `optimizations.md`. It runs well on a Pixel 10a, but wasn't measured there. In open
  land, the triangles are still the largest part.
- Idea for the Roter Berg: add the rocks from the LIDAR relief, and turn the open cuts into the same direction,
  from northwest to southeast, see [places.md](places.md).
- Idea for the tin field near Breitenbrunn: a place at a creek where the ore was washed, and a smelter. Both are
  mentioned in 1413, but nobody knows where they were, see [places.md](places.md).
- Ideas from a documentary, see [18] in [colors.md](colors.md): uncut hay meadows with reddish brown seed heads, pale dry
  grass next to fresh green on the ridges, high herbs along forest tracks, and more around the small mines, for instance
  a wreath of logs with a ladder on the heaps, stumps, cut wood and bare earth.
- More detail for the ground in villages and towns, for instance paved streets.
- The attract mode could show villages at close range.
- Optimization to try: a pass which only draws the depth of the scene first, so that the expensive shaders run only for
  visible pixels. Most useful in dense forest. The leaves need the same alpha-to-coverage in both passes, and all
  vertices are processed twice, so measure it in Chrome at the start, in the beech forest and in a village.
- Optimization to try, low priority: the terrain shader at a creek in the forest. Terrain and rocks take 3.0 ms there,
  but only 1.1 to 1.9 ms in the other views (see "Measured"). Only one creek was measured, and it isn't known yet which
  part of the shader is slow, so find this out first.
- Try to find a better hash function for the bind groups cache of WebGPU in `sokol_gfx.h` (`_sg_wgpu_hash()`). With
  only about 40 bind groups, two of them still use the same slot after the first change of the light in the attract
  mode, and are created again in each frame. Their hashes have the same lowest 16 bits, so a larger cache doesn't help.
  In a simulation the hash was as good as a random one, so also look at the cache: each hash has only one possible slot.
- `blocks_write()`, `tiles_write()` and `meshes_write()` shouldn't create and destroy buffers. The compute version still
  does it after a jump to another place, when hundreds of things are created in one frame, and the WebGL2 version for
  every new one. Idea: only as many things in a frame as there are staging buffers, and the picture stays black until
  nothing is missing.

## Known problems

- **To do on 2 January 2027:** near the Ottenstein, a long beam of rock hangs in the air, seen from below in the forest.
  It's probably the skirt of a terrain chunk, and the chunk in front of it is missing. It doesn't look like the culling
  behind hills: a test at about 500 positions around the rock, with 24 directions each, found no visible chunk which was left
  out. But all chunks were loaded in this test, so look at chunks which are created while the player moves next. The
  exact position isn't known, "copy view" in `miriquidi-ui` would help.
- The rays of the sun in the air are still visible when the sun is behind a mountain. Idea: follow the ground from the
  camera towards the sun, as in `horizon.c`. Low priority.
- The large rocks (not the columns of the Scheibenberg) disappear at a distance of 1500 m, only the color of the ground
  is left.
- The Fichtelberg isn't visible from the start, a ridge with forest is in between.
- The surroundings have no streams, roads and villages. Reservoirs from the 20th century are still flat areas there.
- The borders between fields have steps from close up, because the map has pixels of 5 m.
- Nothing stops the player at sheaves and haycocks.
- The edges of trees are dotted for a few meters when they change the level of detail (at 30 m, and at 50 to 80 m).
- At the edges of raised fields, narrow strips jump when the terrain changes its level of detail.
- The view of a tree changes when the transition to another impostor side is visible.

## Ideas

- smoke from chimneys and kilns, turning mill wheels
- people, animals which can be seen, sounds of mills, smithies and farm animals
- rooms in the houses which can be entered: the plan (`house_plan()`) already has them
- interiors of the churches
