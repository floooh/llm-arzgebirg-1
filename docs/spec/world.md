# World

Everything in `src/world/`. Runs once at the start in small steps (`worldgen_step()`), so that the progress is visible.
`worldgen_next()` describes the next step (for instance a single road or village), and `worldgen_result()` a finished
task. `src/hud/impl/loading.c` shows both, and does the same for textures, leaves, trees and houses. `mapdump` prints
the results with the times.

### Speed

There are 4 million pixels in the maps and 7 million in the painted materials, so everything which is done for each
pixel counts. None of this changes the result:

- **Noise for whole rows** (`noise2_row()`): the hashes for the corners of a cell are only calculated once, and all the
  pixels in it use them. The materials do this without a change in their functions: `tnoise()` and `tfbm()` keep the
  rows, as long as the position is the one of the pixel.
- **Short lists**: only the places close to a row, the buildings close to a tile, and the few mines and clearings.
- **No `powf()` for each pixel**: `linear_to_srgb8()` looks it up in a table, with exactly the same result.
- Things which are the same for many pixels are kept: the centers of irregular cells, and the straws in the dung.

## Coordinates

x is east, y is up, z is south, in meters, the origin is the center. The source area is 14x14 km (ETRS89 / UTM 33: E 339
to 353 km, N 5593 to 5607 km), and becomes 10.24x10.24 km. Heights are scaled by 0.9, so slopes are about 23% steeper
than in reality. `coords.h` converts real positions. The player can't leave the map, but the terrain continues
for 20 km (28 km in reality) in each direction, see "Surroundings".

## Elevation (`heightmap.c`)

`tools/elevation.py` downloads the 1 m elevation model, resamples it to 2048x2048 samples (5 m, 6.8 m in reality) and
compresses it into `data/height.bin`: a prediction from coarse to fine samples, and an adaptive range coder. 480 KB, the
error is 0.09 m RMS and 0.19 m at most.

The elevation model (DGM1 of GeoSN) comes from airborne laser scanning (lidar). The flights over this area were on 18,
21 and 24 November 2020 and on 1 April 2021, according to the file `*_akt.csv` in each downloaded tile.

With this resolution, the 20th century would be easy to see, so the tool removes it:

- `restore_markersbach()` replaces the pumped-storage plant in Markersbach with the ground of 1936, see "The plant in
  Markersbach".
- `remove_modern_terrain()` uses the map of today (WebAtlasSN) as a mask. Below roads, railways, industry and spoil
  heaps in industrial areas, the surface is filled in from the sides (`fill()`). Settlements are smoothed, except for
  steep places like the rock of the castle. Streams keep their real channel.
- Everything else has the full detail: slopes, rocks, small valleys, and rows of old mining pits. Heaps and quarries
  which aren't marked as industry are also still there.

The surroundings are in a second file with the same format, `data/outer.bin`: 512x512 samples (100 m) from the
Copernicus DEM GLO-90, 83 KB, the error is 0.95 m RMS and 1.8 m at most. The state's own data ends at the border to
Bohemia.

The program reads the samples with B-spline interpolation. `ground.c` adds small bumps, stream beds, roads, and the
leveled ground below buildings. **`ground_height()` is the only source for the height of the ground**: used for
meshes, plants, buildings and the player.

### The plant in Markersbach

The plant was built from 1970 to 1981. It levelled the summit of the Hundsmarter for the upper basin, and filled the
valley of the Große Mittweida with the lower basin, a dam and the terraces of the power station. The ground below them
comes from the "Messtischblatt" 5443 of 1936 (1:25000), which is available from GeoSN under
[dl-de/by-2-0](https://www.govdata.de/dl-de/by-2-0) (WMS `https://geodienste.sachsen.de/wms_geosn_hist/guest`, layer
`messtischblatt_vor_1945`).

`tools/markersbach.txt` contains what was traced from it: the borders of the two areas, 1050 pieces of contour lines,
the river, and the summit with 847.8 m. The map has a line every 5 m, and auxiliary lines every 2.5 or 1.25 m around the
summit. The pieces were found by their color, and their heights follow from the neighbouring lines, the numbers on the
map, and the survey outside of the areas. On the Hundsmarter, about 75 pieces were labelled one by one. Pieces without a
clear height were left out.

