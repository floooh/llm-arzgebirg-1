# Optimizations

How much vertex and index data a frame needs, and how it got there. When something changes, add a row.

The numbers are what the indexed draw calls read, in MB per frame, without the caches of the GPU. Impostors (1.2 MB),
textures and render targets aren't in there. Raschau is a village, Schwarzenberg a town, both seen from the start
position at 15:00 in 1280x720.

| 29 December 2026 | Raschau | Schwarzenberg |
| --- | --- | --- |
| before | 79.7 | 124.3 |
| building cells of 40 m, not 107 m | 65.7 | 118.4 |
| a cabbage has 67 vertices, not 489, and the other vegetables are simpler too | 61.0 | 98.5 |
| pales, loose stones and vegetables are instanced | 50.3 | 91.7 |
| logs, firewood and brushwood are instanced | 49.4 | 83.6 |
| all simple building meshes in one buffer, saves 300 draw calls | 49.4 | 83.7 |
| rocks share their vertices, boulders have half of the triangles | | 66.7 |
| stacks of wood are a few boxes in the distance | 48.9 | 65.5 |
| sheaves, haycocks and heaps of stones are instanced | 41.7 | 63.5 |
| only the visible part of the water is drawn | 38.3 | 61.5 |
| no windows, doors and beams in the far shadow maps | 37.5 | 55.3 |
| graves and haystacks are instanced | 36.7 | 54.8 |

At 60 frames per second that's 2.1 instead of 4.7 GB/s in Raschau, and 3.2 instead of 7.3 GB/s in Schwarzenberg. The
number of draw calls is the same as before, about 560 and 670: the small building cells need more of them, the shared
buffer less.

Where it was saved, before and after:

| | Raschau | Schwarzenberg |
| --- | --- | --- |
| buildings | 46.6 / 11.5 | 75.4 / 26.1 |
| things in the fields and other details | 11.8 / 7.7 | 6.3 / 5.3 |
| rocks | 0.5 / 0.2 | 25.4 / 8.3 |
| water | 4.9 / 1.5 | 4.4 / 2.4 |
| terrain | 8.3 | 8.7 |
| trees and small plants | 7.6 / 7.4 | 4.1 |
| shadow maps, part of the above | 35.8 / 9.0 | 65.3 / 18.8 |
| million triangles | 2.5 / 1.7 | 3.0 / 2.1 |

The glow is also gone since that day (11 render passes), and the sharpening (4 more texture reads per pixel). Nobody
could see them.

## Triangles per frame

In the compute version at 1600x900, with all shadow maps except the third one, in thousands. The numbers also contain
the triangles which only fill up a batch.

| 31 December 2026 | Raschau | Schwarzenberg | Ochsenkopf | creek in the forest |
| --- | --- | --- | --- | --- |
| before | 1705 | 1877 | 1148 | |
| small things have a range which depends on their size, and their own test against the view | 1417 | 1769 | 1148 | 1659 |
| trees of less than 20 m become impostors earlier | 1400 | 1753 | 1073 | 1562 |
| nothing is drawn into the shadow maps when its shadow can't be in the picture | 1324 | 1715 | 1048 | 1482 |
| the transition from tree meshes to impostors is 8 m wide, not 18 m | 1318 | 1714 | 1018 | 1436 |
| shadow maps: a limit for the distance, a test for each building, and nothing which is flat on a wall | 1294 | 1523 | 999 | 1427 |
| simple meshes of buildings and rocks in the second shadow map | 1284 | 1449 | 999 | 1427 |

Buildings, props and small things together went from 590 to 302 in Raschau, and from 768 to 659 in Schwarzenberg. In
the forest nothing changes. The GPU cycles are about 2 % lower in Raschau, which is within the noise.

The view from the Ochsenkopf is 30 m above the ground to the north (`yaw=10 fly=30`), the creek is the slow place in
`AGENTS.md`. The smaller range of the trees also saves 2 to 3 % of the GPU cycles in both places, again within the
noise.

The test for the shadows doesn't change a single pixel: nine views with a stopped clock were identical with and without
it. In Raschau, 957 instead of 1762 things and groups of things pass the test. It saves 1 to 2 % of the GPU cycles,
which is also within the noise.

The first two shadow maps had 383k triangles in Schwarzenberg. The limit and the test for each building brought them down
to 192k, the simple meshes to 117k. In the evening, when the shadows are long, the simple meshes save more: 232k instead
of 316k. The number of GPU cycles is the same. With the simple meshes, the edges of a few shadows move slightly, and a
narrow strip under the eaves can be brighter when the sun is low.

### Small plants

Most triangles of the plants were invisible: they belonged to plants which had already disappeared in the distance, or
to the third plane, which grain and short grass didn't use. Now all plants have two planes, and a tile only draws the
plants which can still be visible. In thousands, at 1512x900:

| 1 January 2027 | start | forest | creek in the forest | Raschau | Schwarzenberg | grain fields |
| --- | --- | --- | --- | --- | --- | --- |
| plants before | 567 | 55 | 198 | 283 | 189 | 327 |
| plants after | 291 | 25 | 113 | 129 | 103 | 183 |
| whole frame before | 1323 | 1098 | 1427 | 1284 | 1449 | 904 |
| whole frame after | 1047 | 1067 | 1342 | 1131 | 1363 | 759 |

The start is the default one in Bermsgrün, the forest is at `x=4065 z=4216 yaw=32 pitch=3`, and the grain fields are the
first ones in `AGENTS.md`. The number of GPU cycles changes by +1 to -4 %, which is within the noise. Sorting the plants
doesn't change the picture, only the missing third plane does.

### Buildings behind hills

Squares with buildings which are hidden by a hill aren't drawn. In thousands, for the whole frame at 1512x900:

| 1 January 2027 | start | creek in the forest | Raschau | Schwarzenberg | Ochsenkopf |
| --- | --- | --- | --- | --- | --- |
| before | 1047 | 1342 | 1130 | 1363 | 997 |
| after | 1037 | 1283 | 1058 | 1279 | 993 |

In 96 views at 24 places it saves up to 118k, the median is 17k. The GPU cycles are up to 1 % lower, which is
within the noise. What is left in Schwarzenberg are detailed houses nearby: only 28k of their 150k triangles belong to
buildings with a visible pixel, the others are hidden or outside of the picture.

### Buildings outside of the picture

Squares of 40 m are as large as several houses, so each detailed house nearby has its own test against the view. In
thousands, for the whole frame:

| 1 January 2027 | Raschau | Schwarzenberg | Schwarzenberg, `yaw=275` | Elterlein, `yaw=298` |
| --- | --- | --- | --- | --- |
| before | 1058 | 1279 | 835 | 846 |
| after | 1056 | 1243 | 814 | 817 |

The picture is the same in 96 views, and the GPU cycles are the same within the noise. The version for WebGL2 needs 1 to
8 more draw calls.

### Water, distant trees and details behind hills

The test against the hills is also used for parts of streams, tiles with distant trees, and small details. In thousands,
for the whole frame:

| 1 January 2027 | start | forest | creek in the forest | Raschau | Schwarzenberg | Ochsenkopf |
| --- | --- | --- | --- | --- | --- | --- |
| before | 1037 | 1057 | 1282 | 1055 | 1241 | 993 |
| after | 1001 | 994 | 1194 | 993 | 1167 | 988 |
| water | -22 | -11 | -44 | -30 | -45 | -4 |
| distant trees | -13 | -52 | -44 | -32 | -19 | -2 |
| details | -1 | 0 | 0 | 0 | -11 | 0 |

In 96 views at 24 places it saves up to 171k, the median is 55k. The GPU cycles are 0.5 to 3.5 % lower, which is mostly
within the noise. The test of each detail costs up to 20 µs on the CPU.

For rocks it would save at most 6k triangles, and nothing at all for close trees, small plants and props.

### Smaller chunks

The chunks of the terrain have 32x32 instead of 48x48 quads, and are split 1.5 times further away, so the distance
between the vertices is the same as before. In thousands, for the whole frame:

| 1 January 2027 | start | forest | creek in the forest | Raschau | Schwarzenberg | Ochsenkopf | grain |
| --- | --- | --- | --- | --- | --- | --- | --- |
| before | 1002 | 994 | 1194 | 993 | 1167 | 988 | 749 |
| after | 888 | 817 | 1108 | 835 | 962 | 882 | 676 |
| only the terrain, before | 449 | 444 | 474 | 589 | 569 | 479 | 364 |
| only the terrain, after | 341 | 293 | 392 | 438 | 385 | 389 | 293 |
| chunks in the picture, before | 90 | 89 | 95 | 118 | 114 | 96 | 73 |
| chunks in the picture, after | 148 | 127 | 170 | 190 | 167 | 169 | 127 |

Not more than 0.3 % of the pixels have a visible difference (more than 10 of 255). The GPU cycles are 0 to 7 % lower,
which is mostly within the noise. `terrain_update()` takes 40 to 85 µs longer, and the WebGL2 version needs 38 to 75
more draw calls.

Each frame creates up to 6 chunks, not 3. They have less than half of the vertices, so this takes about the same time,
but the ground is complete earlier: while running for 30 s, chunks are missing in 11 frames in Raschau (before: 100) and
in 39 in Schwarzenberg (before: 154).

Later on the same day, roads and streams got their details further away, see "Roads and streams" in `rendering.md`. With
high quality, this costs most of these savings where there are many of them: 1043k triangles in Raschau and 1144k in
Schwarzenberg, which is about the same as with 48x48 quads. The GPU cycles are 10 % higher in Raschau, and the same
within the noise in Schwarzenberg. Nothing changes with low quality, or where there is no road or stream nearby.

