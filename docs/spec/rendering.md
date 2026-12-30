# Rendering

## Frame

The overview, the details are in "A frame in detail".

1. A small part of the next picture of the clouds, see "Clouds".
2. Two shadow maps (26 m and 150 m) in one 4096x2048 depth texture. The third one (1 km around the camera, 2048x2048)
   has trees and houses with a pixel size of about 1 m. It's only drawn again when the camera has moved by 60 m or
   the sun by a third of a degree. The "ground map" (1024x1024) is drawn together with it, see "Terrain".
3. The light in the air, see "Haze, fog and rays".
4. The scene with 4x MSAA: buildings, trees, plants, terrain, sky, water. The shaders already apply the haze. The target
   is RGB10A2 with a curve (`hdr_encode()` in `common.glsl`), so that light can be much brighter than white. Float
   targets would need an extension in WebGL2.
5. Resolve, then colors and tone mapping (`post.glsl`), HUD.

Shadows which are even further away come from the "sun map", a texture with the shadows of mountains and forests:
1024x1024 pixels for the map, and below it 512x512 for the surroundings, so that mountains outside also throw shadows
into the map. It's calculated on the CPU, see "Day and weather".

About half of the time of a frame is the terrain shader. That's why the terrain is drawn after everything which can hide
it, and terrain chunks and tiles with impostors are drawn from front to back.