`restore_markersbach()` draws the lines into a grid of 3.4 m and fills in the ground between them with `fill()`. The
difference between the map and the survey at the border of an area is added to the result, and fades out towards the
inside, so there's no step. `remove_modern_terrain()` doesn't change these areas again.

Accuracy: at seven spot heights of the map where nothing was built since, the difference to the survey is 3 m or less.
In `data/height.bin` the summit has 847.6 m, and the river is less than 1.5 m above the heights of the map. Before that,
both places were only filled in from the sides, the summit was 32 m too low, and the valley up to 18 m too high. The map
shows the state of 1936, so older changes in the valley (the road, mill ditches, factories) are still there.

## Streams (`streams.c`)

The terrain is flooded from the border upwards, which gives a flow direction for each sample even in flat areas. Every
second sample along a stream becomes a point (10 m). A stream starts where enough water is collected, its width depends
on the catchment area: 1 to 2 m in the forest, 17 to 19 m for the Schwarzwasser. Three rivers enter from outside of the
map, their missing catchment area is a constant. Next to these places, the border isn't an outlet, otherwise a small
bump in the elevation data would send the river back to the outside. Water levels always fall downstream.

Creeks are too small for the elevation data. They get a point every 3 m and bends (`add_bend()`), large ones in flat
valleys and small ones where the valley is narrow. A river cuts through everything in its way, but the water of a creek
stays 10 to 30 cm below the ground, and small holes on its way are filled (`init_levels()`). The random bumps of the
ground are smaller next to a stream for the same reason.

## Real layout (`layout.c`)

Only data: the places with their streets, churches, mills and number of farms, the plans of the three towns, and the
courses of the roads. Everything is in UTM coordinates in full meters (`utm_t`), `coords_from_utm()` converts them.
Most of it was read from a map from 1790, the sources are in [places.md](places.md). What is made up or guessed is
listed in [history.md](history.md).

## Roads (`paths.c`, `crossings.c`)

A* over the terrain: steep slopes and streams are expensive, existing roads are cheap, so roads join each other.
There's a bridge where a road crosses a stream.

The network must look like people have planned it:

- A bridge costs as much as a detour of 100 to 400 m, depending on the width of the river (`BRIDGE_COST`). It's even
  more expensive close to another bridge, and above the place where two streams meet, because one bridge is enough
  there.
- A new road uses the old one instead of running beside it (`BESIDE_COST`). Only the salt road has parallel tracks.
- `finish_courses()` gives all roads their final course, with a point every 4 m. Paths which continue each other get it
  together (`finish_chain()`), and no bend is narrower than a cart with oxen can follow, 16 m for roads and 8 m for
  streets (`round_bends()`).
- `crossings_straighten()` first looks for a good place for each bridge, close to where the road reaches the water: the
  road has to bend as little as possible, the river is straight there, and no other stream is near. The road is straight
  on the bridge and in front of it, at a right angle to the river (up to 3 degrees off, 11 at creeks, or the road gets
  S-bends). Below a confluence, one bridge replaces two, and a road which crosses the same creek several times crosses
  it once or not at all.
- The deck of a bridge is higher where the road is high on both sides (`add_bridge()`). The road has the same height at
  both ends (`add_ramps()`), and a low dam fills the ground behind them (`GROUND_DAM`).
- Roads climb at most 16 %, small paths 18 % (`limit_grade()`), with cuts and dams of up to 3 m. A few places are
  steeper, because more earth would have to be moved there.
- `paths_set_height()` fixes the height of a road at a place, for instance in a gate.
- Ends close to another road are connected. A street which ends behind a bridge without a reason ends in front of the
  river instead (`cut_dead_end()`), and short ends behind a junction are cut.

- A road with a known course stays within 160 m of it (`CORRIDOR`). The search is still needed, because the points are
  only good to about 30 m, and the terrain is coarser than the real one.
- Roads with `.free` have no known course, only the points are connected.
- Roads can't go through town walls and the wall of the monastery (`paths_block()`), only through the gates.
- On slopes, old roads are worn into the ground as hollow ways (`.hollow`). The salt road also has several tracks side
  by side there (`.tracks`).

## Settlements

