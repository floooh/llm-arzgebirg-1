# Rendering

## Frame

Only the passes in short. How a whole frame works, with uploads, bindings and draw calls: [frame.md](frame.md).

1. A small part of the next picture of the clouds, see "Clouds".
2. Two shadow maps (26 m and 150 m) in one 4096x2048 depth texture. The third one (1 km around the camera, 2048x2048)
   has trees and houses with a pixel size of about 1 m. It's only drawn again when the camera has moved by 60 m or
   the sun by a third of a degree. The "ground map" (1024x1024) is drawn together with it, see "Terrain".
3. The light in the air, see "Haze, fog and rays".
4. The scene with 4x MSAA: buildings, trees, plants, terrain, sky, water. The shaders already apply the haze. The target
   is RGB10A2 with a curve (`hdr_encode()` in `common.glsl`), so that light can be much brighter than white. Float
   targets would need an extension in WebGL2.
5. Resolve, then colors and tone mapping (`post.glsl`), HUD.

The first two shadow maps only get what throws a visible shadow (`is_shadow_in_view()` in `render.c`). A tree beside or
behind the camera is left out when it's outside of the picture and its shadow doesn't move towards it. The wide map
can't use this test, because it's kept while the camera turns. The second map covers up to 258 m straight ahead, but
surfaces only use it up to 165 m, so shadows which don't come closer are left out too (`is_shadow_in_range()`). The
light in the air still reads the map behind this distance, but in an evening with haze, the picture was the same.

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
| WebGL2 | `emsc-*`, `emsc-wgpu-basic-*`, `macos-basic-*` | vertex buffers |
| compute | `emsc-wgpu-*`, `*-vk-*`, `macos-*` | storage buffers |

Both show the same world with the same detail, the compute version just needs far fewer draw calls. So far it only uses
storage buffers and no compute shaders.

Only `render` knows that there are two versions: it has interfaces with two implementations, and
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

All instances have the same number of vertices. That's why an instance is 64 distant trees or plants, or 128 triangles
of a mesh (16 for small details). See "Draw calls" in [frame.md](frame.md) for the details.

`render/objects.h` is on top of `meshes.h`, for the meshes from `procgen` with the material textures. Trees and rocks
have their own shaders. Which meshes exist and which ones are visible is decided by the subsystem they belong to.

With Metal, both can be compared on the same computer. In the browser, `emsc-wgpu-basic-*` is for this: WebGPU, but
drawn like the WebGL2 version.

The start page `web/index.html` has a button for each of the three web versions, and below it a link to the same version
with the debug UI. The recommended one for the browser is at the top, a click on the postcard starts it too. The credits
of the elevation data are also there, and the time of the last update, which `./fibs webpage build` writes into the
page. Each version has its own directory, and options in the URL are passed on. The postcard on it is made with
`tools/postcard.html`.

## Web pages

Besides the start page there are two pages for educated visitors without technical knowledge. `history.html` explains
which parts of the world are documented, which are inferred, and which are made up, and compares old pictures with views
of Miriquidi. It only contains facts from [history.md](history.md) and [places.md](places.md), so both have to be
changed together. `making.html` explains how the world is generated, and the rules behind it, in particular what grows
where.

- A note below the title says that the text was written by an LLM and reviewed by Floh.
- `style.css` has the common style. The pages have no dependencies, and also work without JavaScript, in English.
- `favicon.svg` is the M of `logo.svg`, with a lighter red when the browser is dark. The program has the same icon.
- All texts are in the pages twice, with `lang="en"` and `lang="de"`, and `style.css` hides one of them. Attributes like
  `alt` have their German text in `data-de-alt`.
- `lang.js` creates the two flags. The language of the browser is the default, and a click on a flag changes it. The
  choice is stored in the URL as `lang=`, which is also the option of the program. Links with `data-options` pass on all
  options in the URL, so the language stays the same on all pages and in the program.
- The pages don't call Miriquidi a game, because there is nothing to play. It is a "virtual landscape", in German
  "virtuelle Landschaft", or simply Miriquidi.
- `zoom.js` shows a picture in its full size when it's clicked, with buttons and arrow keys for the other ones.
- The pictures are in `docs/images/`, because the spec uses many of them too. `page-*.jpg` are screenshots which were
  only made for these pages. The view of each one is in [screenshots.md](screenshots.md), and `tools/screenshots.py`
  takes them again.
- `./fibs webpage build` builds the release versions of all three web versions and puts everything into
  `.fibs/webpage/`, without a change of the active config. `./fibs webpage serve` shows this directory in the browser,
  it needs `http-server` from npm. `deploy.yml` uses the same command for the public page.

## Terrain (`src/terrain/`)

A quadtree of chunks with 32x32 quads. The smallest chunks are 20 m wide (0.6 m between vertices), and at roads and
streams 5 m (0.16 m), see "Roads and streams". Skirts hide the gaps between chunks. A limited number of chunks is
created per frame. They are drawn with `render/blocks.h`, which is for many equal pieces with different data:
`terrain.c` decides which chunks exist and which ones are visible, but doesn't know how their vertices get to the GPU.
The shader mixes painted materials by the maps from `landcover.c`, with noise at the borders. Beyond 2 km, the terrain
is raised by the height of the trees.

**Size of the chunks**: a chunk is split into four when it's closer than 2.55 times its size. Beyond 300 m, this is only
1.5 times its size. The ground there is seen from the side, and with 2.55, two thirds of the triangles behind 5 km would
be smaller than a pixel. From a mountain (30 m above the Ochsenkopf), this saves more than a third of the triangles and
5 % of the GPU cycles, and the difference can't be seen. A rule which keeps the detail where the ground is uneven saved
much less, because it's uneven nearly everywhere.

Chunks with 48x48 quads which are split at 1.7 and 1.0 times their size have the same detail, but need 21 to 52 % more
triangles. Smaller chunks fit the edge of the picture and the hills better, and less ground is split too early, because
a chunk is always split as a whole. The price is one more draw call for each additional chunk in the WebGL2 version, see
"Smaller chunks" in `optimizations.md`.