**Depth**: a 32-bit float depth buffer without reversed Z (WebGL2 can't do it), so two things keep thin layers like
windows and overlapping impostors from flickering:

- `to_clip()` in `common.glsl` subtracts the eye before the matrix is applied. A matrix with the position of the camera
  rounds the depth to a few centimeters, because world coordinates are up to 5000 m.
- The near plane is as far away as possible: about 1 m on open ground, 0.18 m next to a wall, 5 m from the air. It
  depends on the distance to the ground, buildings and trees (`camera_clearance()`). Plants can be closer than
  that, they are cut off.

Windows and doors are 4.5 cm in front of the wall (`WINDOW_OFFSET` in `building_parts.h`).

## Two versions

| | configs | |
| --- | --- | --- |
| WebGL2 | `emsc-*`, `emsc-wgpu-basic-*`, `macos-*` | vertex buffers |
| compute | `emsc-wgpu-*`, `*-vk-*`, `macos-compute-*` | storage buffers and compute shaders |

Both make the same picture. Only `render` knows that there are two: it has interfaces with two implementations, and
`fibs.ts` selects the files. The shaders are the same files, with `COMPUTE` as a define. Only the part which loads a
vertex is different (`load_vertex()` and `load_item()`), the rest of the vertex shader and the fragment shader are
shared.

There are three of these interfaces:

| | for | used by |
| --- | --- | --- |
| `render/blocks.h` | pieces with the same triangles, but different vertices | terrain |
| `render/tiles.h` | tiles with many copies of a small shape | distant trees, small plants |
| `render/meshes.h` | meshes with different shapes, or copies of them | water, buildings, rocks, close trees |

The WebGL2 version has a buffer and a draw call for each block, tile or mesh. The other one has all of them in one
storage buffer, and one instanced draw call for a list. The vertex shader finds the item of the list with
`gl_InstanceIndex`, and then the vertex with `gl_VertexIndex`. The space for meshes grows when it's full
(`compute_pool_t`).

All instances have the same number of vertices. That's why an instance is 64 distant trees or plants, or 32 triangles
of a mesh. What is too much in the last one has no area.

`render/objects.h` is on top of `meshes.h`, for the meshes from `procgen` with the material textures. Trees and rocks
have their own shaders. Which meshes exist and which ones are visible is decided by the subsystem they belong to.

With Metal, both can be compared on the same computer. In the browser, `emsc-wgpu-basic-*` is for this: WebGPU, but
drawn like the WebGL2 version.

The start page `web/index.html` has a button for each of the three web versions, and below it a link to the same version
with the debug UI. The recommended one for the browser is at the top, a click on the postcard starts it too. The credits
of the elevation data are also there. Each version has its own directory, see `deploy.yml`, and options in the URL are
passed on. The postcard on it is made with `tools/postcard.html`.

## A frame in detail

`draw()` in `main.c` has the order. First everything which has to be known or uploaded, then the passes:

1. `sky_update()`: writes the sky texture, and draws one part of the clouds.
2. `render_begin_frame()`: the matrices and the two uniform blocks for all shaders, nothing is sent to the GPU yet.
3. `terrain_update_sun()`: the next step of the sun map, either a copy or a pass.
4. `update_scene()`: creates what is missing around the camera, and writes the instances of close trees and details.
5. The passes for shadows, ground map, soil map, air, scene and display, then `sg_commit()`.

### Passes

The sizes are the ones of `quality=2`. The numbers are the draw calls of one frame in Schwarzenberg by day, for both
versions.

| Pass | Target | When | Compute | WebGL2 |
| --- | --- | --- | --- | --- |
| `cloud-dome-pass` | 1536x1536 RGB10A2 | always, one of 64 parts | 1 | 1 |
| `sun-map-pass` | 1024x1536 RGBA8 | while the sun moves, one of 24 strips | 1 | 1 |
| `shadow-pass` | 4096x2048 depth | always, two viewports | 11 | 169 |
| `shadow-wide-pass` | 2048x2048 depth | after 60 m, or every 5 s because of the sun | 3 | |
| `ground-pass` | 1024x1024 R8 | together with the wide shadow map | 1 | |
| `soil-pass` | 1024x1024 RGBA8, depth | after 8 m, or while something is still missing | 1 | |
| `air-pass`, twice | 1536x432 RGB10A2 | always, first the light, then the sum | 2 | 2 |
| `scene-pass` | RGB10A2 and depth, 4x MSAA | always, with resolve | 10 | 704 |
| `display-pass` | the screen | always | 3 | 3 |

So most frames have 6 or 7 passes, with 28 draw calls in the compute version and 880 in the WebGL2 version. The compute
version has no compute passes yet, only storage buffers.

The order inside of the passes:

- **Shadow maps**: buildings, details, things in the fields, rocks, tree meshes (only in the first map), impostors. The
  wide one only has buildings, rocks and impostors.
- **Scene**: buildings, details, things in the fields, tree meshes, small plants, impostors, rocks, terrain, sky, stars
  (one draw call with all of them, only at night), water.
- **Display**: the picture with tone mapping, text, map, logo. The open map has 17 more draw calls.

Clouds, sun map, air, sky and tone mapping are a single triangle over the whole target.

### Uploads

Some data is only for one frame (`sg_write_buffer_transient()`, `sg_write_image_transient()`):

| | Bytes | |
| --- | --- | --- |
| sky texture | 24 KB | must be written in each frame, also when nothing has changed |
| instances of close trees | 32 per tree | one buffer for all passes |
| instances of details | 32 per detail | the same, 55 KB in Schwarzenberg |
| lists of what is drawn | 4 to 48 per item | only compute version, 490 KB in Schwarzenberg |
| text, names and symbols on the map | | |

That's about 570 KB per frame in the compute version, and 80 KB in the WebGL2 version.

sokol doesn't allow to write such a buffer again after it was used in the same frame. So the instances for the shadow
maps and the scene are collected before the first pass, and each draw call uses a range of the buffer. The lists are
written directly before their draw call, inside of the pass, so there's one buffer for each list of a frame
(`compute_list_t`).

Everything else stays on the GPU until the camera is somewhere else. To avoid long frames, only a few new things are
created per frame: 3 chunks of the terrain (42 KB each), 2 forest tiles (up to 31 KB), 6 tiles with small plants (up to
19 KB), 2 sections of water, and one each of building cells, squares with things in the fields, and rocks. When the
screen is black, all of them are created at once. Often there's nothing to do.

- **WebGL2**: a new buffer with the data, and the old one is destroyed.
- **Compute**: `compute_upload()` writes the data into a staging buffer, and copies it to its place in the large storage
  buffer. There are 32 staging buffers with 64 KB. When they aren't enough, the rest goes into a temporary buffer.
  Copies aren't possible inside of a pass, that's why all of this is in `update_scene()`.

The sun map is copied in the same way: 48 frames with 128 KB each from a staging buffer into a texture, then 288 frames
without a copy, where a pass blends it with the visible one.

### Uniforms

| Slot | | Bytes | |
| --- | --- | --- | --- |
| 0 | `vs_frame` | 112 | camera or light, wind, time |
| 1 | `fs_frame` | 496 | shadow matrices, light, haze, fog, clouds. Not for shadow maps and ground map |
| 2 | different | 16 to 544 | impostors, plants, sky, stars, air. In WebGL2 also 32 bytes for each chunk |

Shaders without these two blocks (clouds, sun map, tone mapping, map) use slot 0 for their own values.

The blocks are set again after each `sg_apply_pipeline()` (`render_apply_uniforms()`), that's 42 calls in a frame. In
the WebGL2 version it's 263, because of the chunks. With Metal and WebGPU, sokol collects all of them in one large
buffer, and a draw call only gets new offsets. With WebGL2, they are calls of `glUniform4fv()`.

### Bindings

`render_bind()` sets what all shaders of the scene need, so these slots stay the same during the whole pass:

| View slot | |
| --- | --- |
| 0, 13 | shadow maps, and the wide one |
| 1, 2 | sun map, cloud map |
| 3, 4 | colors and normals of the materials. In the sky and the water, they are the two pictures of the clouds |
| 5 to 10 | textures of this shader: leaves, impostors, or the six maps of the terrain |
| 11, 12 | color and height of the soil map. In the terrain, 11 is the ground map |
| 14, 15 | sky texture, light in the air |
| 16 to 19 | storage buffers: list, vertices, indices, instances |

In the shadow maps, only leaves and impostors have a texture, everything else has none.

The compute version has one `sg_apply_bindings()` per draw call, and between two draw calls only the slots from 3 to 10
and from 16 on really change. In the WebGL2 version, it's one for each block, tile or mesh (776 in Schwarzenberg), with
another vertex and index buffer, or another offset in the instances. Parts of the same mesh share it, for instance the
simple buildings and the water.

sokol leaves out what hasn't changed. With WebGPU, all views and samplers of a draw call are one bind group, which
comes from a cache.

### Draw calls

It's always the same: pipeline, uniforms, bindings, draw. The subsystem makes a list of what is visible
(`render_is_visible()`), and `blocks_draw()`, `tiles_draw()` or `meshes_draw()` draws it. In the compute version, this
is one instanced draw call for the whole list:

| | An instance is | In the list | `sg_draw()` |
| --- | --- | --- | --- |
| `blocks.h` | a chunk of the terrain | 48 bytes: position, size, first vertex | 14976 indices |
| `tiles.h` | 64 trees or plants | 4 bytes: the first one | 384 or 2304 indices |
| `meshes.h` | 32 triangles | 16 bytes: indices, first vertex, instance | 96 vertices, no index buffer |

In the WebGL2 version, a loop goes through the same list. A chunk is a draw call without instances, a tile is one with
an instance for each tree or plant, and a mesh is one with an instance for each copy.

## Terrain (`src/terrain/`)

A quadtree of chunks with 48x48 quads. The smallest chunks are 30 m wide (0.6 m between vertices), and at roads and
streams 7.5 m (0.16 m), see "Roads and streams". Vertices move smoothly to the next lower level of detail, skirts hide
the gaps between chunks. A limited number of chunks is created per frame. They are drawn with `render/blocks.h`, which
is for many equal pieces with different data: `terrain.c` decides which chunks exist and which ones are visible, but
doesn't know how their vertices get to the GPU. The shader mixes painted materials by the maps from `landcover.c`, with
noise at the borders. Beyond 2 km, the terrain is raised by the height of the trees.

The surroundings have their own maps with large pixels (50 m). The shader bends the borders between the pixels with
noise and makes them narrow, otherwise fields next to the map would look blurred.

**Medium distance**: the materials fade out between 60 and 400 m, behind that only the maps are visible. So everything
which should be seen from a distance is written into them when the world is created, and costs nothing in the shader:

- `spots()` in `landcover.c`: dry and wet spots in meadows with sizes of 8 to 60 m (wet in hollows, dry on ridges), and
  fields where the crop doesn't grow everywhere.
- Each field has its own brightness, with a strip of grass between two fields.
- Rye and oats have a height. The normal map contains the edges of the fields (`finish_normals()`), and the ground next
  to high grain is darker. Where the plants end, the terrain is raised to the top of the grain (`normal.w` in
  `terrain.glsl`). The plants grow while they are still hidden in the raised terrain, and it only sinks closer to the
  camera, where all of them have their full height (`CROP_LOW`, `CROP_FULL`). So the top of a field always has the
  same height.

Close up, fields also have stripes in the direction of the plow. The map with the land types has no filter, only the
density of the forest is interpolated (`forest_density()`), so grass and needles are mixed at the edge of a forest.

### Roads and streams

The ground isn't replaced by other meshes there, the quadtree only has two more levels (`DETAIL_LEVELS`) for chunks
with a road or a stream. So there are no seams, and plants, stones and the player use the same height.

- `ground_info()` returns the final height, and in `.fine` how much of it needs small triangles. Chunks with less
  detail leave this part out, otherwise ruts would be zigzag lines there. It fades out with the vertices, and is 0 where
  the detailed chunks can end (`GROUND_FINE_ROAD`, `GROUND_FINE_SHORE`), otherwise there would be a step.
- **Roads** (`road_profile()` in `ground.c`): lower than the ground beside them, most of all on slopes, with two ruts,
  a second pair on wide roads, and holes. `.worn` tells the shader and the plants where earth, mud and grass are.
- **Streams** (`stream_profile()`): an irregular shore, steep banks of bare earth or flat ones with pebbles, deep and
  shallow places, and small islands of gravel.
- **Stones** in the streams are placed like trees (`add_stones()` in `forest.c`), most of them where it's steep. They
  stand on the lowest ground below them. A group of small stones is one mesh, so it's only used where the ground is flat
  enough, otherwise there are single ones.
- **Water** (`src/water/`): one coarse mesh for all streams. Sections closer than 70 m are left out there, and replaced
  by detailed ones which know the real depth at each vertex. The shader needs it for the color of the water, the shore
  and the foam. A tributary ends at the shore of the other stream.

**Steep rock** (`rock.glsl`): dark gneiss and mica schist with moss, split into thin layers which are tilted in the
same direction everywhere (`rock_layer()`). The texture is used from two sides, so it isn't stretched, and in two sizes.
Grass grows on the ledges. The ground and the large rocks have the same material, so the border isn't visible.

**Large rocks** (`procgen/impl/rock.c`, drawn by `rocks.c`): one mesh for each group of rocks. Each body is a box whose
points are moved to the surface along rays from the center. Then some cells between the layers and joints are pushed
inside, like weathered rock (`weathering()`). Rock breaks with sharp edges, so all triangles are flat: the shader
calculates their normal from the derivatives of the position (`flat_normal()`). The normal in the mesh isn't used, this
way neighbours can share their vertices. They are 0.4 m large up to a distance of 70 m, then 1 m, and 2.4 m from 300 to
1500 m. Further away, the material of the ground is enough.

**Columns of basalt** (`rock_basalt_mesh()`): only the sides which aren't hidden by the next column, with dark
corners in the gaps. They are gray, each one a bit different, with stains and a few cracks across (`sample_basalt()`).
Because they have few triangles, they are drawn up to a distance of 4 km.

**Feet of trees and houses**: the ground map shows from above how much light from the sky reaches the ground. Each tree
is a soft dark spot there. For houses, the distance to the next building in the normal map is enough.

## Trees (`src/vegetation/`)

30 variants of 17 species, placed in tiles of 160 m. How they are built (`procgen/impl/tree.c`):

- **Broadleaf trees**: the leaves come first, cards with a leafy twig (1.3 to 2 m) near the surface of the crown. Its
  shape is different for each species. The lowest branches of beech and maple rise into the crown (`rise`), and the
  leaves of a beech twig are in a plane (`flat`).
- **Wood of broadleaf trees** (`build_wood()`): a trunk with 4 to 8 large branches. Then each twig with leaves grows in
  a curve out of the best place on the wood which is already there. A branch is as thick as all of its side branches
  together. Without this, trees look like a bundle of sticks.
- Trunks and branches are continuous tubes (`mesh_pipe()`), separate parts would have cracks where they bend.
- **Spruce and fir**: each branch is a bent strip with the shape of a roof, the twigs of spruces hang down.
  The twigs of firs are flat, so each branch has two more of them, tilted and in different heights. Without them, a
  branch is only a horizontal line from the side.
  Old firs have a wide and flat top, called "nest of a stork" (`.nest`), young firs and spruces are pointed.
- **Trees from the inside of a forest** (`TREE_*_FOREST`): a long and straight trunk, and a crown only in the upper
  half. The crowns are nearly as wide as the ones in the open, so that they close the canopy. All species which are
  common there have their own variant, spruce and beech have two. The vertex colors get darker from the top of the crown
  down to the trunk (`shade_below_crown()`), because the shadow maps only know the sun and not the light of the sky.
- Normals and occlusion depend on the position in the crown and in the bunch of leaves, not on the direction of the
  card. Cards which are seen from the edge fade out. Both hide that the leaves are painted on polygons.
- **Bark**: spruce (reddish brown, small scales), fir (grey, small plates), beech (smooth), oak (deep furrows, also for
  linden), birch, aspen (dark diamonds), pine and sycamore maple have their own texture. Alder and apple use the one of
  spruce, rowan and hazel the one of beech, crack willow the one of oak and goat willow the one of aspen, with another
  tint (`bark_tint()`). The upper part of a pine is orange. The lower end of the trunks has moss in the north.
- Leaves have about the real size (10 cm) and the real brightness: they reflect only 1 to 8 % of the light. Brighter
  or more saturated greens quickly look like a cartoon.

| Distance | |
| --- | --- |
| up to 30 m | detailed mesh |
| up to 80 m | mesh with fewer cards, small trees change to it earlier |
| up to 2.1 km | impostor: image of the tree from the nearest of 4 sides, with normals, so it's lit like a mesh |
| further | part of the terrain |

All levels of a tree must have the same size, otherwise it grows or shrinks in the transition. The second mesh has a
part of the same twigs with larger cards. It always keeps the ones at the ends of the branches, they are the outline of
the tree. In a transition, each pixel shows one of the two levels (`transition()` in the shader). When both were
visible at the same time, the crown was up to 48 % larger for a moment. To check it, put trees in front of the sky and
count the pixels: the levels differ by less than 10 % for nearly all of them.

Impostors are rendered once at the start, into a texture with 4096x2048 pixels (89 MB with normals and mipmaps). An
image has 128x256 pixels and is only as wide as the tree, so slim trees don't waste pixels and time. There's space for
one more variant, the last entry of the sizes in the shader must stay empty. Each side exists twice: horizontal, and
from 35 degrees above, for the view from a hill or from the air. The image is turned
to the camera around its center. In the second shadow map, trees are impostors which are turned to the sun. The
first one has meshes up to 30 m, and also impostors behind them, because shadows are long in the evening. The crowns
of the trees in a forest are high above the ground, so these are always impostors (`shadow_mesh_dist()`). Meshes are
expensive there, because the leaves of many crowns are behind each other.
With more distance, fewer trees are drawn (sorted by a random rank), and they get slightly larger.

### Variation

An old beech forest has only one or two different meshes, so each tree gets its own color and brightness, a width
between 84 % and 122 %, and half of them are mirrored. `forest.c` chooses the values (`leaf_tint()`), meshes and
impostors use the same ones, so nothing changes in the transition. The color also changes slowly from stand to stand.
Conifers have less variation, yellow spruces look sick. Small ones are up to 1.6 times wider: a young spruce or fir
isn't a small copy of an old one (`add()` in `forest.c`). Free-standing ones have branches down to the ground.

Extra views from above alone don't help against repetition, but the crowns look round and the trunks are hidden.

### Overdraw

A crown had up to 25 cards behind each other, now it's much less:

- There are no leaves in the middle of a crown (`has_leaves()`), as in reality. It also makes the crown look better,
  because the branches and the sky are visible.
- A twig has only one or two cards (`add_leaves()`), a bit larger than the painted twig would need.
- The cards are as wide as the painted twig, calculated from the texture (`foliage_shape()`).
- The outer cards are drawn first (`sort_from_outside()`), and near trees before the ones behind them.
- The shader reads the other textures only after it's clear that a pixel isn't transparent.
- Branches end where the leaves hide them. The number of triangles was as important as the number of pixels.

### Light on leaves

- **Hops** (`build_hop()`, `TREE_HOP`) are drawn like trees: a pole with two bines around it, and side shoots with
  leaves and cones which hang down from it.
- The foliage atlas has a second texture with the direction of each leaf and how much it's covered by other leaves.
- `crown_light()` is the light which gets into the crown: 1 at the surface, nearly 0 at the trunk.
- Leaves have small highlights, and some light shines through them.
- Below a closed canopy, the light of the sky is weaker for the ground (`terrain.glsl`) and for the plants. They get
  the shadow of the forest with each instance.
- The eye gets used to the dark forest: the exposure slowly goes up below the trees (`update_adaptation()` in
  `camera.c`), but only a bit, otherwise the forest isn't dark anymore.

### Where trees are planted

`habitat.c` decides which habitat a place has, and has a table with the share of each species, its light demand and the
height where it ends. A species grows in groups. `growth_t` is the shape: high crowns inside of a forest, wide trees
with low branches in the open and in the first row of a forest (`is_forest_edge()`), and young trees. Below a closed
canopy, there are only a few of them, and only the ones which can live there. `forest.c` decides where something is
planted:

- in the forest, and on the pasture in thickets, most of them next to a forest, with a few old trees between them
- inside of a forest, old trees need space for their crowns (`has_space()`), 5 to 9 m, and the crowns overlap a bit.
  The first pass plants the trees, two more passes only fill the holes in the canopy. Stands have a different age, and
  young trees grow in the gaps
- A forest has a sharp border (`BORDER`, a value of `landcover_forest()`). The first 9 m are a row of wide trees
  without gaps, and 5 m on both sides of the border are full of bushes. The brown floor starts at the same border
- cleared land where the forest grows back is just below this border: grass and flowers with single trees, most of them
  young
- lines along roads and streams, with long gaps
- between the strips and at the end of the fields, together with the stones which the farmers put there

`plants.c` uses the same habitats: ferns at wet places, and high grass and flowers at the edge. Below old trees, nearly
nothing grows, only a few groups of blueberries and ferns. The floor is brown leaves and needles, `terrain.glsl` adds
patches of moss.

Dead spruces grow in stands of their own. Low outcrops, loose stones, stumps and fallen trees are placed like trees
(`variants.h`), but have no impostor. Some stumps have new shoots. There are hardly any stones in the meadows, the
farmers put them into the hedges.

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
- `fog=` is separate from it, see "Haze, fog and rays". 0.5 fills the valleys, and hills look out of it. With 1, the fog
  is everywhere, and one can see for about 200 m.
- Soil is grey-brown, roofs are weathered.

`post.glsl` is the last step for all colors: warm light and cool shadows, saturation, tone mapping, then a real white
and an S-curve for more contrast. Change the contrast there, not in the materials. The tone mapping mostly keeps the
hue. With separate curves for red, green and blue, a sunset is yellow, because red can't get brighter but green can.

## Small plants (`plants.c`)

Grass, four species of flowers, rye, oats, ferns, blueberries and sedge, up to 55 m around the player (30 or 80 m with
other quality settings). Each flower grows in patches on its own kind of land (`choose_flower()`), see "Flowers" in
[history.md](history.md). Plants are mixed with the color of the ground, so the petals in the texture are darker and
more saturated than in reality. They move in the wind and are pushed aside by the player.

The foot of a plant has the color, normal and light of the ground, and higher up it changes to the light of leaves.
Without this, grass is much brighter than the ground when the sun is low. The vertex shader reads the color and the
slope from the map of the ground around the camera (`ground_below()`), see "The edge in the ground". Meadows also get a
bit more light from a low sun than bare ground (`ground_light()`), because their blades stand upright.

## Buildings (`src/buildings/`)

`src/procgen/impl/` creates the meshes, `src/buildings/` draws them. `building_mesh()` doesn't know where a building
stands: its caller sets the transform of the mesh, and has a function for the height of the ground around it.

| File | Content |
| --- | --- |
| `house_mesh.c` | everything with a plan (`house_plan()`): farms, town houses, mills |
| `building_mesh.c` | all others: churches, castle, mines, kilns, ruins, landmarks, fences, props |
| `monastery_mesh.c` | the cloister with its arches and the fountain house, brewery, barrels, beehives |
| `bridge_mesh.c` | wooden bridges, and the stone bridge in Schwarzenberg with arches and cutwater |
| `building_parts.c` | shared parts: roofs, gables, windows, doors, beams, chimneys |

All buildings in a square of 40 m are one mesh (`buildings.c`). The simple meshes always exist, and are parts of a
single buffer, so that neighbours are drawn together. Meshes with windows, doors and beams are created when the player
is closer than about 230 m. Details have their own random numbers (`swap_rng()`), otherwise the simple mesh would be a
different house.

Everything which is flat on a wall (beams, windows, doors, corner stones) is at the end of a detailed mesh. That's half
of the vertices in a town, and only the first shadow map draws it: the pixels of the second one are 15 cm wide. The wide
shadow map only gets the simple meshes.

- **House**: each wall is divided into fields of 1.25 m (between two posts) or 1.45 m. The room decides which of them
  have a window or a door: pairs of windows in the parlour, small holes in the stable, a counter with shutters in a
  shop. Only rooms where somebody lives have light in the evening.
- **Roof** (`roof()`): a polygon for each side, cut by the hips. The ridge of old houses sags a bit. The simple mesh has
  the same shape.
- **Half-timbered walls**: real beams on plaster (`framework()`) with details, a texture with the same distances in the
  simple mesh. The grain of the wood is along each beam.
- **Stone** (`tex_masonry()`, `tex_drystone()`): long, flat stones in rough courses with lime mortar over them for
  castles and town walls, irregular field stones with open gaps for everything without mortar: walls of farms, plinths,
  ruins, wells. All other walls are plastered. `tex_gneiss()` is the surface of a single stone: corner blocks
  (`quoins()`), steps, and the stones on top of a wall.
- **Dry stone wall** (`dry_wall()`): the surface isn't flat and the top goes up and down, with noise from the position
  in the world, so that the parts fit together. With details, there are single stones on top, and some which have
  fallen.
- **Graves, gardens, gallows** (`graveyard_mesh.c`, `garden_mesh.c`, `gallows_mesh.c`): only the gallows are visible
  from far away. `weir()` follows the level of the water.
- **Wood stacks** (`woodpile()`): split logs in rows between posts with braces, so that nothing can roll away.
- **Dung heaps** (`dungheap()`): a small height field with its own texture of matted straw (`tex_dung()`), and single
  straws which stick out.

**Details** (`procgen/detail.h`, drawn by `details.c`): pales, the loose stones on walls, logs, bundles of brushwood,
vegetables, herbs, haystacks, graves, and nearly everything in the fields aren't in the mesh of their building or prop.
`building_mesh()` and `prop_mesh()` only return a list with their positions, and each type is one mesh with many
instances of 32 bytes (`object_instance_t`). They are collected again in each frame, like the trees. Behind 25 m, a
simple mesh is enough (haycocks 45 m, sheaves and haystacks 60 m). Plants are visible up to 50 or 90 m and stones up to
150 m, they shrink before they disappear. A stack of wood has hundreds of logs, so behind 45 m it's only a few boxes
(`DETAIL_STACK`) with their ends as a texture, and the logs shrink into them. Everything else stays as long as the cell
has details. The second shadow map only gets what is large enough for its pixels (`has_far_shadow()`). Both sides of a
leaf use the same vertices, a cabbage has 67 of them.

**The edge in the ground** (`fs_soil` in `common.glsl`): a wall would end at the ground with a hard line. So the terrain
around the camera is also drawn from above (`terrain_draw()` with `RENDER_SOIL`), into a map with its color, and a depth
buffer which is its height: 1024x1024 pixels for 128 m, only drawn again after the camera has moved 8 m, or when chunks
were missing. Houses, trunks and rocks read it in `blend_soil()`. Up to about 10 to 30 cm above the ground, they get its
color and its normal. Most pixels are higher and only read one texel.

**Small things in the fields** (`procgen/impl/prop.c`, drawn by `props.c`): sheaves, haycocks, heaps of stones and dung
from the list in `world/impl/scatter.c`. There are 37000 of them, so the meshes only exist up to 800 m around the
camera, one for each square of 128 m. In the squares up to 70 m away they are details instead, see above. So only the
nearest ones have many triangles, not the whole square. The meshes are too small for the wide shadow map. The normals of
straw and hay look upwards, because the side in the shadow would be black.

## Water (`src/water/`)

A strip along each stream, with waves which follow the flow direction, sky reflection and foam in fast water. There's no
depth texture in the shader, so the depth is calculated from the shape of the stream bed.

The speed comes from the slope and the depth (`init_flow()`), 0.45 to 2.6 m/s. The coordinate along the stream isn't a
distance but the time to the mouth. So the shader can move everything by the same amount, and it still has the right
speed everywhere. With a distance and a different speed at each vertex, the waves would be stretched more and more.

The water of the whole map is one mesh. It's drawn in parts of 32 sections along a stream, and only the visible ones.
Sections up to 70 m away are replaced by detailed meshes (`build_near()`). Both are drawn with `render/meshes.h`.

## Light

`src/sky/` knows what is in the sky, and what light comes from it. `sky_update()` returns a `render_light_t`, which is
passed on to `render_begin_frame()`. So `render` knows nothing about the time of day, the moon or the stars.

The sun of late summer at 50.5 degrees north, see "Night sky" for the date. When the sun is 5 degrees below the horizon,
the moon takes over its role: the same shaders, shadows and clouds get their light from there. Without the moon, there's
only a bit of light from the sky. In the evening and at night there's light in the windows.

`atmosphere.c` calculates how sunlight is scattered by air, haze and ozone, on the CPU. All colors come from it, so they
always fit together: the sun, the sky (a 64x48 texture, `sky_color()`), and the light in the shadow (`ambient_light()`,
it depends on the direction of the surface). `finish_light()` in `sky.c` changes some things because of the look:

- The brightness is adapted like in the eye, but not completely. The evening is darker than the day.
- Sunsets are redder than in the model (`sunset_color()`).
- Heavy clouds take the color out of the light. In the night there's a bit of blue light.

## Day and weather

A day with its night takes one hour, 42 minutes of it are the day (`day_speed()` in `main.c`). With `hour=` or `shot=`
the time stands still, so that a link always shows the same picture. The camera moves of the attract mode have their own
time and weather.

`weather_get()` in `src/sky/weather.h` returns clouds and fog for each hour of the 30 days, from smooth curves through
random numbers. So a day always has the same weather. Fog comes in the evening, is dense at the end of the night, and is
gone at about 10:00. Some nights have none. On very cloudy days it touches the hills. The real weather follows these
values slowly, so nothing jumps when somebody starts with another weather. `weather=` and `fog=` switch this off.

The light would take too long for a single frame (up to 7 ms for the sky, 12 ms for the sun map). So both are calculated
in small parts, while the picture changes slowly from the second last result to the last one:

- Sky (`update_light()` in `sky.c`): 192 frames for each step. The colors change in every third one.
- Sun map (`sunmap.c`): 336 frames for each step. The new map is copied to the GPU in 48 parts, and then blended with the
  visible one, one of 24 strips in each frame.

When the time jumps, for instance with T and G, everything is calculated at once. This also happens when the sun and the
moon are exchanged, it's one longer frame while it's dark.

The pixels of the shadow maps are aligned to a point near the camera (`set_shadow()` in `render.c`). With the center of
the world, they would turn around a point which is kilometers away, and all edges would flicker while the sun moves.

## Night sky

The game starts on 28 August 1450 in the Julian calendar (6 September in the one of today). This night has everything:
it's dark at about 20:00, with the Milky Way above the head, and at 20:40 the moon rises, five days after full moon.
The time is the one of a sundial, so the sun is always in the south at 12:00. After midnight it's the next day, with
another phase of the moon. The month repeats after 30 days, so it's always late summer.

- **Sun, moon, and how far the sky has turned**: `ephemeris.c`, with formulas by Paul Schlyter. Checked with an example
  from Meeus' "Astronomical Algorithms" (error of the moon: 0.02 degrees), and with the lunar eclipse of 24 July 1450:
  the moon is closest to the middle of the shadow at the right time, with an error of less than three minutes.
- **Stars** (`stars.c`, `data/stars.bin`): 6683 stars down to magnitude 6.5 from the Bright Star Catalogue, and five
  planets. `tools/sky.py` calculates where they were in 1450: the axis of the earth had another direction, and the stars
  themselves have moved a bit. The planets are for the first night. The same code finds the transit of Venus in 1761 and
  the conjunction of 2020 with an error of less than 0.01 degrees.
- **Brightness of the stars**: each one is a small Gaussian spot with its real amount of light, one magnitude is a
  factor of 2.5. The spots all have the same width, but more of a bright one is visible, so it looks larger. The air
  takes away light close to the horizon, and there stars twinkle more. Planets don't. In the evening the brightest ones
  appear first, and the moon hides the faint ones.
- **Milky Way** (`milky_way()` in `background.glsl`): a band of noise in galactic coordinates. Its width, the brightness
  in each direction, the large clouds of stars and the dark lane in the middle are from a map of the real stars.
- **Moon**: the disc is about 2.7 times larger than the real one, which would have only a few pixels. The side to the
  sun is lit, and the dark spots have their real positions. It's also visible in daylight.
- **Meteors**: about one in 25 seconds, always inside the picture, most of them are faint. That's much more than in
  reality.

`day=` starts at another day. The debug UI has sliders for the day, and the light of the moon, stars and Milky Way.

## Haze, fog and rays

`apply_air()` in `common.glsl`, at the end of each shader in the scene:

- Haze, which gets thinner with the height, and mist in the valleys in the morning and in the evening. In the sun it has
  the color of the sky behind it, in the shadow it's darker and blue.
- Fog: a layer with a soft top. More fog is denser and also reaches higher, see `make_fog()` in `sky.c`. The formula has
  an exact solution for the way through the layer, so it also works from above. Fog hides a part of the sun, and makes
  the light from the sky stronger and grey.
- Rays of light between trees, houses, clouds and mountains: dust and mist in the first few hundred meters, which is
  only visible where the sun shines on it. It's brighter towards the sun, and stronger in the morning, in fog and in
  forests.

`apply_sky_air()` is the same for the sky.

How much of the air in front of a pixel is in the sun comes from a texture with 32 slices of 192x108 pixels, between 2
m and 26 km (`air.c`). The first pass looks up the shadows: the sun map also contains the height of the shadow, then
the cloud map, and the shadow map for close trees. The second pass adds up all slices
in front, once for haze and fog, and once for the rays.

The cells of this texture are much larger than branches. With the same few points in each frame, the light flickers
while walking through a forest. So the points change in each frame, and the result is blended with 90 % of the last
frame, from the place where this cell was then (`light_before()`).

## Clouds

`clouds.c`: clouds with volume between 1500 and 2350 m above the lowest point, they move with 30 m/s. They are too
expensive for each frame, so they are drawn into a picture of the whole sky, one of 64 parts per frame. Two finished
pictures are visible with a slow transition, and the third one is in progress. `sky_with_clouds()` corrects how far
the camera and the clouds have moved since then, also for the light of the sun, the moon and the stars behind the
clouds. When the screen is black, everything is made at once.

- The cloud map (512x512, it repeats after 27 km) says where clouds are. It's used twice, the second time much larger,
  for groups of clouds and gaps. The shadows on the ground use the same map, so they fit to the clouds in the sky.
- A 3D texture with noise (64x64x64, made on the CPU) gives them the round shape.
- The pictures end at the height of the eye, but from a mountain the horizon is lower. So the clouds disappear in the
  haze just above that height, otherwise their last row would be visible as vertical lines.
- Above are thin clouds of ice, they are only a flat texture. Water reflects all clouds, but only close to the camera.
  The brightness of the reflection is limited, otherwise the waves turn the bright borders of clouds into thin lines.

## Quality

`quality=` (0 to 2) changes the resolution of the scene, the light in the air and the filters (`qualities` in
`render.c`), the clouds (`qualities` in `sky.c`), and the plants (`vegetation_set_quality()`). All effects also exist
in the lowest quality. The default is 2, only the plants have the values of 1. This is also what "high" on the start
page means.

| | 0 | 1 | 2 |
| --- | --- | --- | --- |
| scene, million pixels | 0.7 | 1.2 | 1.9 |
| samples of the shadow map | 4 | 9 | 9 |
| anisotropic filter of the materials | 2x | 8x | 8x |
| picture of the clouds | 512x512 | 1024x1024 | 1536x1536 |
| light in the air | 64x36x16 | 128x72x24 | 192x108x32 |
| range of the grass | 30 m | 55 m | 80 m |
| share of the distant trees | 30 % | 50 % | 75 % |

## Textures (`src/procgen/`)

27 materials (512x512, color, height, normal, occlusion) and an atlas with leaves and grass (2048x3584) are painted on
the CPU at the start. `procgen` only creates pixels and vertices in memory, `src/gfx/` copies them to the GPU. A
`gfx_texture_t` is an image together with its view, for all textures with pixels from memory. Color and depth buffers of
render passes (scene, shadow maps, light in the air, clouds) are a `gfx_target_t`.

## Map

`src/map/impl/map.c` is the map for the player (Tab), drawn into the last pass, on top of the picture. `map_data.c`
creates everything which doesn't change at the start, `font.c` the letters.

- **Sheet** (`sheet` in `map.glsl`): one rectangle with paper, fields, forest, shaded relief and contour lines. It needs
  two textures with 10 m per pixel: the height, and the blurred land use.
- **Contour lines** are calculated in the shader from the height and its slope, so they have the same width at each
  zoom. The heights are interpolated with a cubic B-spline from 16 `texelFetch()`: the filter of the GPU only has 8 bits
  between two pixels, which is visible as noise when zoomed in. The distance of the lines is 10 m, or 5 m close up.
- **Lines** (`line`): streams, paths, roads and buildings are instances in one static buffer, simplified to an error of
  0.4 m. Each layer is one draw call, or two with a border.
- **Sharp letters**: small letters look blurred when their lines are between two pixels. `fit_glyph()` moves the
  straight lines and the borders of each letter to whole pixels, and `letter_advance()` does the same with the
  distances. Not for rotated text.
- **Names, symbols, numbers** are lines too, collected in each frame. `font.c` has the shapes as short commands. A name
  is left out if there's no space for it, important places come first. Names of rivers follow the river, except in sharp
  bends.
- **Texts for tourists** are in `guide.c`: one for each place, church and well-known rock. `add_site()` collects the
  symbols and names which are visible, and `find_site()` looks up the mouse in this list, or the village if the mouse is
  between its houses. Facts must be in [places.md](places.md) or [history.md](history.md), stories start with "Legend:"
  or "Sage:".
- **Languages**: English and German, for everything that the player can read, except the loading screen and the debug
  UI. A click on one of the two flags at the top changes it (`src/text/impl/lang.c`), or `lang=de` in the args. Short
  texts are pairs at the place where they are used (`tr()`), longer ones are in the tables of `guide.c`. The text beside
  the map has a font without umlauts, so `places_ascii_name()` writes them as ae, oe, ue. The flags are lines, like the
  letters.
- While the map is open, the mouse is free, and the player can still walk. Closing it catches the mouse again if it was
  locked before.

## Debug UI

`miriquidi-ui` is the same program with `MIRIQUIDI_UI` and `SOKOL_TRACE_HOOKS`, plus `ui.c` and `ui_map.c` in
`src/hud/impl/`. In the normal version, the functions in `ui.h` are empty, and Dear ImGui isn't linked.

- Values which can be changed are in `render_params()`, `sky_params()`, `vegetation_params()` and `settings_t`. A new
  slider is one line in `init_params()`. The normal version uses the same values, only without sliders.
- "copy changes" copies all changed values as text, "copy view" the args for starting at the same place.
- The map has three images which are painted from `landcover_maps()`. Streams, paths and buildings are drawn on
  top, so they are sharp when zoomed in.
- Keys: U hides the UI, M this map (Tab is the map for the player, see "Map"). Walking also works while a window has the
  focus.