| File | Content |
| --- | --- |
| `settlement.c` | order of the steps, villages, mills, iron works, mines, kilns, landmarks, deserted village, farm land |
| `farms.c` | the farms of a village, smithies |
| `towns.c` | towns, the castle of Schwarzenberg, the monastery |
| `church.c` | churches and their graveyards |
| `hammer.c` | Hammer Erla: iron works, weir, ditch, and the farm of the owner |
| `builder.c` | list of all buildings, search for free places, walls, fences, orchards, planted trees |

What a building or a rock looks like isn't a part of `world`, only its type, size and position. The shapes are in
`src/procgen/`:

| File | Content |
| --- | --- |
| `building.c` | the shapes which mesh and collision have in common, solid parts of each building |
| `house.c` | plan of a single house: rooms, walls, shape of the roof |
| `*_mesh.c` | the meshes, see "Buildings" in [rendering.md](rendering.md) |
| `rock.c` | large rocks: solid shape and mesh |
| `stone.c` | small stones and low outcrops |
| `prop.c` | sheaves, haycocks, heaps and banks of stones, stacks of wood |
| `tree.c` | trees and stumps |

- **Village** (Waldhufendorf): farms in a row at both sides of the real street, about as many as in old documents.
  Behind each farm is a strip of land up to the forest: yard, garden, fields, pasture. The strips are parallel, with the
  same gentle curve for the whole side of the street, and they end with the last farm (`settlement_init_farmland()`).
  Hedges and banks of stones are between them, and a fence of pales between the gardens and the fields, with gaps for
  the ways. Churches are only where one existed in the 15th century: a small hall with a turret on the roof. Markersbach
  has a round wall with a gate house, and an overhanging storey of logs on the church. Wildenau only has farms and
  strips on one side of the street (`.sides`).
- **Banks of stones** ("Steinrücken", `farmland_bank()`): farmers threw the stones from their fields onto the border
  to the neighbour. 70 % of the borders between two farms have a bank. It starts behind the gardens, ends in the
  pasture and has gaps. The ground below it is up to 0.9 m higher (`add_field_lines()`, `GROUND_RIDGE`), the stones are
  props, and a strip of 3 m on each side is never plowed. Hedges grow on it like on the other borders.
- **Farm** (`farms.c`): nothing is at a right angle. The house looks at the yard or at the street, the barn is behind it
  or on the other side of the yard. Then a granary, sheds, an oven in the garden, a dung heap next to the stable, a
  well, a cart, a small garden with vegetables, and at least one apple tree. Around it is a fence of wattle or pales, or
  a low wall of field stones without mortar, with a gate for the way to the yard. The front has the same distance to the
  street everywhere (`front_pos()`), the other sides are straight. `builder_enclosure()` leaves out the parts where
  something else is. Farms in low places can have an orchard. A quarter of the farms are small, and one in each village
  is large: the farm of the judge. On steep slopes, the houses are parallel to the street.
- **Graveyard** (`church.c`): around each church, with a wall or a fence. The graves are in irregular rows, old ones are
  only visible in the grass. Parish churches have a large cross, and a small house for the bones.
- **Land in a town** (`towns_area()`): bare earth only around the houses, then gardens, then a green. Inside of a town
  wall, everything is garden or yard. The fields start behind it.
- **Town with a wall**: closed rows of houses along the real streets, two of three with the gable to the street, a
  market with a town hall and stalls, church, small sheds behind the houses, and gardens and fruit trees along the wall
  (`add_wall_gardens()`). Schwarzenberg has a wall on the edge of the rock with an upper and a lower gate, and a ditch
  with a bank in the west.
- **Small town** (`add_plots()`, Elterlein and Grünhain): the burghers are farmers. Each one has a plot with a simple
  house of logs and boards, a yard, a stable or barn, a vegetable garden, fruit trees and a fence. Widths, gaps, angles
  and the distance to the street are all different. A few stalls and carts are on the market.
- **Castle of Schwarzenberg**: round keep of 17.5 m, hall in the east and low half-timbered buildings around the court.
  A drawbridge over a ditch leads to the outer bailey, which has a gate to the town, and one to the river. The rock
  below the gate to the river is too steep for a road, so its path goes down along the foot of the town wall.