**Between two levels**, everything in a vertex changes slowly with the distance: the height, the normal, the distance to
roads and streams, and the height of the grain. Each vertex contains these values twice, for its own level and for the
next lower one. When a chunk is replaced by a larger one, both look the same. At first only the height did this, so the
light and the material of a whole piece of a river bank changed from one frame to the next. The change ends at 96 % of
the distance where the larger chunk is split, and starts at 75 %, or later if the chunk itself is still split there
(`MORPH_START`, `MORPH_END`). What one still sees are narrow strips at the edges of raised fields.

**The horizon** (`render/horizon.h`) finds what is hidden behind hills. The picture is divided into 256 columns. Each of
them is like a vertical cut through the landscape, with the eye on the left side:

```
330 m                                                              /\
300 m                                                             /  \
270 m                                                            /    \
240 m                                                    . . . ./      \
210 m                                              . . .       /        \
180 m                                        . . .            /          \
150 m                                  . . .                 /            \
120 m                          . . . .         /\           /              \
 90 m                      /\.                /  \         /                \
 60 m                  . ./  \               /    \       /                  \
 30 m            /\. .   /    \             /      \     /                    \
  0 m  o        /  \    /      \           /        \   /                      \
                 A         B                   C                   D
                150 m     300 m               600 m               900 m
```

What matters for each hill is the slope of the line from the eye to its top, which is its height above the eye divided
by its distance. From front to back, each column remembers the steepest slope so far, and that's the horizon. Everything
below it is hidden:

| hill | slope | horizon in front of it | result |
| --- | --- | --- | --- |
| A | 30 / 150 = 0.20 | none | visible, the horizon is 0.20 now |
| B | 90 / 300 = 0.30 | 0.20 | visible above A, the horizon is 0.30 now |
| C | 120 / 600 = 0.20 | 0.30 | hidden by B, although it's higher |
| D | 330 / 900 = 0.37 | 0.30 | visible above B, the horizon is 0.37 now |

One number for each column is enough for any number of hills, because the terrain has no holes: what is below the line
is hidden by something, and it doesn't matter by what. This would be wrong for a bridge or the crown of a tree, because
one can look through below them.

A thing may only be compared with what is in front of it. A house between B and C must be tested with 0.30, not with the
0.37 of hill D behind it. So the horizon is kept for 128 depths, and each one is 9 % further away than the last one: the
steps are about 2 m at a distance of 20 m, and 900 m at 10 km. Together, these are 256x128 slopes, which need 128 KB.

It's like a Z buffer where height and distance are swapped: a Z buffer knows the distance for each height in the
picture, and the horizon knows the height for each distance. On the CPU, it's much faster to fill and to test, because a
thing only needs one comparison for each of its columns, and not for each pixel.

To test a box, `horizon_is_hidden()` takes the horizon at the distance of its closest corner. The box is hidden when its
top is below the horizon in all of its columns. Everything is on the safe side, so some things are drawn although they
are hidden, but not the other way round:

- The chunks of the terrain are divided into 4x4 parts. A part hides others with its lowest height, and only what is
  completely behind it. It's tested itself with its highest one, which includes forest and grain.
- A thing must be 3 m and about two pixels below the horizon to be hidden.
- When the camera looks steeply up or down, nothing is hidden, because then a column isn't a vertical cut any more.

**Hidden chunks**: in the villages and forests, more than half of the chunks in the picture are behind hills, and beyond
5 km only 0 to 2 % of the triangles are visible. So chunks below the horizon aren't drawn. Skipping a chunk doesn't skip
what stands on it, so the top of a tree behind a hill can't pop in.

This skips 35 to 50 % of the chunks at eye level, saves 1 to 5 % of the GPU cycles, and costs about 40 µs on the CPU.
In 64 views at 8 places, no pixel of a skipped chunk would have been visible. The window "culling" of the debug UI shows
which chunks are skipped.

**Other things behind hills**: `terrain_update()` calculates the horizon before anything is drawn, so later it can be
used for any box in the world. `culling_is_box_visible()` combines it with the test against the view, and is used for:

- squares of 40 m with buildings,
- tiles with distant trees,
- tiles with small plants,
- parts of streams,
- each small detail, like a fence or a stack of wood.

The boxes have the real size of what is drawn. A sphere around a part of a stream would be much too high, so it would
hardly ever be hidden. Only the picture itself leaves these things out, not the shadow maps, because a house behind a
hill can throw a shadow on the hill. In 96 views at 24 places, not a single pixel was different in the debug view
without small plants. Rocks, close trees and props don't have this test, because they are almost never hidden.

The surroundings have their own maps with large pixels (50 m). The shader bends the borders between the pixels with
noise and makes them narrow, otherwise fields next to the map would look blurred.

**Medium distance**: the materials fade out between 60 and 400 m, behind that only the maps are visible. So everything
which should be seen from a distance is written into them when the world is created, and costs nothing in the shader:

- `spots()` in `landcover.c`: dry and wet spots in meadows with sizes of 8 to 60 m (wet in hollows, dry on ridges), and
  fields where the crop doesn't grow everywhere.
- `draw_structure()` in `terrain.glsl` is the exception, it's calculated for each pixel. The map has no detail smaller
  than 5 m, and without it pastures, heaps and fields looked like smooth clay. The same patterns are visible at all
  distances, so nothing appears or disappears when the camera moves. Up close, they are only differences in color. With
  the distance, they slowly get a lit and a dark side, from 50 m to 330 m. They disappear before they are smaller than
  two pixels, because they would flicker. There are two kinds:
  - `draw_clumps()`: rough open land has clumps of heather, bilberries and high grass, 2 to 6 m wide. How many there are
    depends on the type of the land (`LAND_ROUGH`), and there are none in forests.
  - `draw_field()`: fields consist of plowed beds, 6 m wide, with a dark furrow between them. Rye and oats have bright
    spots where the wind and the rain have pressed them down, and green ones with weeds where the crop is thin. From a
    distance, one also sees the waves which the wind makes in the grain. Stubble has the strips which the people left
    when they cut the crop, with green furrows. Plowed earth is darker where it's wet.
