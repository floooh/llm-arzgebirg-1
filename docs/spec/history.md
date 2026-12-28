# What is real, and what is made up

## Real

- The terrain, except for the removed reservoirs. Smaller modern changes (quarries, embankments, heaps) are still there.
- Names and positions of towns and villages, their streets, and the number of farms, see [places.md](places.md). Only
  places which existed in the 15th century are included, Crandorf was deserted. Most villages are "Waldhufendörfer",
  founded in the 12th and 13th century by settlers who cleared the forest: farms in a row, each with a strip of land
  behind it.
- The rocks with a name, for instance Ottenstein and Totenstein, are at their real places. Their shape is made up.
- The Scheibenberg is the rest of a lava flow, with columns of basalt. How much of them was visible in the 15th century
  isn't known: the high cliff of today is the result of a quarry, mostly after 1914. In the game, the cliff is as high
  as in the elevation data of today, because it's a landmark.
- The roads: most of them follow a map from 1790, the salt road from Halle to Prague is the widest one.
- Position of the churches, and that most of them were small and had no tower.
- Schwarzenberg: castle and town on a rock, with the Schwarzwasser river on three sides. The town plan, the walls, the
  church at the lower market, and the size of the castle with its outer bailey.
- Grünhain: a Cistercian monastery with a wall, founded in the 13th century, closed after the Reformation.
- Iron works with water wheels, mines as rows of open pits, and charcoal burners in the forest. The smelter at the
  Glasberg was excavated.
- The forest: mixed beech, fir and spruce. Today's spruce plantations are from the 19th century.

## Forest cover

No map of the forest around 1450 was found. The closest is a small overview map of Saxony (figure 12 in Kaiser et al.
2023, after Hempel 2009). One pixel is about 0.2 km, and its borders are generalized, so it's only good for rough
percentages. Forest in the area of the game (14x14 km in reality):

| | north half | south half | all |
| --- | --- | --- | --- |
| 12th to 14th century | 45 % | 90 % | 69 % |
| 17th to 18th century | 3 % | 13 % | 8 % |
| today | 29 % | 82 % | 58 % |
| game | 53 % | 79 % | 66 % |

- The 15th century is between the first two rows, but closer to the first one: the large mining boom started after 1470,
  and the crisis of the late Middle Ages let some forest grow back.
- Beech and fir became rare from the late 12th century on, spruce, pine and birch took their place.
- The worst time was in the 17th and 18th century, even the Fichtelberg had no forest then.
- Pollen show the same: the forest shrank strongly from the late 12th to the 15th century, with more spruce, birch and
  aspen, and less fir and beech (Kaiser et al. 2021).
- Around Schwarzenberg (Fröbe, p. 222 to 225, from documents of the 16th century): closed forest in the high south,
  large gaps near the villages and along the rivers, because of cattle, charcoal, resin and timber.

Better sources, not used yet: the survey of Saxony by Öder and Zimmermann (1586 to 1633), a map of "some forests around
Schwarzenberg" by Matthias Öder (1582, scale 1:6666), and the "Meilenblätter" (1789 to 1791, 1:12000), which were only
used for [places.md](places.md).

## Trees

Cappenberg, Schubert and Hemker (2020) describe wood from the eastern Ore Mountains:

- Almost 3400 timbers from the mines of Dippoldiswalde and Niederpöbel (12th and 13th century): mostly fir (2103),
  spruce (444) and beech (333), and a few of maple, pine, oak and elm.
- Charcoal from kilns in Niederpöbel at 500 m, the percentages are calculated from their table for 1388 to 1483:

| | fir | spruce, larch | beech | birch | willow, poplar |
| --- | --- | --- | --- | --- | --- |
| charcoal | 32 % | 31 % | 15 % | 15 % | 7 % |
| game | 16 % | 17 % | 24 % | 6 % | 7 % |

- In the game, most of the rest are dead trees, pine, sycamore maple and hazel. The charcoal comes from only a few
  kilns, and people chose the wood, so the numbers are only good for the order of the species.
- Birch, aspen, goat willow, pine, rowan and hazel are the first ones on land where the forest was cut, and they grow
  at the edge of the forest. Alder and crack willow (only in the valleys) grow along the streams, oak
  only in the lower parts. Linden and apple trees were planted in the villages.
- Missing: elm, ash and yew.

In the forests around Schwarzenberg in the middle of the 16th century (Fröbe, p. 222 to 225):

- Most of them were mixed: fir and spruce in about the same number, and beech, with maple and aspen.
- Only conifers in many forests between Breitenbrunn, Bermsgrün and Aue, mostly west of the Schwarzwasser. Fröbe
  thinks that charcoal burning and cattle destroyed the beeches there.