- **Monastery**: a long wall with the entrance in the west. The outer court has a long hall at the western wall, a wash
  house, barns, the granary and the brewery, with vegetables and hops in the north. Behind a second wall with a gate
  tower are the church, the cloister with its fountain house, the house of the abbot, the infirmary with the herb
  garden, and an orchard. The church and the cloister follow the excavations, see "Grünhain monastery" in
  [places.md](places.md). They have their own frame (`convent_frame()`), because they are turned by a few degrees
  against the rest. The ground below them is level, otherwise the doors between the buildings wouldn't fit. A path leads
  through a passage in the west range (`STYLE_PASSAGE`) into the cloister. `towns_monastery_area()` decides where the
  ground is worn, green or hoed. Hops are placed like trees (`builder_hops()`), each plant with its pole.
- **Farm of the castle** ("Altes Vorwerk"): one large farm with a few large and irregular fields, mostly oats
  (`castle_fields()`).
- **Deserted village** (Crandorf): walls of the houses, only stable and kitchen were made of stone
  (`ruin_walls()`), foundations of the barns, wells and old fruit trees. The land still has the waves of the
  narrow beds, and all borders have a bank of stones (`add_field_lines()`). Pasture near the houses, young trees further
  away.
- **Hammer Erla** (`hammer.c`): a weir of logs leads water into a ditch, which drives the wheels and flows back into the
  river. The ground is black from coal and slag. The owner has a large farm with an orchard, the workers have cottages.
- **Mills** (`place_mill()`): the wall stands half a meter behind the real shore, which isn't a straight line, so that
  the wheel is always in the water. Without space at this place, the mill moves along the stream or to the other bank.
- **Other iron works, smelter**: a mill with a hammer, a shed for the coal, heaps.
- **Charcoal kilns**: near the hammers and in the forest close to a path, on a black circle, with the hut of the
  charcoal burners. Most are burning, some are only half finished.
- **Small mine**: no large buildings, but a row of open pits and heaps of bare stones, with a hut over some of the
  shafts.
- **Large mine** (Roter Berg, `init_mining_field()`): a vein on top of the hill with open cuts into the rock, and
  around it trenches with banks, heaps, huts, ore, and houses of the miners. Most of it is old and has grass and trees
  on it, only a small part is bare. `settlement_mining()` is the distance to the vein, it also decides about the forest.
- **Tin field** (Breitenbrunn, `init_vein_field()`): a list of veins in `layout.c` (`vein_t`), traced from the LIDAR
  relief. A long and narrow one is a row of pits, a short and wide one a group. Each pit has a ring of stones around it,
  and they are as close together as possible. Veins which are still worked have a few huts over shafts, and bare grey
  stones everywhere. All others are old: grass and young trees grow on them, and `settlement_mining()` never returns
  less than `OLD_MINING` there.
- **Landmarks**: a table in `layout.c`, each one has a type: a tree, a ruin, a column, the gallows, a stone in the
  river, or nothing visible. Those without an exact place are moved to the next water, path or free place.
- **Mountain**: only a name for the HUD, some have a clearing with a view.

The parts of the castle, the monastery and the markets have fixed positions, nothing checks if they overlap. Trees which
would grow into a building are removed at the end (`builder_finish()`), because some buildings are added after them.

Ditches, banks, pits and heaps are changes of the ground (`GROUND_DIG` and `GROUND_SPOIL` in `ground.h`).

A building is only placed if its area is free, dry and flat enough. The result is a list of `placed_building_t`:
the description of the building (`building_t`), its position and its rotation. Meshes and collisions are created from
this list.

**Collisions** (`src/collision/`): one place for everything solid, used by the player and the camera. It combines the
buildings and bridges from this list, the rocks (`crags_push()`) and the trees near the camera (`vegetation.h`).
The player is moved out of the trees only once, and then up to four times out of walls and rocks, so a wall can push
into a tree.
The solid parts of a building are boxes from `building_boxes()`, only this function knows which types are open.