- `draw_structure()` has to use the same pixel of the control map as the textures. Otherwise the irregular borders
  between two types of land would be in different places, for instance with the color of wet earth on a meadow.
- Each field has its own brightness, with a strip of grass between two fields.
- Rye and oats have a height. The normal map contains the edges of the fields (`finish_normals()`), and the ground next
  to high grain is darker. Where the plants end, the terrain is raised to the top of the grain (`info.w` in
  `terrain.glsl`). The plants grow while they are still hidden in the raised terrain, and it only sinks closer to the
  camera, where all of them have their full height (`CROP_LOW`, `CROP_FULL`). So the top of a field always has the same
  height.
- The control map only knows the type of each 5 m cell. From a distance, a raised field with such a border looked like a
  staircase. Therefore the cells at the borders of rye and oats have a mask which says what belongs to the other side,
  for 3x3 parts of the cell (`find_borders()`). The terrain uses the smoothed height from `landcover_crop_height()`, and
  the plants `landcover_exact_type()`. The mask is created together with the map, because the data about the farmland
  doesn't exist anymore later.
- The border of a raised field is a steep slope, about as wide as the distance between two vertices. Everything which is
  mapped from above would be stretched there, most of all the irregular border between the field and the ground beside
  it. Therefore the shader decides by the height what belongs to the field, finds the direction of the slope with
  derivatives (`grain_slope()`), and draws upright stalks on it which are darker at the lower end. The light is the one
  of the ground, like for the plants. This ends at about 100 m, because the exact border would show the 5 m cells of the
  map.

Close up, fields also have stripes in the direction of the plow. The map with the land types has no filter, only the
density of the forest is interpolated (`forest_density()`), so grass and needles are mixed at the edge of a forest.

### Roads and streams

The ground isn't replaced by other meshes there, the quadtree only has two more levels (`DETAIL_LEVELS`) for chunks
with a road or a stream. So there are no seams, and plants, stones and the player use the same height.

- `ground_info()` returns the final height, and in `.fine` how much of it needs small triangles. Chunks with less
  detail leave this part out, otherwise ruts would be zigzag lines there. It fades out with the vertices, and is 0 where
  the detailed chunks can end (`GROUND_FINE_ROAD`, `GROUND_FINE_SHORE`), otherwise there would be a step.
- Even a slow change is distracting when it's close: in front of the camera, a flat brown stripe becomes a road with
  ruts. So with medium and high quality, chunks with a road or a stream are split further away than the others
  (`detail_split` in `terrain.c`). The ruts and banks appear at 90 to 115 m with high quality, at 60 to 77 m with medium
  quality, and at 38 to 49 m with low quality. Doing the same for the whole ground would need far more triangles, and
  nobody would see it there.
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

**Steep rock** (`rock.glsl`): dark gneiss and mica schist with moss, split into thin layers which are tilted in the same
direction everywhere (`rock_layer()`). The texture is used from two sides, so it isn't stretched, and in two sizes. It
shows calm slabs with only a few open joints, because rock with a dark line around each block looks like a wall built of
stones. Grass grows on the ledges. The ground and the large rocks have the same material, so the border isn't visible.
Where it isn't steep, the relief is much weaker, as if soil fills the joints. Otherwise, each of them would be a black
line in the grass when the sun is low.

The texture itself is a neutral grey, and `tint_rock()` gives it one of two colors: the dark grey of old, weathered
rock, or a reddish brown where slabs broke off later. Some areas of about 150 m are mostly grey and others mostly brown,
and within a cliff the border follows the layers. There are also a few spots of yellow lichen. Basalt has its own
colors.

**Large rocks** (`procgen/impl/rock.c`, drawn by `rocks.c`): one mesh for each group of rocks. Each body is a box whose
points are moved to the surface along rays from the center. Then some cells between the layers and joints are pushed
inside, like weathered rock (`weathering()`). Rock breaks with sharp edges, so all triangles are flat: the shader
calculates their normal from the derivatives of the position (`flat_normal()`). The normal in the mesh isn't used, this
way neighbours can share their vertices. They are 0.4 m large up to a distance of 70 m, then 1 m, and 2.4 m from 300 to
1500 m. Further away, the material of the ground is enough. The low slabs in the forest (`is_low`) use a quarter of
these distances, because trees hide them anyway. In the second and the wide shadow map, a rock uses the next coarser of
these meshes, so close rocks need a second mesh in memory.

**Columns of basalt** (`rock_basalt_mesh()`): only the sides which aren't hidden by the next column, with dark
corners in the gaps. They are gray, each one a bit different, with stains and a few cracks across (`sample_basalt()`).
Because they have few triangles, they are drawn up to a distance of 4 km.

**Feet of trees and houses**: the ground map shows from above how much light from the sky reaches the ground. Each tree
is a soft dark spot there. For houses, the distance to the next building in the normal map is enough.

## Trees (`src/vegetation/`)

30 variants of 17 species, placed in tiles of 160 m. How they are built (`procgen/impl/tree.c`):

- **Broadleaf trees**: the leaves come first, cards with a leafy twig (1.3 to 2 m) near the surface of the crown. Its
  shape is different for each species. The lowest branches of beech and maple rise into the crown (`rise`), and the
  leaves of a beech twig are in a plane (`flat`). The proportions of the trees in the open were compared with photos:
  the crowns of beech, oak and maple are nearly as wide as they are high, and most crowns start low above the ground.
- Branches don't grow evenly, which used to leave large holes in the middle of some crowns. `fill_holes()` looks at the
  crown from seven sides and adds side branches where no twig is in the way. It leaves the outline alone: a crown with
  an even surface looks like a ball from far away, and like a hedge at close range. The pine is left out, because its
  clumps of needles are separate in reality too.