- Birch and hazel in thin forests near the villages, for instance at the Roter Berg. Alder along the rivers.
- Pine was rare and mostly at the Mulde, outside of the game. Oak is mentioned only once.

Fir is rare in Saxony today, but it was common in the mountains until the 17th century. Mining, cattle, clear-cutting,
deer and sulfur dioxide are the reasons, about 2000 old trees were left in the 1990s. The bark of a fir is silver-grey,
the one of a spruce copper-brown (Saxon brochure "Weißtanne").

### Where trees grow

From the Saxon booklet about the potential natural vegetation, and the mapping key for the forest habitats:

| Height above the sea | Forest |
| --- | --- |
| up to 550 or 600 m | beech with oak, some fir, linden and maple |
| up to 750 or 850 m | beech, fir and spruce |
| from 850 or 900 m | spruce, with rowan. The highest place in the game is just above this height |

| Place | Trees and shrubs |
| --- | --- |
| at streams | alder, with sycamore maple, hazel and willows, on the heights also spruce |
| steep, cool and wet | sycamore maple, linden (and ash and elm), hazel. Beech can't stand the falling stones |
| steep, sunny and dry | oak, pine and birch, with blueberries |
| land which was cut | birch, aspen, rowan, goat willow, spruce |
| edge of the forest | herbs, then a belt of shrubs, then trees which need light |

- Light: beech and fir grow in deep shadow. Spruce, linden and sycamore maple need a bit more, oak, birch, pine, aspen
  and willows need the sun.
- Farmers put the stones of their fields between the strips. Hazel, blackthorn, rowan and maple grow on them, these
  "Steinrücken" are typical for the Ore Mountains.
- The exact shares in `habitat.c` are estimated.

## Made up or simplified

The real layouts are as good as their sources, see [places.md](places.md): most streets and roads are from a map which
is 300 to 350 years too young, and distances are 27 % shorter than in reality.

- Position and shape of single houses and farms.
- The buildings and gardens of the monastery: only the wall, the entrance and the granary are at known places. The
  brewery, the infirmary, the hops and the herbs are typical for a monastery, but nothing is known about them here.
- Buildings in the castle and its outer bailey, except for the keep and the hall.
- Positions of most mills and all kilns, and the names of the mines. The single pits are at random places along the
  known rows.
- The Raschauer Hammer, its position is only a guess.
- The road from Pöhla to Bohemia, and small paths to mines, mountains and through the forest.
- The ground below today's towns, roads and railways is smoothed or filled in, nobody knows its old shape.
- Streams follow today's terrain. Rivers were moved in some places when roads and railways were built.
- Houses follow rules from finds and pictures, see "Houses" in [places.md](places.md). The best picture of a village in
  the Ore Mountains is from 1583, there's nothing like it from the 15th century. The houses with an umgebinde and the
  frequency of each type are assumptions.
- The storey of logs on the church in Markersbach. Such churches are known from other places in the Ore Mountains.
- How much of the Roter Berg was bare around 1450, see "The large mine" in [places.md](places.md).
- The stone bridge in Schwarzenberg. It's first mentioned in 1574 and was a wooden bridge before, see "Stone bridge" in
  [places.md](places.md).
- The path from the northern gate of the castle down along the town wall.
- Some landmarks are younger than 1450, for instance the column at the Weiße Frau (1794) and the chapel St. Oswald
  (1514). Nobody knows the exact place of most legends.
- Forests and fields outside of the map, up to the horizon. Only the shape of the mountains is real there.
- No people and no animals.

## Sources

- https://en.wikipedia.org/wiki/Schwarzenberg,_Saxony
- https://en.wikipedia.org/wiki/Schwarzenberg_Castle_(Saxony)
- https://en.wikipedia.org/wiki/Waldhufendorf
- https://en.wikipedia.org/wiki/Grünhain
- Forest: https://egqsj.copernicus.org/articles/72/127/2023/
- Trees: "Landschaftsveränderungen in Montanregionen",
  https://prop.ub.uni-heidelberg.de/journals/mitt-dgamn/article/view/77903/71838
- Pollen: K. Kaiser et al. 2021, https://doi.org/10.1007/s12520-021-01469-z
- Forests around Schwarzenberg: W. Fröbe, see [places.md](places.md)
- Natural forest types: https://www.natur.sachsen.de/download/natur/brosch_pot_nat_vegetat.pdf and
  https://www.natura2000.sachsen.de/download/KBS_Wald_Februar09.pdf
- Western Ore Mountains: https://www.natur.sachsen.de/download/17_Oberes_Westerzgebirge.pdf
- Silver fir: https://publikationen.sachsen.de/bdb/artikel/11498/documents/19725
- Edge of the forest: https://www.bio-austria.at/app/uploads/2023/11/waldraender.pdf
- Forest map from 1582: https://www.deutschefotothek.de/documents/obj/72047413
