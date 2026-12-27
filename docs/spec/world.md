# World

Everything in `src/world/`. Runs once at the start in small steps (`worldgen_step()`), so that the progress is visible.
`worldgen_next()` describes the next step (for instance a single road or village), and `worldgen_result()` a finished
task. `src/app/loading.c` shows both, and does the same for textures, leaves, trees and houses. `mapdump` prints the
results with the times.

## Coordinates

x is east, y is up, z is south, in meters, the origin is the center. The source area is 14x14 km (ETRS89 / UTM 33: E 339
to 353 km, N 5593 to 5607 km), and becomes 10.24x10.24 km. Heights are scaled by 0.9, so slopes are about 23% steeper
than in reality. `world_from_utm()` converts real positions. Outside of the map, the terrain is mirrored, so that
there's no visible border. The player can't leave the map.

## Elevation (`heightmap.c`)

`tools/elevation.py` downloads the 1 m elevation model, resamples it to 1024x1024 samples (10 m) and compresses it into
`data/height.bin`: a prediction from coarse to fine samples, and an adaptive range coder. 150 KB, the error is 0.18 m
RMS and 0.44 m at most. The basins and the dam of the pumped storage plant in Markersbach are removed, they are from the
20th century.

The program reads the samples with B-spline interpolation. `ground.c` adds small bumps, stream beds, roads, and the
leveled ground below buildings. **`ground_height()` is the only source for the height of the ground**: used for meshes,
plants, buildings and the player.

## Streams (`streams.c`)

The terrain is flooded from the border upwards, which gives a flow direction for each sample even in flat areas. A
stream starts where enough water is collected, its width depends on the catchment area. Three rivers enter from outside
of the map, their missing catchment area is a constant. Water levels always fall downstream.

## Real layout (`layout.c`)

Only data: the places with their streets, churches, mills and number of farms, the plans of the three towns, and the
courses of the roads. Everything is in UTM coordinates in full meters (`utm_t`), `world_from_utm_m()` converts them.
Most of it was read from a map from 1790, the sources are in [places.md](places.md). What is made up or guessed is
listed in [history.md](history.md).

## Roads (`paths.c`)

A* over the terrain: steep slopes and streams are expensive, existing roads are cheap, so roads join each other.
There's a bridge where a road crosses a stream.

- A road with a known course stays within 160 m of it (`CORRIDOR`). The search is still needed, because the points are
  only good to about 30 m, and the terrain is coarser than the real one.
- Roads with `.free` have no known course, only the points are connected.
- Roads can't go through town walls and the wall of the monastery (`paths_block()`), only through the gates.
- On slopes, old roads are worn into the ground as hollow ways (`.hollow`). The salt road also has several tracks side
  by side there (`.tracks`).

## Settlements

| File | Content |
| --- | --- |
| `settlement.c` | order of the steps, villages, farms, mills, iron works, mines, kilns, farm land |
| `towns.c` | towns, the castle of Schwarzenberg, the monastery |
| `builder.c` | list of all buildings, search for free places, walls, churches, fences, planted trees |

- **Village** (Waldhufendorf): farms in a row at both sides of the real street, about as many as in old documents.
  Behind each farm is a strip of land up to the forest: yard, garden, fields, pasture. Hedges are between the strips. A
  farm has a house, a barn, often a shed, a well, woodpiles, and fruit trees. On steep slopes, the houses are parallel
  to the street. Churches are only where one existed in the 15th century: a small hall with a turret on the roof, some
  have a round wall with a gate house.
- **Town**: closed rows of houses along the real streets, with the gables to the street, a market with a town hall and
  stalls, church, small sheds behind the houses. Schwarzenberg has a wall on the edge of the rock with an upper and a
  lower gate, and a ditch with a bank in the west. Grünhain and Elterlein only have gardens with fences.
- **Castle of Schwarzenberg**: round keep of 17.5 m, hall in the east and low half-timbered buildings around the court.
  A drawbridge over a ditch leads to the outer bailey, which has a gate to the town, and one to the river.
- **Monastery**: a long wall with the entrance in the west, a large granary and farm buildings, a second wall with a gate
  tower, and behind it the church with the cloister in the east.
- **Farm of the castle** ("Altes Vorwerk"): one large farm with its own fields.
- **Deserted village** (Crandorf): no houses, the old strips are overgrown with young trees.
- **Iron works, smelter, charcoal kilns**.
- **Mine**: no large buildings, but a row of open pits and heaps of bare stones, with a hut over some of the shafts.
- **Mountain**: only a name for the HUD, some have a clearing with a view.

Ditches, banks, pits and heaps are changes of the ground (`GROUND_DIG` and `GROUND_SPOIL` in `ground.h`).

A building is only placed if its area is free, dry and flat enough. The result is a list of `building_t`. Meshes and
collisions are created from this list.

## Land use (`landcover.c`)

Decides for each point: forest, meadow, one of the field types, garden, yard. Fields follow the three-field rotation, so
neighbouring strips often have the same crop. Steep slopes stay forest, wet ground becomes a meadow.

Around the settlements, `wood_use()` clears the forest: each town, village, monastery, iron works and mine adds a value
which gets smaller with the distance. Where the sum plus some noise is above `CLEARED_MIN`, there's pasture with stumps,
and in some parts a thicket of young trees. The old fields of the deserted village are such a thicket, too. See
[history.md](history.md) for the numbers.

The results are stored in maps with 2048x2048 pixels (5 m), which are used by the terrain shader and for placing plants.