- **Wood of broadleaf trees** (`build_wood()`): a trunk with 4 to 8 large branches. Then each twig with leaves grows in
  a curve out of the best place on the wood which is already there. A branch is as thick as all of its side branches
  together. Without this, trees look like a bundle of sticks.
- Trunks and branches are continuous tubes (`mesh_pipe()`), separate parts would have cracks where they bend.
- **Spruce and fir**: each branch is a bent strip with the shape of a roof, the twigs of spruces hang down.
  The twigs of firs are flat, so each branch has two more of them, tilted and in different heights. Without them, a
  branch is only a horizontal line from the side.
  A branch which points to the viewer fades out like all cards which are seen from the edge, so it can't hide the trunk.
  Short twigs around the trunk do this instead (`add_inner_twigs()`), and inside of the crown the trunk is dark.
  Old firs have a wide and flat top, called "nest of a stork" (`.nest`), young firs and spruces are pointed.
- **Trees from the inside of a forest** (`TREE_*_FOREST`): a long and straight trunk, and a crown only in the upper
  half. The crowns are nearly as wide as the ones in the open, so that they close the canopy. All species which are
  common there have their own variant, spruce and beech have two. The vertex colors get darker from the top of the crown
  down to the trunk (`shade_below_crown()`), because the shadow maps only know the sun and not the light of the sky.
- Normals and occlusion depend on the position in the crown and in the bunch of leaves, not on the direction of the
  card. Cards which are seen from the edge fade out. Both hide that the leaves are painted on polygons.
- **Bark**: spruce (reddish brown, small scales), fir (grey, small plates), beech (smooth), oak (long ridges with deep
  furrows, also for linden), birch, aspen (dark diamonds), pine (long plates) and sycamore maple have their own texture.
  Alder and apple use the one of spruce, rowan and hazel the one of beech, crack willow the one of oak and goat willow
  the one of aspen, with another tint (`bark_tint()`). The upper part of a pine is orange. The lower end of the trunks
  has moss in the north.
- Leaves have about the real size (10 cm) and the real brightness: they reflect only 1 to 8 % of the light. Brighter
  or more saturated greens quickly look like a cartoon.

| Distance | |
| --- | --- |
| up to 30 m | detailed mesh |
| up to 50 to 80 m | mesh with fewer cards, small trees change to it earlier |
| up to 2.1 km | impostor: image of the tree from the nearest of 4 sides, with normals, so it's lit like a mesh |
| further | part of the terrain |

How far a tree is a mesh depends on its height (`mesh_part()`): 80 m from a height of 20 m on, less for smaller ones,
but at least 50 m. The transition to the impostor also gets shorter, it's 8 m wide for high trees. So all trees change
at about the same size on the screen. There are many trees in this ring, and in the transition both levels are drawn:
when it was 18 m wide, it had more than half of the triangles of all near trees from the Ochsenkopf. With a limit of 30
m instead of 50 m, bushes were blurred too close to the camera, and it saved only a little more. Stumps and stones have
no impostor and disappear there, so they keep the 80 m.

All levels of a tree must have the same size, otherwise it grows or shrinks in the transition. The second mesh of a
broadleaf tree has a part of the same twigs with slightly larger cards. It always keeps the ones at the ends of the
branches, they are the outline of the tree. Much larger cards would save a few more triangles, but they close the gaps
in the crown and make it darker. Trees in the open also keep the branches which can be seen below their crown. The
second mesh of a spruce or fir has all of its branches, because each missing one is a gap in the outline. They only bend
less, and half of the short twigs around the trunk are left out.

Some branches are too thin to be drawn. In the second mesh, most of the leaves around such a branch can be missing too,
and the last ones would float in the air next to the tree. `drop_loose_leaves()` removes groups of up to 8 cards which
touch neither other leaves nor a visible branch.

In a transition, each pixel shows one of the two levels (`transition()` in the shader). When both were visible at the
same time, the crown was up to 48 % larger for a moment. To check it, put trees in front of the sky and count the
pixels: the levels differ by less than 10 % for nearly all of them.

Impostors are rendered once at the start, into a texture with 4096x2048 pixels (89 MB with normals and mipmaps). An
image has 128x256 pixels and is only as wide as the tree, so slim trees don't waste pixels and time. There's space for
one more variant, the last entry of the sizes in the shader must stay empty. Each side exists twice: horizontal, and
from 35 degrees above, for the view from a hill or from the air. The image is turned
to the camera around its center. The lookup in the shadow map uses a point on a round crown in front of the image. With
the normals of the image instead, each bunch of leaves which is turned away from the sun was a dark spot.

In the second shadow map, trees are impostors which are turned to the sun. The first one has meshes up to 30 m, and also
impostors behind them, because shadows are long in the evening. The crowns of the trees in a forest are high above the
ground, so these are always impostors (`shadow_mesh_dist()`). Meshes are expensive there, because the leaves of many
crowns are behind each other.

A mesh also throws shadows on the inside of its own crown, but an impostor is flat. Without a correction, a tree was
bright in front of the image and dark behind it, with a straight line in between. So each pixel of the image gets a
depth somewhere in the round crown (`fs_impostor_shadow`), in a fine pattern which the filter of the shadow map mixes.
Leaves get darker the deeper they are in the crown. The wide shadow map does without it, because its pixels are too
large.

The shadow of a mesh has the opposite problem: each card with leaves throws a hard shadow with straight edges on the
next one. For leaves, each sample of the first shadow map has another depth (`soft_sun_shadow()`), so that a shadow
only gets completely dark up to 2 m behind the card. It would look the same with different depths in the shadow map,
but a shader which writes its own depth is slow when many crowns are behind each other.

The shadows of both still don't look the same, and a tree would change at once while the tree itself is still the same
mesh. That's why this change also has a transition with a pattern (`SHADOW_FADE`), which the filter of the shadow map
blurs. For the same reason, `sun_shadow()` blends the first two shadow maps where the first one ends.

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
  because the branches are visible.
