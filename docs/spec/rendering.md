# Rendering

## Frame

1. Two shadow maps (26 m and 150 m) in one 4096x2048 depth texture.
2. The scene with 4x MSAA: buildings, terrain, trees, plants, sky, water. The shaders already apply fog and
   tone mapping, so the target can be RGBA8.
3. Resolve, sharpening, vignette, HUD. The scene has at most 1.9 million pixels, larger displays are scaled.

Shadows which are further away come from the "sun map", a texture with the shadows of mountains and forests: 1024x1024
pixels for the map, and below it 512x512 for the surroundings, so that mountains outside also throw shadows into the
map. It's calculated on the CPU when the time of day changes.

About half of the time of a frame is the terrain shader. That's why terrain chunks and tiles with impostors are drawn
from front to back.

**Depth**: a 32-bit float depth buffer without reversed Z (WebGL2 can't do it), so two things keep thin layers like
windows and overlapping impostors from flickering:

- `to_clip()` in `common.glsl` subtracts the eye before the matrix is applied. A matrix with the position of the camera
  rounds the depth to a few centimeters, because world coordinates are up to 5000 m.
- The near plane is as far away as possible: about 1 m on open ground, 0.18 m next to a wall, 5 m from the air. It
  depends on the distance to the ground, buildings and trees (`clearance()` in `main.c`). Plants can be closer than
  that, they are cut off.

Windows and doors are 4.5 cm in front of the wall (`WINDOW_OFFSET` in `building_mesh.c`).

The clouds are noise which repeats after 16 cells (14.5 km), see `clouds()` in `common.glsl`. The sky calculates it for
each pixel, for the shadows of the clouds it's rendered into a 512x512 texture at the start.

## Terrain (`src/terrain/`)

A quadtree of chunks with 48x48 quads. The smallest chunks are 30 m wide (0.6 m between vertices). Vertices move
smoothly to the next lower level of detail, skirts hide the gaps between chunks. A limited number of chunks is created
per frame. The shader mixes painted materials by the maps from `landcover.c`, with noise at the borders. Beyond 2 km,
the terrain is raised by the height of the trees.

The surroundings have their own maps with large pixels (50 m). The shader bends the borders between the pixels with
noise and makes them narrow, otherwise fields next to the map would look blurred.

## Trees (`src/vegetation/`)

24 variants of 17 species, placed in tiles of 160 m. How they are built (`trees.c`):

- **Broadleaf trees**: the leaves come first, cards with a leafy twig (1.3 to 2 m) near the surface of the crown. Its
  shape is different for each species. The lowest branches of beech and maple rise into the crown (`rise`), and the
  leaves of a beech twig are in a plane (`flat`).
- **Wood of broadleaf trees** (`build_wood()`): a trunk with 4 to 8 large branches. Then each twig with leaves grows in
  a curve out of the best place on the wood which is already there. A branch is as thick as all of its side branches
  together. Without this, trees look like a bundle of sticks.
- Trunks and branches are continuous tubes (`mesh_pipe()`), separate parts would have cracks where they bend.
- **Spruce and fir**: each branch is a bent strip with the shape of a roof, the twigs of spruces hang down.
- Normals and occlusion depend on the position in the crown and in the bunch of leaves, not on the direction of the
  card. Cards which are seen from the edge fade out. Both hide that the leaves are painted on polygons.
- **Bark**: spruce (small scales), fir (light grey, small plates), beech (smooth), oak (deep furrows, also for linden),
  birch, aspen (dark diamonds), pine and sycamore maple have their own texture. Alder and apple use the one of spruce,
  rowan and hazel the one of beech, crack willow the one of oak and goat willow the one of aspen, with another tint
  (`bark_tint()`). The upper part of a pine is orange. The lower end of the trunks has moss
  in the north.
- Leaves have about the real size (10 cm) and the real brightness: they reflect only 1 to 8 % of the light. Brighter
  or more saturated greens quickly look like a cartoon.

| Distance | |
| --- | --- |
| up to 30 m | detailed mesh |
| up to 80 m | mesh with fewer cards, small trees change to it earlier |
| up to 2.1 km | impostor: image of the tree from the nearest of 4 sides, with normals, so it's lit like a mesh |
| further | part of the terrain |

In a transition, the next level appears before the old one disappears, with alpha-to-coverage and some dithering.
Impostors are rendered once at the start, into a texture with 4096x3072 pixels (134 MB with normals and mipmaps). Each
side exists twice: horizontal, and from 35 degrees above, for the view from a hill or from the air. The image is turned
to the camera around its center. In the second shadow map, trees are impostors which are turned to the sun. The
first one has meshes up to 48 m, and also impostors behind them, because shadows are long in the evening.
With more distance, fewer trees are drawn (sorted by a random rank), and they get slightly larger.

### Variation

An old beech forest has only one or two different meshes, so each tree gets its own color and brightness, a width
between 84 % and 122 %, and half of them are mirrored. `forest.c` chooses the values (`leaf_tint()`), meshes and
impostors use the same ones, so nothing changes in the transition. The color also changes slowly from stand to stand.
Conifers have less variation, yellow spruces look sick.

Extra views from above alone don't help against repetition, but the crowns look round and the trunks are hidden.

### Overdraw

A crown had up to 25 cards behind each other. Now it's 7 to 13, and about 3 of them are shaded:

- There are no leaves in the middle of a crown (`has_leaves()`), as in reality. It also makes the crown look better,
  because the branches and the sky are visible.
- The cards are as wide as the painted twig, calculated from the texture (`foliage_shape()`).
- The outer cards are drawn first (`sort_from_outside()`), and near trees before the ones behind them.
- The shader reads the other textures only after it's clear that a pixel isn't transparent.
- Branches end where the leaves hide them. The number of triangles was as important as the number of pixels.

### Light on leaves

- The foliage atlas has a second texture with the direction of each leaf and how much it's covered by other leaves.
- `crown_light()` is the light which gets into the crown: 1 at the surface, nearly 0 at the trunk.
- Leaves have small highlights, and some light shines through them.
- The eye gets used to the dark forest: the exposure slowly goes up below the trees (`update_adaptation()` in
  `main.c`).

### Where trees are planted

`habitat.c` decides which habitat a place has, and has a table with the share of each species, its light demand and the
height where it ends. A species grows in groups. Trees in the open are wide and have low branches. Young trees below a
closed canopy are only the ones which can live there. `forest.c` decides where something is planted:

- in the forest, and on the pasture in thickets, most of them next to a forest, with a few old trees between them
- inside of a forest, stands have a different age, young trees grow in the gaps, and some old trees are missing, so that
  the distances aren't regular
- a belt of shrubs at the edge of a forest
- lines along roads and streams, with long gaps
- between the strips and at the end of the fields, together with the stones which the farmers put there

`plants.c` uses the same habitats: blueberries and grass below spruce, little below beech, ferns at wet places, and
high grass and flowers at the edge.

Dead spruces grow in stands of their own. Boulders, stumps and fallen trees are placed like trees, but have no impostor.

## Mood

The colors were compared with photos of the real mountains (high moors, the summit of the Klinovec, meadows near
Oberwiesenthal). Typical colors on the screen (RGB): dry grass on a moor 97 90 68, a meadow in June 54 95 25 to
102 123 47, the edge of a spruce forest 17 18 13, a forest on the next slope 43 51 51. So:

- Meadows aren't an even green. Dry, green and dark patches change every few meters, and the grass grows in tufts.
- Forests are the darkest part of the picture. They are mixed like at that time: beech and fir in the valleys and on
  the slopes, more and more spruce on the heights.
- `weather=` goes from a clear sky (0) to heavy clouds (1), the default is 0.5. With clouds, the sun is weaker, the
  light from the sky is stronger and grey, there's more haze, mist in the valleys, and wind. The sun still breaks
  through in some places.
- Soil is grey-brown, roofs are weathered.

`tonemap()` in `common.glsl` is the last step for all colors: ACES, then a real white and an S-curve for more contrast,
which also makes the colors a bit stronger. Change the contrast there, not in the materials.

## Small plants (`plants.c`)

Grass, flowers, rye, oats, ferns, blueberries and sedge, up to 55 m around the player (30 or 80 m with other quality
settings). Their lower part has the color of the ground. They move in the wind and are pushed aside by the player.

## Buildings (`src/buildings/`)

`building_mesh.c` has a function for each building type. All buildings in a square of 107 m are one mesh. The simple
meshes always exist, meshes with windows, doors and beams are created when the player is closer than about 230 m.
Details have their own random numbers (`swap_rng()`), otherwise the simple mesh would be a different house.

## Water (`src/water/`)

A strip along each stream, with waves which follow the flow direction, sky reflection and foam in fast water. There's no
depth texture in the shader, so the depth is calculated from the shape of the stream bed.

## Light

Late summer sun at 50.5 degrees north. Colors of sun and sky are interpolated between keys for the height of the sun. In
the morning and evening there's mist in the valleys, and light in the windows. At night the moon has the role of the
sun.

## Textures (`src/procgen/`)

22 materials (512x512, color, height, normal, occlusion) and an atlas with leaves and grass (2048x3072) are painted on
the CPU at the start.

## Debug UI

`miriquidi-ui` is the same program with `MIRIQUIDI_UI` and `SOKOL_TRACE_HOOKS`, plus `src/app/ui.c` and `ui_map.c`. In
the normal version, the functions in `ui.h` are empty, and Dear ImGui isn't linked.

- Values which can be changed are in `render_params()`, `vegetation_params()` and `settings_t`. A new slider is one line
  in `init_params()`. The normal version uses the same values, only without sliders.
- "copy changes" copies all changed values as text, "copy view" the args for starting at the same place.
- The map has three images which are painted from `landcover_maps()`. Streams, paths and buildings are drawn on top, so
  they are sharp when zoomed in.
- Keys: Tab hides the UI, M the map. Walking also works while a window has the focus.