**Houses** (`house.c`): `house_plan()` turns a `building_t` into rooms side by side, from the parlour to the
stable, each with its own type of wall (logs, boards, clay, stone, half-timbered), and a roof (thatch or shingles, gable
or hip at each end, height, smoke holes, a lower part along the back). It only depends on the type, style, size and
seed. There are plans for farmhouses (small, normal, rich), barns, sheds, granaries, smithies, town houses, mills and
hammers. The rules are from "Houses" in [places.md](places.md). The mesh and the collision both use the plan.

## Land use (`landcover.c`)

Decides for each point: forest, meadow, one of the field types, garden, yard. The land of a farm is 46 m wide. In
each block of about 100 m, it's divided into 2 to 4 long and narrow fields (`split_block()`). All farms of a village
grow about the same in one block (three-field rotation), but some fields are already harvested. Steep slopes stay
forest, wet ground becomes a meadow.

At mines and kilns there's bare ground (`LAND_SPOIL`) with weeds and young birches around it (`LAND_CLEARED`).

Around the settlements, `wood_use()` clears the forest: each town, village, monastery, iron works and mine adds a value
which gets smaller with the distance. Where the sum plus some noise is above `CLEARED_MIN`, there's pasture with stumps,
and in some parts a thicket of young trees. The outer fields of the deserted village are such a thicket, too. See
[history.md](history.md) for the numbers.

The results are stored in maps with 2048x2048 pixels (5 m), which are used by the terrain shader and for placing plants.

`scatter.c` then makes a list of small things: rows of sheaves on harvested fields, rows of dung on fallow and plowed
land, haycocks at random places in some meadows (`scatter_hay()`, more in one part of a meadow than in another), the
banks of stones on the border between two farms (`scatter_bank()`), single heaps on borders without a bank, and rubble
at the mines.

## Rocks (`crags.c`)

Slopes with more than about 40 degrees are covered with rock: walls next to each other, like steps. They are part of the
slope, and only a little higher than the ground behind them. Around the castle of Schwarzenberg (`bare[]`), less steep
slopes are rock too. 22 rocks which have a name today are at their real place,
see [places.md](places.md).

A rock (`rock_gneiss_t` in `procgen/rock.h`) is made of 5 blocks around the same center, and each block is the space
between 10 planes: layers, joints, and cut off corners. This is simple enough for collisions (`crags_push()`,
`crags_top()`), and to keep trees and plants out (`crags_distance()`). The layers have the same direction everywhere.
Roads, streams and houses are placed first, there are no rocks at these places.

In stony parts of the forest, flat slabs of the bedrock stick out of the ground. They are up to 8 m wide and at most
about 1 m high, with a few loose blocks around them (`add_slabs()`). They are gneiss like the walls, but all of them
face the direction in which the layers are tilted, not the slope. `stoniness()` decides where they are: some stretches
of the forest have many and others none, and they are more frequent on knolls and slopes, where the soil is thin. There
are about 2800 groups. Fields and meadows have none, because stony land wasn't worth clearing.

The **Scheibenberg** isn't gneiss but basalt (`basalt_area()`), with a cliff of vertical columns, the "Orgelpfeifen".
They are the cells of a Voronoi diagram: cracks start halfway between the points which became solid first, so most
columns have 5 to 7 sides and there are no gaps between them. The cliff follows the steepest part of the slope in the
elevation data (`init_front()`), and its top is the height of the meadow behind it. In front of it are stumps, and
broken columns lie on the slope. A column (`rock_basalt_t`) is a single block with up to 10 planes, so collisions are
the same as for the other rocks.

## Surroundings

An area of 51x51 km around the map, from Zwickau in the north to the valley of the Eger in the south. Only the heights
are real. There are no streams, roads or houses, and the ground has no small bumps.

- **Height**: the Copernicus DEM contains the tops of the trees and is about 7 m higher than the map. `fit_outer()`
  measures the difference along the border and removes it, it fades out over 2.5 km. The rest of the difference fades
  out over 350 m, so there's no step at the border.
- **Land use** (`compute_outer()`): made up from altitude, slope and noise. The mountains and steep slopes are forest,
  the lower land has blocks of fields, with another direction for each "village". 1024x1024 pixels (50 m).
- **Transition**: the first 20 to 120 m outside of the map are a mirrored copy of the land use inside, so that forests
  and fields don't end at a straight line (`MIRROR_START`, `MIRROR_END`). `landcover_info()` also works
  outside, plants grow there as usual.