- A twig has only one or two cards (`add_leaves()`), a bit larger than the painted twig would need.
- The cards are as wide as the painted twig, calculated from the texture (`foliage_shape()`).
- The outer cards are drawn first (`sort_from_outside()`), and near trees before the ones behind them. The triangles of
  a card stay together, so that the GPU can reuse their common vertices when it draws with an index buffer (WebGL2).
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
  `camera.c`), but only a bit, otherwise the forest isn't dark anymore. The contrast between the shadow and the spots
  where the sun breaks through comes from `ambient` and `SUNSHINE`, see "Light".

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
- on the open slopes around Schwarzenberg, groups of bushes with a few birches (`add_scrub()`), and low bushes near the
  cottages in front of the wall. The garden beds stay free, and nothing grows inside the wall

**Roads through a forest** have a strip of 2 to 4 m without trees on both sides, which is sometimes wider and sometimes
narrower (`open` in `landcover.c`). Only grass, herbs and a few bushes grow there. Behind the strip, the forest starts
with high trunks, and not with the closed row of wide trees and bushes of a real edge: `is_forest_road()` in `forest.c`
checks whether all open places around are close to the road. Otherwise the road would be a dark tunnel.

The branches of a wide spruce or fir reach down to the ground, so none of them grows where it would hang into a road
(`hangs_into_road()`). In the open, there's no tree in such a place. On a road through a forest, it's one with a long
trunk instead, because it stands between other trees there. In and next to a forest, the same check also keeps all other
trees with low branches and the shrubs away from the road.

`plants.c` uses the same habitats: ferns at wet places, and high grass and flowers at the edge. Below old trees, nearly
nothing grows, only a few groups of blueberries and ferns. The floor is a carpet of needles below conifers and of old
leaves below other trees, and `terrain.glsl` adds patches of moss.

Dead spruces grow in stands of their own. Low outcrops, loose stones, stumps and fallen trees are placed like trees
(`variants.h`), but have no impostor. Some stumps have new shoots. There are hardly any stones in the meadows, the
farmers put them into the hedges.

## Mood

The colors were compared with photos of the real mountains. [colors.md](colors.md) has the measured values, explains how
to compare them, and says where to change what. In short:

- Meadows aren't an even green. Dry, green and dark patches change every few meters, and the grass grows in tufts.
- Forests are the darkest part of the picture. They are mixed like at that time: beech and fir in the valleys and on
  the slopes, more and more spruce on the heights.
- `weather=` goes from a clear sky (0) to heavy clouds (1), the default is 0.5. With clouds, the sun is weaker, the
  light from the sky is stronger and grey, there's more haze, mist in the valleys, and wind. The sun still breaks
  through in some places.
- `fog=` is separate from it, see "Haze, fog and rays". 0.5 fills the valleys, and hills look out of it. With 1, the fog
  is everywhere, and one can see for about 200 m.
- Soil is grey-brown, roofs are weathered.

`post.glsl` is the last step for all colors: warm light, slightly cool shadows, saturation, tone mapping, then a real
white and an S-curve for more contrast. Change the contrast there, not in the materials. The tone mapping mostly keeps
the hue. With separate curves for red, green and blue, a sunset is yellow, because red can't get brighter but green can.

## Small plants (`plants.c`)

Grass, flowers, high herbs, rye, oats, ferns, blueberries and sedge, up to 55 m around the player (30 or 80 m with
other quality settings). Each flower grows in patches on its own kind of land (`choose_flower()`), see "Flowers" in
[history.md](history.md). Plants are mixed with the color of the ground, so the petals in the texture are darker and
more saturated than in reality. They move in the wind.

Each plant consists of two planes at a right angle. Until 1 January 2027 most of them had a third one. Without it, the
grass looks the same, and from close up flowers have fewer blossoms and blueberries are a bit thinner.

The high herbs beside roads and water are visible much further away, because they mark the line of a road or a brook in
the landscape. They keep their full size up to 115 m and disappear at 160 m (`herb_range`). Everything else there, like
sedge and ferns, ends with the grass. There are only a few herbs, at most about 260 in a square of 24 m, so they have
their own, larger tiles (`LAYER_HERBS`). The long range costs 6,000 to 14,000 triangles, and its GPU time is below the
noise of the measurement.

Two things make them fit into the landscape from far away. The map for `ground_below()` ends at about 50 m, so each herb
also stores the slope of its ground (`pack_slope()`). Without it, the herbs on a bank in the shadow suddenly became
bright there. And their texture is darker than the real colors (`darken_herbs()` in `foliage.c`), because the grass
around them is dark, too.

The other plants disappear one by one with the distance, from 35 % of the range on. The plants of a tile are sorted by
the distance where they disappear (`plant_reach()`, which must be the same as `limit` in `vs_plant`), and a table in
each tile says how many of them can still be visible. So a tile in the distance only draws the first part of its plants.

The foot of a plant has the color, normal and light of the ground, and higher up it changes to the light of leaves.
Without this, grass is much brighter than the ground when the sun is low. The vertex shader reads the color and the
slope from the map of the ground around the camera (`ground_below()`), see "The edge in the ground". Meadows also get a
bit more light from a low sun than bare ground (`ground_light()`), because their blades stand upright.

**Short grass** (`short_grass()`) fills the gaps between the tufts, because one would see the bare ground there from
close up. Each tuft of grass in open land gets two more, which are lower, with broader and fresher blades, from the same
cell of the texture as the sedge. They are only visible up to 19 to 23 m (`SHORT_RANGE`). The grass costs about 10 % of
a frame when one looks down at a pasture, and 3 to 11 % while running through the villages and fields.