With the old distances, 32x32 quads would save more than half of the triangles of the terrain, but the ruts of the roads
become visibly flatter.

## Low quality on a small screen

The WebGL2 version with `quality=0` at 844x390, the size of a phone, drawn with Metal. In million GPU cycles:

| 1 January 2027 | start | forest | creek in the forest | Raschau |
| --- | --- | --- | --- | --- |
| before | 3.2 | 5.6 | 5.5 | 2.8 |
| after | 2.4 | 2.8 | 3.0 | 2.7 |
| thousand triangles, before | 779 | 837 | 1086 | 769 |
| thousand triangles, after | 648 | 577 | 848 | 654 |

Most of this comes from the smaller shadow maps and the simple shader for the ground. In the forest, 45 % of the time
went into the shadow maps, because the impostors in them write their own depth. Open land is different: there are more
triangles than pixels, so the vertices are the largest part. Smaller textures don't save time, but memory: all textures
which are created while loading now have 212 instead of 500 MB. No phone was measured yet.

After that, the split distances of the terrain went from 65 to 50 % of the normal ones. This saves another 6 to 10 % of
the triangles (Raschau 654k to 615k, start 648k to 594k) and 3 to 10 % of the GPU cycles, and changes 0.2 to 0.3 % of
the pixels. Smaller distances don't help much more, because roads and streams have their own ones, and the larger chunks
in the distance are always needed: 40 % only saves another 1 to 6 % of the triangles. Chunks with 40 m and a road or a
stream keep a distance of 66 m. Otherwise they would be split only after the details of the road have already started to
grow, and the road would jump.

Medium quality also has the smaller shadow maps. With everything else from high quality at 1512x900, they save 24 % of
the GPU cycles in the forest (9.9 to 7.6 million), 12 % at the creek and about 3 % in Raschau. The edges of the
shadows are softer, and the thinnest shadows are lost, for instance the spokes of a wheel. That's why high quality
keeps the large ones.

## Draw calls in the compute version

Per frame, while walking in Schwarzenberg. The WebGL2 version stays at 887.

| 29 December 2026 | draw calls | bindings |
| --- | --- | --- |
| before | 887 | 775 |
| terrain is one draw call | 667 | 555 |
| distant trees and small plants too, one per pass | 417 | 304 |
| water is two draw calls | 394 | 304 |
| buildings, rocks, details and close trees too, one per kind and pass | 35 | 32 |

The third shadow map and the ground map aren't in the table, they are only drawn from time to time. With both, a frame
had 782 more draw calls, now 4.

## Data written per frame in the compute version

Most of this data are the lists of what is visible, and the instances of small details. The numbers are in KB per frame,
at the start position of each place. Bermsgrün and Raschau weren't measured before the first change.

| 30 December 2026 | Schwarzenberg | Bermsgrün | Raschau |
| --- | --- | --- | --- |
| before | 569 | | |
| batches of 128 triangles for meshes and 16 for details, not 32 for everything | 328 | 582 | 522 |
| fences consist of sections, not of single pales | | 255 | 283 |

In Bermsgrün, 7600 pales were drawn per frame, counted over all passes. Now there are about 950 sections. Schwarzenberg
hardly has any fences of pales.

## Pixels

A laptop with an Intel GPU is limited by the number of pixels: with `scale=0.5` it's much faster. How often a pixel of
the screen is drawn on average, from the number of samples which pass the depth test, at 1280x720 and 15:00:

| terrain is drawn | forest | start | Schwarzenberg | Raschau | Bermsgrün |
| --- | --- | --- | --- | --- | --- |
| before trees and plants | 2.32 | 1.53 | 1.37 | 1.43 | 1.46 |
| after them | 1.87 | 1.26 | 1.24 | 1.39 | 1.41 |
| only the terrain, before | 0.57 | 0.54 | 0.53 | 0.47 | 0.51 |
| only the terrain, after | 0.09 | 0.18 | 0.38 | 0.38 | 0.32 |

Transparent pixels of leaves aren't counted. On a Mac with an Apple GPU the order makes no difference.

## Frame times

Not known. The only computer for tests is a laptop which changes the clock of its GPU all the time, old and new version
both take about 6 ms.

## Not done

- Vertices with 20 bytes: 28 are fine.
- 16 bit indices for the meshes: saves 5 to 8 %, but WebGL2 has no base vertex, so a shared buffer needs 32 bit.
- Simple meshes for gardens, carts, stalls and wood piles: they use the detailed one in the second shadow map, about 25k
  triangles in Schwarzenberg.
- One buffer for all impostors in the WebGL2 version: useless without a base instance.

## Ideas

- The terrain and the small plants are now the largest part in Raschau, 14 of 37 MB.
- Textures are 290 MB in memory, without compression.
- Compute version: meshes are drawn without an index buffer, so vertices are transformed more than once. A compute
  shader could create an index buffer with only the visible triangles.
