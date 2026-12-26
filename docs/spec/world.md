# World

Everything in `src/world/`. Runs once at the start in small steps (`worldgen_step()`), so that the progress is visible.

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

## Roads (`paths.c`)

A* over the terrain: steep slopes and streams are expensive, existing roads are cheap, so roads join each other.
There's a bridge where a road crosses a stream.

## Settlements (`settlement.c`)

The table of places has real names and positions, the streets of the villages follow the real ones (`e_bend` and
`n_bend` are an optional point in the middle). They were read from the topographic map of GeoSN: WMS
`wms_geosn_dtk-pg-color` on geodienste.sachsen.de, layer `sn_dtk_pg_color`, EPSG:25833.

- **Village** (Waldhufendorf): farms in a row at both sides of a street along the stream. Behind each farm is a strip of
  land up to the forest: yard, garden, fields, pasture. Hedges are between the strips. A farm has a house, a barn, often
  a shed, a well, woodpiles, and fruit trees. Larger villages have a church and a mill. On steep
  slopes, the houses are parallel to the street.
- **Town**: market place, closed rows of houses with the gables to the street, church, and a wall with towers and
  gates. Schwarzenberg also has the castle on the rock at the end of the ridge.
- **Monastery**: church, cloister and farm buildings behind a wall.
- **Hammer mill, mine, charcoal kilns**.
- **Mountain**: only a name for the HUD, some have a clearing with a view.

A building is only placed if its area is free, dry and flat enough. The result is a list of `building_t`. Meshes and
collisions are created from this list.

## Land use (`landcover.c`)

Decides for each point: forest, meadow, one of the field types, garden, yard. Fields follow the three-field rotation, so
neighbouring strips often have the same crop. Steep slopes stay forest, wet ground becomes a meadow.

Around the settlements, `wood_use()` clears the forest: each town, village, monastery, iron works and mine adds a value
which gets smaller with the distance. Where the sum plus some noise is above `CLEARED_MIN`, there's pasture with single
trees and stumps, and in some parts a thicket of young trees. See [history.md](history.md) for the numbers.

The results are stored in maps with 2048x2048 pixels (5 m), which are used by the terrain shader and for placing plants.