**Grain** (`choose_grain()`) was sown by hand on poor soil, so no part of a field looks like the next one. It's lower
and thinner in the furrows and on bad soil, and grass grows in the gaps. Some parts are paler, others still green. The
wind and the rain have pressed it down in patches, always a whole patch in the same direction (`vs_plant`). The furrows
are the same ones as in `draw_field()`. In the texture, a clump has 22 stalks of different heights, with dry leaves and
nodding ears (`paint_grain()`).

Before, a clump had three planes with 44 stalks each, which was more than 800 stalks per square meter, and the fields
north of Grünhain were the slowest place of the world. Four things changed that:

- There are fewer clumps, and they have two planes instead of three.
- All small plants are drawn from front to back, one tile after the other.
- From 6 to 15 m on, the terrain is already raised to 42 % of the height of the grain (`CROP_FLOOR`). It hides the lower
  ends of the stalks and everything behind them, and is dark there like the inside of a field. The grass between the
  grain has to be higher than that.
- In the distance, the grain takes the color of the raised terrain, otherwise single plants would be visible as pale
  dots from above.

| million GPU cycles per frame | before | after |
| --- | --- | --- |
| `x=-580 z=-3650 yaw=315` | 12.2 | 7.3 |
| `x=-340 z=-3890 yaw=315` | 11.7 | 8.6 |
| the first one from above, `fly=15 pitch=-20` | 10.6 | 9.6 |
| Raschau, nearly without grain | 8.1 | 8.1 |

**Beside the roads** there's a strip of up to 3 m where nobody mows or plows. Most of it is high grass, with groups of
high herbs in it: tansy, toadflax, field scabious and mugwort (`choose_herb()`). Nearly all plants of a group are the
same species, and it gets thinner and lower towards its edge. Mixed species with the same distance everywhere look like
a flower bed. In the villages there are only a few of these groups, where nobody walks. Which species there are, and
why, is explained in "Herbs" in [history.md](history.md). All plants have the same size in the instance buffer, and a
flower takes the place of a tuft of grass, so more flowers don't cost more time.

**Beside brooks and rivers** there's also a strip where nobody mows, 1 to 4.5 m wide (`is_bank()`, `choose_on_bank()`).
It has groups of horse mint, meadowsweet, wood angelica and, below trees, touch-me-not balsam. Between them grows grass,
and sedge close to the water. In the villages there are fewer of these groups. The species are explained in "Plants
beside the water" in [history.md](history.md).

All plants consist of two upright planes which cross each other. This works for stems with small or narrow leaves, but
not for large ones which lie flat: butterbur was tried here, and from close up its leaves looked like disks of
cardboard.

A new plant is a cell in the texture (`foliage_paint()` in `procgen`), and a rule in `plants.c`. All 36 cells are used
now. There are 6 bits for the cell in `plant_t`, so 64 would be possible, and the other 2 are the shadow of the forest.
The texture has 6 x 6 cells with 512 pixels each. With more than 8 rows or columns it would be larger than 4096 pixels,
which isn't possible on all phones.

## Forest floor and roadsides in the texture (`terrain.glsl`)

Below conifers the ground is a carpet of needles, and below other trees there are fallen leaves. It depends on the share
of conifers, which the control map contains. It comes from the same function that chooses the trees
(`landcover_conifers()`), and uses the 4 bits which are the direction of the furrows in a field. So that the carpet
isn't the same everywhere, there are spots of dark earth, damp hollows and leaves which just fell. Moss has its own
texture with small shoots, and grows over the leaves at the edge of a patch: where both are mixed, the higher one is
visible.

The strip beside a road has the texture of grass, also in fields, so it separates the road from them. The road itself is
trampled earth with only a few stones, as many pale ones look like confetti. On the strip between the ruts grows grass.

## Buildings (`src/buildings/`)

Two walls in the same plane flicker, because the depth buffer can't decide which one is in front. So each part of a
building leaves out the walls which another part already has (see `abbey()`), or is at least 1.5 cm in front of it.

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

In the picture, each building of a detailed mesh has its own test against the view (`add_scene_draws()`).
Everything which is flat on a wall (half-timbering, windows, doors, corner stones) is at the end of a detailed mesh.
That's half of the vertices in a town, and the shadow maps leave it out. Its shadows would only be a few centimeters
wide, and are only missed when the sun shines along a half-timbered wall. Beams which stick out belong to the rest of
the mesh.

The first shadow map is hardly larger than a square of buildings, so in the shadow maps each building of a detailed
mesh has its own test (`add_shadow_draws()`). The second shadow map, with pixels of 15 cm, gets the simple mesh of each
building. Gardens, carts, wells and other things without a simple mesh keep their detailed one there. The wide shadow
map only gets the simple meshes.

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

**Details** (`procgen/detail.h`, drawn by `details.c`): sections of fences, the loose stones on walls, logs, bundles of
brushwood, vegetables, herbs, haystacks, graves, and nearly everything in the fields aren't in the mesh of their
building or prop. `building_mesh()` and `prop_mesh()` only return a list with their positions, and each type is one mesh
with many instances of 32 bytes (`object_instance_t`). They are collected again in each frame, like the trees. Behind 25
m, a simple mesh is enough (haycocks 45 m, sheaves and haystacks 60 m). A stack of wood has hundreds of logs, so behind
45 m it's only a few boxes (`DETAIL_STACK`) with their ends as a texture, and the logs shrink into them. Both sides of a
leaf use the same vertices, a cabbage has 67 of them.

**What is too small isn't drawn** (`collect()`): a detail shrinks and disappears when it would be smaller than two
pixels (`MIN_PIXELS`), so its range depends on its size, the resolution and the field of view. The size is that of a
square with the same area, seen from the side. At a height of 720 pixels, a small field stone can be seen up to 80 m, a
heap of dung up to 240 m and sheaves up to 480 m. Some types also have a fixed limit: vegetables 50 or 90 m, stones on
walls 150 m. The same rule applies to the shadow maps with their own pixels: in the second one they are 15 cm wide, so
it only gets what is larger than 30 cm, and only the types in `has_far_shadow()`. Each detail also has its own test
against the view and the shadow maps, because a whole cell is mostly outside of the picture when the camera is in it.

