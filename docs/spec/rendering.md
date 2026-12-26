# Rendering

## Frame

1. Two shadow maps (26 m and 150 m) in one 4096x2048 depth texture.
2. The scene with 4x MSAA: buildings, terrain, trees, plants, sky, water. The shaders already apply fog and
   tone mapping, so the target can be RGBA8.
3. Resolve, sharpening, vignette, HUD. The scene has at most 1.9 million pixels, larger displays are scaled.

Shadows which are further away come from the "sun map", a 1024x1024 texture with the shadows of mountains and forests.
It's calculated on the CPU when the time of day changes.

## Terrain (`src/terrain/`)

A quadtree of chunks with 48x48 quads. The smallest chunks are 30 m wide (0.6 m between vertices). Vertices move
smoothly to the next lower level of detail, skirts hide the gaps between chunks. A limited number of chunks is created
per frame. The shader mixes painted materials by the maps from `landcover.c`, with noise at the borders. Beyond 2 km,
the terrain is raised by the height of the trees.

## Trees (`src/vegetation/`)

16 variants of 9 species, placed in tiles of 160 m. How they are built (`trees.c`):

- **Broadleaf trees**: trunk, main branches, side branches. Branches end at the surface of the crown, its shape is
  different for each species. Cards with a leafy twig (1.3 to 2 m) are only placed where a side branch is.
- **Spruce and fir**: each branch is a bent strip with the shape of a roof, the twigs of spruces hang down.
- Normals and occlusion depend on the position in the crown and in the bunch of leaves, not on the direction of the
  card. Cards which are seen from the edge fade out. Both hide that the leaves are painted on polygons.
- Leaves have about the real size (10 cm) and the real brightness: they reflect only 1 to 8 % of the light. Brighter
  or more saturated greens quickly look like a cartoon.

| Distance | |
| --- | --- |
| up to 30 m | detailed mesh |
| up to 95 m | mesh with fewer cards |
| up to 2.1 km | impostor: image of the tree from the nearest of 4 sides, with normals, so it's lit like a mesh |
| further | part of the terrain |

In a transition, the next level appears before the old one disappears, with alpha-to-coverage and some dithering.
Impostors are rendered once at the start. In the second shadow map, trees are impostors which are turned to the sun.
With more distance, fewer trees are drawn (sorted by a random rank), and they get slightly larger.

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

## Small plants (`plants.c`)

Grass, flowers, rye, oats, ferns, blueberries and sedge, up to 55 m around the player (30 or 80 m with other quality
settings). Their lower part has the color of the ground. They move in the wind and are pushed aside by the player.

## Buildings (`src/buildings/`)

`building_mesh.c` has a function for each building type. All buildings in a square of 107 m are one mesh. The simple
meshes always exist, meshes with windows, doors and beams are created when the player is closer than about 230 m.

## Water (`src/water/`)

A strip along each stream, with waves which follow the flow direction, sky reflection and foam in fast water. There's no
depth texture in the shader, so the depth is calculated from the shape of the stream bed.

## Light

Late summer sun at 50.5 degrees north. Colors of sun and sky are interpolated between keys for the height of the sun. In
the morning and evening there's mist in the valleys, and light in the windows. At night the moon has the role of the
sun.

## Textures (`src/procgen/`)

16 materials (512x512, color, height, normal, occlusion) and an atlas with leaves and grass (2048x2048) are painted on
the CPU at the start.