A fence of pales consists of sections with 8 pales, about 2 m long. The pales used to be separate instances, but there
were thousands of them in a village, and each one only has a few triangles. There are four different sections, and half
of them are turned around, so that a fence doesn't look too regular. The pales have to stay upright on a slope, which a
rotation can't do. That's why an instance also has a slope, which moves the vertices up or down along x.

**The edge in the ground** (`fs_soil` in `common.glsl`): a wall would end at the ground with a hard line. So the terrain
around the camera is also drawn from above (`terrain_draw()` with `RENDER_SOIL`), into a map with its color and a depth
buffer which is its height: 256x256 pixels for 128 m. Houses, trunks and rocks read it in `blend_soil()`. Up to about
10 to 30 cm above the ground, they get its color and its normal. Most pixels are higher and only read one texel. The
small plants use it too.

Each pixel of the map runs the whole shader of the ground, with all details. So the map is only drawn again after the
camera has moved 8 m, or when missing chunks nearby have been created (`terrain_near_changed()`). It's also small: a
pixel is 50 cm wide, about the distance between two vertices of the terrain close to the camera. With 1024x1024 pixels
nobody sees a difference, but drawing it takes 3.4 ms instead of 0.7 ms on an M1 Pro. The old map can't be moved and
reused: ruts and banks only exist in the chunks close to the camera, so the ground which comes closer has to be drawn
again with more detail.

**Small things in the fields** (`procgen/impl/prop.c`, drawn by `props.c`): sheaves, haycocks, heaps of stones and dung,
and the banks of stones between the fields, from the list in `world/impl/scatter.c`. There are 47000 of them, half of
them are parts of banks, 3.4 m long. They are details, see above, and only exist in the squares of 128 m which are up to
800 m away. The normals of straw and hay look upwards, because the side in the shadow would be black.

A bank consists of single stones only up to 70 m (`DETAIL_FIELD_STONE`, 34 for each part). They shrink into a mesh with
11 large stones (`DETAIL_BANK`, 110 triangles), and behind 150 m a rough shape with 16 triangles replaces it. Heaps of
stones do the same. Banks are the only exception from the rule with the two pixels: they are long lines in the
landscape, which are still visible when a single part is too small.

In the distance, all props of a square used to be a single mesh. That needs less work on the CPU, but single props can't
be left out: in Raschau, they had 210000 triangles per frame, and many of them were lower than a pixel.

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
- The sun is 1.45 times as bright as in the model (`SUNSHINE`), while the light in the shadow is a bit weaker
  (`ambient` in `render_params_t`). Otherwise there's too little difference between the lit and the dark side of things,
  and a sunny day looks flat.
- When the sun is low, its light is pink and not yellow or orange as in the model, and everything that is further away
  from it turns grey blue like lead (`twilight_color()`). The sky and the sun are also darker than the adaptation of the
  eye alone would make them, but not the light in the shadow, so the land stays visible. In photos of the mountains only
  the sky glows at this time, not the land, so the haze in front of the land mostly has the color of the air in the
  shadow (`glow` in `render_light_t`).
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
- Sun map (`sunmap.c`): 336 frames for each step. The new map is copied to the GPU in 48 parts, and then blended with
  the visible one, one of 24 strips in each frame.

When the time jumps, for instance with T and G, everything is calculated at once. This also happens when the sun and the
moon are exchanged, it's one longer frame while it's dark.

The pixels of the shadow maps are aligned to a point near the camera (`set_shadow()` in `render.c`). With the center of
the world, they would turn around a point which is kilometers away, and all edges would flicker while the sun moves.

## Night sky

The game starts on 28 August 1450 in the Julian calendar (6 September in the one of today). This night has everything:
it's dark at about 20:00, with the Milky Way above the head, and at 20:30 the moon rises, five days after full moon.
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
  takes away light close to the horizon, and there stars twinkle more. Planets don't. Bright spots look white, so
  Mars has a much stronger red than its real color, and is visibly orange. In the evening the brightest ones appear
  first, and the moon hides the faint ones.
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
`render.c`), the clouds (`qualities` in `sky.c`), the plants and trees (`vegetation_set_quality()`) and the terrain
(`qualities` in `terrain.c`). All effects also exist in the lowest quality. The default is 2, only the plants have the
values of 1. This is also what "high" on the start page means.

| | 0 | 1 | 2 |
| --- | --- | --- | --- |
| scene, million pixels | 0.7 | 1.2 | 1.9 |
| size of each shadow map | 1024x1024 | 1024x1024 | 2048x2048 |
| samples of the shadow map | 4 | 9 | 9 |
| materials | 256x256 | 512x512 | 512x512 |
| anisotropic filter of the materials | 2x | 8x | 8x |
| picture of the clouds | 512x512 | 1024x1024 | 1536x1536 |
| light in the air | 64x36x16 | 128x72x24 | 192x108x32 |
| range of the grass | 30 m | 55 m | 80 m |
| range of the high herbs beside roads and water | 30 m | 160 m | 160 m |
| share of the distant trees | 30 % | 50 % | 75 % |
| trees are detailed meshes up to | 18 m | 30 m | 30 m |
| trees are meshes up to | 55 m | 80 m | 80 m |
| image of an impostor | 64x128 | 128x256 | 128x256 |
| split distances of the terrain | 50 % | 100 % | 100 % |
| roads and banks have details up to | 49 m | 77 m | 115 m |

The lowest quality is for phones. Their screens have few pixels, 844x390 for instance, so the scene is never larger than
the limit in the table, and vertices and shadow maps cost more than they do on a laptop. It has its own shader for the
ground (`terrain_low`, the parts with `LOW_QUALITY` in `terrain.glsl` and `rock.glsl`): each material is only read once,
without the second size against the repetition, and the moss and the patches of earth in the forest are missing.

The sizes of the materials and of the impostors are chosen once at the start. When the quality changes
later in the debug UI, they stay as they are, everything else changes immediately.

## Textures (`src/procgen/`)

30 materials (512x512, color, height, normal, occlusion) and an atlas with leaves and grass (2048x3584) are painted on
the CPU at the start. The GPU only gets the smaller mip levels of the atlas, from 1024x1792 on. The largest one would
take 40 MB, and is only visible for leaves closer than about 2 m. `procgen` only creates pixels and vertices in memory,
`src/gfx/` copies them to the GPU. A `gfx_texture_t` is an image together with its view, for all textures with pixels
from memory. Color and depth buffers of render passes (scene, shadow maps, light in the air, clouds) are a
`gfx_target_t`.

## Map

`src/map/impl/map.c` is the map for the player (M or Tab), drawn into the last pass, on top of the picture. `map_data.c`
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
  UI. It is chosen at the start with `lang=de` in the args (`src/text/impl/lang.c`), and in the browser with the flags
  on the start page, see [Web pages](#web-pages). Short texts are pairs at the place where they are used (`tr()`),
  longer ones are in the tables of `guide.c`. The names at the top of the screen have a font without umlauts, so
  `places_ascii_name()` writes them as ae, oe, ue.
- **Panel** (`add_panel()`): next to the map are the place, the view direction, the height, the time of day, and buttons
  for everything that also has a key. They are made of the same lines as the map. `map_pressed_button()` only says
  which one was pressed, and `do_map_button()` in `main.c` does the same as for the key. The buttons for the time repeat
  while they are pressed. A slider changes the volume, `map_volume()` returns its position after it was moved. On a touch
  screen the buttons are larger, and the keys are left out. `hud_map_layout()` decides where
  the map and the panel are: side by side, or the panel above the map on a narrow screen. On a low screen, like a phone
  on its side, the names at the top are left out, because there's no space for them.
- While the map is open, the mouse is free, and the player can still walk. Closing it catches the mouse again if it was
  locked before.

## Touch screens

The web page asks the browser if the main pointer is a finger (`pointer: coarse`). This is true for phones and tablets,
also for iPads, which call themselves Macs. Everywhere else, the first touch switches to the controls for fingers. In
the native version, `touch=on` shows them for tests.

- **Sticks** (`sticks.c`): two rings at the lower corners, the left one walks and the right one looks around. They only
  show what the fingers do: a finger can start anywhere in the left 40 % or in the rest of the screen, and the ring
  jumps to it. The ring on the right follows the finger, because only the way of the finger matters there, not the
  distance from the center. The shader draws them from distances to simple shapes, with a dark edge for bright skies.
  They are hidden during the attract mode and while the map is open.
- **Landscape format**: there is no meta tag for it. `app.webmanifest` asks for it when the page is started from the
  home screen, and `shell.html` locks it in fullscreen mode. Both only work on Android. For all others, `shell.html`
  shows a request to turn the device while it's in portrait format. A tap hides it, and starts the fullscreen mode where
  that's possible.
- **Quality**: on such a device, the start page selects low quality, but visitors can change it.

## Debug view

The key V, `debug=on`, or the checkbox "debug view" in `miriquidi-ui` shows the geometry without any textures, light or
transparency. Each thing which is drawn has its own color:

| | color | one shade is |
| --- | --- | --- |
| blocks | orange | a chunk of the terrain |
| meshes | blue | a mesh or a copy of it, its pieces (up to 128 triangles) are a bit different |
| tiles | green | a page: 64 distant trees or small plants |

All distant buildings are parts of the same mesh, so only their pieces are different. The colors of copies come from
their position, because the number of a copy can change in each frame.

The leaves of a tree look mixed, because its cards are sorted from the outside to the inside of the crown (see
`sort_from_outside()`). A piece is therefore a shell around the crown and not a branch.

Leaves, grass and distant trees are complete rectangles there, so one also sees how much of them is transparent. The
sky and the shadow maps are the same as always. The WebGL2 version shows everything in grey, because its shaders don't
know what they are drawing.

It has its own shaders, so it doesn't cost anything when it's off. Each vertex shader for the scene is a block which is
included twice, the second time with `DEBUG_VIEW`. Its outputs are declared with `VARYING`: normally that's `out`, but
with `DEBUG_VIEW` they are normal variables, because sokol-shdc wants the same outputs and inputs in both shaders. The
fragment shader is always `fs_debug_view` in `common.glsl`. `render_scene_pipeline()` creates the pipeline from the
normal one when it's used for the first time. A new shader for the scene needs both.

## Debug UI

`miriquidi-ui` is the same program with `MIRIQUIDI_UI` and `SOKOL_TRACE_HOOKS`, plus `ui*.c` in
`src/hud/impl/` and `render/impl/culling.c`. In the normal version, the functions in `ui.h` are empty, and Dear ImGui
isn't linked.

- Values which can be changed are in `render_params()`, `sky_params()`, `vegetation_params()` and `settings_t`. A new
  slider is one line in `init_params()`. The normal version uses the same values, only without sliders.
- "copy changes" copies all changed values as text, "copy view" the args for starting at the same place.
- The map has three images which are painted from `landcover_maps()`. Streams, paths and buildings are drawn on
  top, so they are sharp when zoomed in.
- The culling window shows how many things are drawn, how many are outside of the picture, and how many are obscured
  by hills. Below the numbers is a view from above with the whole quadtree of the terrain, colored by the result or by
  the size of the chunks. The other things are rectangles with the size which is used for the test against the hills,
  and the tooltip describes the smallest one below the mouse. Single buildings are only counted in the squares nearby,
  and details only in the squares and tiles which are in the picture, because the others are never tested. The window
  is only about the picture, not about the shadow maps. The drawing code reports its decisions with
  `render/culling.h`, which only records them while the window is open. In the normal version, `culling_is_visible()`
  is the same as `render_is_visible()`.
- Keys: U hides the UI, M this map (Tab is the map for the player, see "Map"), K the culling window. Walking also works
  while a window has the focus.
