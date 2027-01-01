# Real layouts of towns, villages, landmarks, mines and roads

Research for the 15th century, used in `src/world/impl/layout.c`. The remaining differences to the game are in the last
part. Letters in brackets, like [M], are the sources at the end.

- Coordinates are UTM 33 in km (east, north), `layout.c` has the same in meters. The real distances are 1.37 times
  larger than in the game (14 km are 10.24 km).
- Most positions were read by eye from the "Meilenblätter", a map from 1789 to 1791 [M]. They are good to about 30 m,
  checked with the castle and nine churches in OpenStreetMap [O].
- This map is 300 to 350 years too young. Streets, town plans, churches and roads between villages are the best which
  is available, but single houses and the number of houses are not from the 15th century.
- Positions with [F] were read from the plans in Fröbe's book, which were fitted to the map with six known points. They
  are good to about 15 m, but the plan itself is a reconstruction.
- **Unsure** means: a guess of this research, or the sources disagree.

## Towns

### Schwarzenberg

![Map of Schwarzenberg, 1790](../images/old-map-schwarzenberg-1790.jpg)

Schwarzenberg around 1790 [M], north is at the top, about 850 m wide. The castle is at the right end of the town. The
orange lines belong to the survey.

![Drawing of Schwarzenberg, 1627](../images/old-schwarzenberg-1627.jpg)

Schwarzenberg in 1627, seen from the northwest [D]. Castle on the left, old church with a turret in front of the town,
town hall with a taller turret behind it. The Scheibenberg (d) in the east is at the left edge, Crandorf (n) in the
south at the right one. For the same view in the game, see "Viewpoints of the pictures".

- Town since 1282 at the latest, about 48 burghers with their families around 1500. Around 1550: 73 houses inside the
  walls and 36 in the suburb [W]. The town is on a flat rock of only 3.5 ha [F].
- Fires: 1430 [S8, F], 1535, 1649, 1709 and 1824. Nothing of the medieval houses is left, only the plan.
- A long market, wide in the west and narrow in the east, between closed rows of houses. The street at its east end
  goes up to the castle.
- Houses before 1535: the town looked **like a village**, with streets of rock and mud, and dung heaps in front of the
  houses. All houses were made of wood until 1709: ground floor of hewn logs, upper floor half-timbered, roofs of
  shingles or straw, a small stable or barn behind the house [F, p. 361 to 383].
- Houses in 1627: half-timbered, close together, and **all roofs are made of shingles** ("Ist alles von Schindeln
  gedeckt") [D]. In the rows at the market the eaves are at the street, further down also gables.
- The oldest houses were on both sides of the street to the castle and in the west of the market [F].

| What | Where |
| --- | --- |
| northwest block | 342.877 5600.757, 342.967 5600.830, 342.962 5600.792, 342.902 5600.723 |
| south block | 342.922 5600.717, 342.947 5600.737, 343.122 5600.737, 343.073 5600.705, 342.973 5600.690 |
| north row | 343.043 5600.800 to 343.088 5600.773 |
| northeast block | 343.100 5600.783, 343.193 5600.752, 343.093 5600.755 |
| houses in the middle | 342.990 5600.780, 343.028 5600.772, 343.065 5600.747, 342.997 5600.737 |
| town hall | 342.983 5600.749. Half-timbered, with the gable to the market. The turret is only from 1565 [F], the three gables at the front are from the drawing of 1627 |
| upper gate (west) | 342.913 5600.715, with a gate house and the prison of the town beside it [F] |
| lower gate (north) | 342.98 5600.843, where the roads to Annaberg and Grünhain split. High and massive, taller than the houses [F] |
| old church | 342.998 5600.804, see "Churches". Parsonage, graveyard and school beside it, also at the northern edge |
| brewery, bathhouse, fountains | 343.017 5600.792, 343.028 5600.786 and 343.065 5600.755 [F] |
| town wall, south | 342.920 5600.707, 342.920 5600.690, 342.937 5600.674, 342.958 5600.666, 342.991 5600.680, 343.029 5600.693, 343.067 5600.702, 343.120 5600.716 [F] |
| town wall, north | 342.982 5600.845, 343.003 5600.834, 343.025 5600.820, 343.058 5600.801, 343.085 5600.782, 343.116 5600.775, 343.146 5600.773 [F] |
| ditch and bank ("Brunnengraben"), west | 342.957 5600.860, 342.932 5600.843, 342.912 5600.814, 342.890 5600.775, 342.891 5600.737, 342.901 5600.719 [F] |
| suburb, below the south side | 342.91 5600.65, 343.02 5600.648, 343.09 5600.63, 343.15 5600.657, 343.25 5600.65 |
| mill of the castle | near the southern bridge, about 343.03 5600.52 (unsure), with a ditch from a weir further up [F] |
| bridges | 343.456 5600.772 (east), 343.272 5600.868 (north), 343.016 5600.56 (south) |

- **Graveyard**: beside the old church, on the lower market of today, so **inside of the wall** [W]. It was used until
  1699. A second one was created in 1552 outside at the Erlsweg, because there was no more space
  (http://www.michas-webdesign.de/ezv/sites/stadtgeschichte.htm).
- Gardens between the houses and the wall are made up, but there was space, and stables were behind the houses [F].
- **Town wall** [F]: it stood directly on the edge of the rock in the north and south, and joined the outer bailey of
  the castle. The west has no steep slope, so there was a ditch with a bank, at first with a palisade. Above the very
  steep southern edge the wall was maybe thin or missing. In the 15th century the wall was still there but in bad
  condition, in 1550 only ruins were left. That the Hussites destroyed it is probably a legend.
- **Only one real bridge**, the eastern one below the castle, see "Stone bridge". The others were wooden footbridges
  [F]. In the game, a path leads from the southern one to the farm of the castle, this is made up.
- The suburb at the river in front of the upper gate is older than 1500. It had the mill of the castle, and its houses
  looked towards the river [F]. Dilich also shows houses on the slope below the church.
- The hammer in the southwest ("Kugelhammer") is first mentioned in 1536 [F, p. 304], so probably **too late**.
- **Farm of the castle** ("Altvorwerk"), 343.80 5600.35 [M, F]: large, on the hill east of the river, with more than
  30 ha of fields around it, mostly oats, and meadows at the river [F, p. 171 to 175].
- Gallows on a hill west of the town, and a fenced way for the cattle [F].

### Grünhain

![Drawing of Grünhain, 1627](../images/old-gruenhain-1627.jpg)

Grünhain around 1627, seen from the south [D]. Town and church on the left, on the right the monastery with the ruin of
its church.

- Called a small town ("oppidum") in 1267, town rights in 1356 [W]. Burnt down in 1429 and 1553 [S8].
- One long market street on the slope of the valley, 344.56 5605.405 to 344.73 5605.29. The south block is between
  344.54 5605.40 and 344.736 5605.24, the north blocks between 344.564 5605.424 and 344.728 5605.316.
- A second row north of the brook: 344.564 5605.512 to 344.94 5605.37. Fish ponds at 344.84 5605.324.
- **No town wall**: none in the drawing from 1627, only fences [D], and no text mentions one. The church is at the
  east end, and the monastery starts 200 m behind it.

### Elterlein

![Drawing of Elterlein, 1630](../images/old-elterlein-1630.jpg)

Elterlein around 1630, seen from the east [S4].

- First mentioned in 1406, a town in 1483 at the latest. Its older documents were burnt [W].
- Long market from northwest to southeast. Northeast row 349.104 5605.035 to 349.169 5604.927, southwest block
  349.004 5604.969, 349.05 5604.981, 349.096 5604.919, 349.065 5604.873, and houses in the middle of the market from
  349.09 5604.97 to 349.15 5604.90. The suburb follows the brook from 348.985 5604.81 to 348.985 5604.51.
- **No town wall** around 1630, only fences [S4, fig. 22]. The gate with towers is only in the seal of the town.
- In the drawing: a town hall with a slim turret in the middle, the church at the north end, a farm and a pond outside
  in the east. The attract mode has nearly the same view.
- Church: "ab 1481", the tower was moved from the north to the south side after 1889 [Ke]. Nothing is known about an
  older one. Fires in 1662, 1676, 1719, 1861 and 1868 [W], so the houses of today say nothing about 1450.
- **Houses around 1450**: no source was found for this town or another one of its size. The simple houses in the game
  (`plan_simple_townhouse()`) are put together from:
  - log walls were also common in towns, a parlour of logs or planks was often built into a half-timbered house [Bl]
  - in Meissen, narrow houses with the gable to the street and gaps between them were replaced by closed rows with the
    eaves to the street only in the 16th century, and at first there was no chimney [Ha]
  - timber was painted red or not at all in the 15th century, black is from the 16th century [Fa]
  - bare boards and pale trodden earth on the altar of Annaberg (1521), fences, gardens and barns at the edge of the
    town in Dilich's drawing of Schlettau
- The town hall isn't in the game, there's no source from before 1630. The number of stalls and the plots are made up.
- [Ke]: https://de.wikipedia.org/wiki/Liste_der_Kulturdenkmale_in_Elterlein,
  [Bl]: https://journals.ub.uni-heidelberg.de/index.php/mitt-dgamn/article/view/17131/10947,
  [Ha]: https://www.db-thueringen.de/servlets/MCRFileNodeServlet/dbt_derivate_00042989/01%20-%20Profanbauten_pdfa.pdf,
  [Fa]: https://journals.ub.uni-heidelberg.de/index.php/nbdpfbw/article/view/14440/8315 and
  https://journals.ub.uni-heidelberg.de/index.php/bus/article/download/41834/35485/134638 (only read in extracts)

## Castles and monastery

### Schwarzenberg castle

- 343.218 5600.710, on a rock 40 m above the river. Outline in 1790: 343.183 to 343.245, 5600.688 to 5600.737, with a
  nearly rectangular court.
- In the **15th century** [C, B, S8]:
  - round keep in the west, without windows, walls 3.4 m thick at the bottom and 2.5 m at the top. It was two storeys
    lower than today, only **17.5 m high**. The entrance wasn't at the ground. An old author says that there was a
    wooden storey on top (unsure) [F, p. 155]. Sources date it to the 12th or the first half of the 13th century
  - hall ("Palas") in the east, a building between both in the south, only a wall in the north
  - the other buildings were low, one or two half-timbered storeys on top of the strong outer walls [F]
  - a ditch through the rock at the entrance, about 8 m wide, with a wooden **drawbridge**. The stone bridge is from
    1609 [F, p. 151 to 152]
  - an outer bailey between castle and town, with a wall with battlements, stables, a brewery and a garden. One gate to
    the town, and one in the north to the bridge at the river [F]
  - damaged by the Hussites and rebuilt from 1433 on [C, B]. Fröbe doubts this, only the fire of the town in 1430 is
    certain
  - end of the century: a tower house with a stepped gable beside the keep (the date is unsure)
- Sizes from the plan in [F, p. 136]: castle about 56 x 30 m, outer bailey about 60 x 48 m, keep 9 m wide. Outline of
  the outer bailey: 343.195 5600.738, 343.169 5600.770, 343.149 5600.773, 343.133 5600.745, 343.130 5600.714,
  343.152 5600.700, 343.183 5600.706.
- **Later**, so not in the game: onion dome, stair tower, corner tower and large windows (1555 to 1558), the wing in
  the north (1875). In 1852 the keep was raised by two storeys, and the onion dome was replaced by the cone of today
  [C]. A print from 1824 still shows the dome, see `docs/images/old-castle-1824.jpg`. The same view from the south is
  `x=-2060 z=-440 yaw=15 pitch=3 fly=22`.
- The state office for archaeology excavated below the floor of the **east wing** in 2014 (C. Hemker): foundations of
  the outer walls, the vault of a cellar, and household waste of the 14th and 15th century, with stoneware from
  Waldenburg and bones of deer [Bb]. So the hall in the east was in use in 1450.
- No reconstruction of the castle in the Middle Ages was found online, neither a picture nor a model. All known views
  show the palace after 1555. V. Geupel's article about the medieval castle would be the best next step, see the end of
  this file. The castle in the game follows Fröbe's plan.

### Stone bridge

![The stone bridge in Schwarzenberg, 2021](../images/photo-bridge-schwarzenberg.jpg)

The bridge in 2021, seen from downstream. In Miriquidi, this is about the view with
`x=-1847 z=-594 yaw=200 pitch=-16 fly=5`. This side faces north and is always in the shade in late summer, so the
picture on the web page was taken with the evening sun of June, see [screenshots.md](screenshots.md).

- "Steinerne Brücke", today Alte Annaberger Straße, 343.468 5600.768 [Kd].
- "Steinbrücke mit zwei gewölbten Bögen und starkem Mittelpfeiler, flussaufwärts mit Eisbrecher". One of the oldest
  bridges in the western Ore Mountains [Kd].
- First a ford, then a **wooden bridge**, first mentioned as "Steinerne Brücke" in **1574** [Kd]. So the stone bridge is
  probably too young for 1450, but it's one of the sights of the town.
- In the game: two flat arches, and a road which is almost level, only 25 cm higher in the middle. The thick pier has a
  pointed cutwater against ice on the upstream side. Downstream it's a plain block which reaches up to the parapet, with
  its own cap stones, as in the photo. The stones are dark grey, and the parapets have the same height everywhere. Sizes
  are estimated from photos, and from the old bridges in Plauen, Falkenberg (Halsbrücke) and Kühnhaide.
- [Kd]: https://de.wikipedia.org/wiki/Liste_der_Kulturdenkmale_in_Schwarzenberg/Erzgeb. (object 09201756) and
  https://commons.wikimedia.org/wiki/Category:Steinbrücke_Alte_Annaberger_Straße_(Schwarzenberg)

### Grünhain monastery

| ![Fuchsturm](../images/photo-gruenhain-fuchsturm.jpg) | ![Wall of the monastery](../images/photo-gruenhain-wall.jpg) |
| --- | --- |
| The "Fuchsturm" in 2006 | The northern wall in 2006: rubble stones with rests of the mortar |

- Cistercians, founded in 1235 or 1236, looted by the Hussites in 1429 and by farmers in 1525, closed in 1536.
- About 350 x 150 m, on a slope with terraces. A high wall of rubble stones goes around all of it, and most of it still
  exists. A second wall with a gate tower ("Fuchsturm", second half of the 13th century) separates the part of the monks
  in the east [Mi, W]. The town and the monastery burnt in 1429, and by 1460 it had recovered [W]. It burnt once more in
  1536.
- Church: about 80 m long and more than 20 m wide, three aisles, a transept, a rectangular choir and Gothic vaults
  [Mi]. In 1627 it was a ruin without a roof, but four tall gables were still standing [D]. Cistercian churches had no
  large tower, only a small one on the roof, which is probably also true here (unsure).
- The economy buildings were large stone houses with steep roofs [D].
- After 1413, the monastery claimed the right to brew beer in Schlettau [Bg]. This doesn't prove a brewery in Grünhain.

#### Excavations

Until January 2027, these notes said that the place of the church wasn't known. That was wrong: H. Nadler (1934 and
1936) and W. Nitsche (1992 to 1994) excavated the church and the buildings around the cloister, and K. Misiewicz (1994),
Dittrich (1998) and the TU Freiberg (2002) measured the ground from above. A plan which combines all of it is in the
documents about the restoration of the monastery [Ex, p. 7]. The plan is protected by copyright, so it isn't copied
here.

| ![The monastery in the survey](../images/page-relief-gruenhain.jpg) | ![The monastery in the game](../images/page-monastery.jpg) |
| --- | --- |
| The ground today (DGM1, GeoSN) with an own tracing of the walls after [Ex]: church (1), cloister with the fountain house (2), Fuchsturm (3), Langschuppen (4), entrance (5), Amtshaus (6), building west of the church (7). The wall in the southeast (8) is only assumed in the plan | The same part in the game, from above |

Positions were measured in the plan, which was fitted to the buildings that still stand. They are good to about 2 m:

| What | Where |
| --- | --- |
| church | west front at 345.146, 5605.317 to 5605.333, about 80 m long. Choir at 345.193 to 345.213, and a row of chapels up to 345.225. The axis is turned by 7 to 8 degrees, the east end to the north |
| cloister, in the south of it | yard at 345.160 to 345.187, 5605.289 to 5605.312, with a fountain house at the southern side |
| west range | 345.150 to 345.166, 5605.270 to 5605.312 |
| east range | 345.187 to 345.206, 5605.258 to 5605.312 |
| south range | 5605.271 to 5605.282, with the dining hall behind the fountain house (the use is unsure) |
| east wing | 345.200 to 345.222 |
| building west of the church | 345.130 to 345.147, 5605.295 to 5605.331, its use isn't known |
| "Fuchsturm" | 345.113, 5605.324, about 9 x 9 m |
| "Langschuppen", a granary | 345.018 to 345.050, 5605.320 to 5605.331, 31 x 10 m |
| "Amtshaus", at the western wall | 344.944 to 344.965, 5605.291 to 5605.342 |
| house of the gatekeeper | 344.957 5605.350 |
| smithy and mill, outside of the wall | 344.922 5605.365 and 344.917 5605.307 |
| wash house | 344.976 5605.330 |
| pond | 345.285 to 345.355, 5605.250 to 5605.275 |

The names of the buildings in the west are from the time after the monastery. It isn't known which of them stood there
around 1450, or what they were used for.

- The survey with a resolution of 1 m shows the terraces, the line of the wall, and the place of the church as a level
  area, but not its foundations.
- Dilich's drawing of 1627 [D] fits: a gate house with a large house beside it in the west, a large hall with two rows
  of dormers, a smaller one in front of it, a small square ruin (probably the Fuchsturm), and the gables of the church.
- J. A. Richter drew the monastery in 1726, but the accuracy of this picture is doubted. The main report about the
  excavations isn't online, see the end of this file.

What is different in the game:

- Distances are 27 % shorter but buildings have their real size, so the church is only 66 m long, the ranges are a bit
  shorter, and the buildings in the west stand closer together.
- The southern wall is up to 13 m further north, because the brook of the game would cut through it otherwise.
- There are no terraces, and the ground below the buildings around the cloister is level.
- The way from the gate goes past the Fuchsturm to a passage in the west range, and from there into the cloister. The
  plan doesn't show a passage. Many Cistercian monasteries had one there, so this is an **assumption**.

#### Inside of the wall

The position of the church, the cloister, the three ranges, the tower and the granary is known from the excavations. No
source for a brewery, infirmary, house of the abbot or gardens in Grünhain was found, so the game uses other monasteries
as models for them:

| In the game | Model |
| --- | --- |
| brewery with a malt floor and a kiln, barrels and much firewood, close to the creek | Altzella: brewery, malt house, bakery and mill were together at a ditch [Az] |
| its large chimney at the gable | brewery in Chorin [Ch] (unsure, only read in an excerpt) |
| infirmary in the east, away from the others | Altzella [Az] |
| house of the abbot | the excavated building west of the church, the use is an **assumption** |
| herb garden with 16 beds next to the infirmary | plan of St. Gallen, 9th century, an ideal plan of the Benedictines [Go] |
| graves of the monks between fruit trees | plan of St. Gallen [Go] |
| cloister with a door on each side, and paths across the garth | plan of St. Gallen [Go] |
| hop garden, each plant on its own pole | hops were first grown in the gardens of monasteries, and spread in the 13th and 14th century. They climb up to 6 m [Ho]. Also around Freiberg, for Altzella [Fr] |
| guest house, beehives | general knowledge about Cistercians, an **assumption** |

![Brewer, around 1425](../images/old-brewer-1425.jpg)

The brewer Herttel, around 1425, from the house book of the Mendel foundation in Nuremberg: an open copper on a brick
stove with a wood fire, and wooden tubs. The star is the sign of the brewers.

- **Herbs**: roses, lilies, sage and rosemary in [Go]. Rue, fennel, lovage, mint and iris are also in old lists. Tansy,
  hyssop, mallow, yarrow, poppy and marigold are an assumption. The boards around the beds, too.
- **Hops**: wires are from the 19th century. Height and distance of the poles in the Middle Ages weren't found, 1.7 m is
  an assumption (1.25 to 1.40 m in 1861 [Ho]). At more than 600 m the harvest was probably small, so it's only one
  small garden at the warmest place.
- The length of the wall is unsure: 1.4 km or 2 km in modern texts, but the outline above has only about 1 km.

### Others

- Breitenbrunn, 341.880 5593.893: a small farm of the lords of Schwarzenberg with a stone house on an island of 20 m,
  with a moat 4 m wide and 2 m deep, first mentioned in 1536. The tower is only from 1610. Wikipedia writes about a
  medieval rampart with a watch tower, but Fröbe rejects this [F, p. 269 to 273].
- Sachsenfeld: the manor at 342.87 5602.05 [M] is first mentioned in 1551 [Hv], so it isn't in the game.

## Churches

![Drawing of Markersbach, 1535](../images/old-markersbach-1535.jpg)

Markersbach around 1535 [Ma]: mill, parsonage, and the church with its walled churchyard.

Village churches were small stone halls without a tower, with a small turret on the roof. The best picture is a
drawing of Markersbach from about 1535 [Ma]: white walls, a pointed turret, a round churchyard **with a stone wall and
a gate house**, wooden fences around the houses, and a large mill below it at a mill ditch.

On top of the spires is a ball with a plain cross of iron. The drawings of Schwarzenberg, Grünhain and Elterlein [D, S4]
show a pole with a small ball, and no cross which can be recognized. Large crosses on wooden spires are described for
the Middle Ages in general, so the cross is an assumption (**only the summary of a search was read**:
<https://digital.ub.uni-paderborn.de/download/pdf/7413991.pdf>). Many churches also had a weathercock.

| Church | Where | In the 15th century |
| --- | --- | --- |
| Schwarzenberg | 342.998 5600.804 | at the lower market **below** the castle, with graveyard. Steep roof, ridge turret, tall windows in the choir [D]. Burnt in 1649. St. Georgen at 343.146 5600.721 is from 1690 to 1699 [S8] |
| Grünhain | 344.748 5605.272 | St. Nikolaus, in 1627 with a tower in the west and tall windows [D]. New building from 1812 |
| Elterlein | 349.119 5605.125 | St. Laurentius, round churchyard at the edge of the hill. The south portal is from about 1500, the tower is at the south side [S4] |
| Raschau | 346.40 5600.12 | Romanesque, from 1206: nave of 12.1 x 10 m, half-round apse of 7.5 m, portal in the south. Larger choir only from about 1500 [W] |
| Markersbach | 349.17 5600.07 | St. Barbara, choir with three sides, pointed windows and a vault, second half of the 15th century [S8] |
| Beierfeld | 343.30 5603.30 | from about 1220 to 1230, long and narrow, a place of pilgrimage. Changed in 1607 [W, S8] |
| Lauter | 339.51 5603.45 | small church since about 1250, new building from 1628 [W, S8] |
| Grünstädtel | 345.18 5599.70 | a chapel, mentioned in 1460. New building from 1723 [W, S8] |
| Breitenbrunn | 341.92 5593.96 | a chapel, the church is from 1559 [S8] or the 1590s [W] |
| Hermannsdorf | not found | chapel from 1308, destroyed by the Hussites in 1429 [W] |

No church in the 15th century: Bernsbach (1681), Crandorf (1711), Rittersgrün (1693), Bermsgrün, Pöhla. The chapel
St. Oswald in the forest near Waschleithe (346.357 5602.226) was started in 1514 and never finished.

### Graveyards

The dead were buried around the church. Nothing is known about how the graveyards of these villages looked, so this is
from other regions:

- They always had a border (wall, fence or hedge), also against cattle and pigs [Ws, Sp].
- Graves are close together, from west to east, without a plan [Ws]. Gravestones for ordinary people only came in the
  16th century [Fi].
- An excavation at Aldingen says that nobody knows if the graves were marked above the ground [Al]. Stakes, boards and
  small crosses of wood in the game are an **assumption**.
- A large cross and a house for the bones from old graves (Beinhaus) were typical in many regions, but there's no trace
  of them in East Frisia [Ws]. No source says that the bones were on display, so the game doesn't show them.

**Assumptions**: a wall without mortar around the parish churches and a fence around the chapels, more graves in the
south, the places of the cross and of the house for the bones, and the graves of the monks behind the choir in Grünhain.

## Villages

Streets are from the map of 1790 [M], dates mostly from Wikipedia [W].

| Village | In the 15th century | Street |
| --- | --- | --- |
| Raschau | since about 1200, 30 farms in 1531, a mill since 1240 | along the Mittweida, bridges 345.775 5599.87 and 346.44 5600.01 |
| Mittweida | since 1396, between Raschau and Markersbach | 348.16 5600.2 to 348.75 5600.53 |
| Markersbach | since 1240, small: 21 farmers and 16 cottagers in 1548 | around church and mill |
| Unter-, Oberscheibe | since 1402 | 349.5 5600.2, 350.13 5600.13, 350.75 5600.23, 351.3 5600.31 |
| Beierfeld | since 1230 | 342.80 5602.27, 343.12 5602.53, 343.36 5602.67, 343.39 5602.86, 343.36 5603.22, 343.48 5603.70, 343.64 5603.93 |
| Bernsbach | since 1240 | like in the game |
| Lauter | since the end of the 12th century | 339.0 5603.58, 339.51 5603.42, 339.98 5603.34, 340.28 5603.48, 340.62 5603.78 |
| Wildenau | since 1240, owned by the monastery, at the river northeast of Schwarzenberg | 343.83 5601.26, 343.96 5601.09, 344.09 5600.82 |
| Bermsgrün | since 1448, farms in two rows | 342.27 5599.59, 342.25 5599.38, 342.47 5599.20, 342.69 5598.95 |
| Grünstädtel | since 1460, two small places | like in the game |
| Pöhla | since 1406, with mines. A cluster, no row. Two large farms in 1495 [F] | 345.02 to 345.28, 5597.37 to 5597.93 |
| Breitenbrunn | since 1380, first only 10 families, 25 farms in 1533 | 340.91 5593.65, 341.19 5593.70, 341.44 5593.85, 341.70 5593.82, 341.89 5593.89 |
| Schwarzbach | since 1240, burnt in 1322 and rebuilt | 348.72 5604.07 to 348.9 5602.73 |
| Hermannsdorf | 13th century, two rows with 20 farms at first. First mentioned in 1308 or 1495 | like in the game |
| **Crandorf** | **deserted**: one farm in 1380, missing in 1464, empty in 1517, founded again with 13 farmers before 1531 [F, p. 346] | 343.08 5598.56, 343.11 5598.27, 343.10 5597.99, 343.16 5597.56, 343.08 5597.20 |
| **Rittersgrün** | **didn't exist**, the first house was built in 1534 or 1535 [F] | |
| **Langenberg** | **didn't exist**, founded after 1619 | |
| **Waschleithe** | **didn't exist**, first mentioned in 1528 as a place to wash ore | |
| **Scheibenberg** (town) | **didn't exist**, founded in 1522. There was a mine at the mountain in 1478 | |

#### Waldhufendorf or not

The Historisches Ortsverzeichnis von Sachsen [Hv] has the form of each place, taken from old maps and land registers,
and the number of farms in the 16th century ("besessene Mann"):

| Village | Form | Farms |
| --- | --- | --- |
| Raschau | Waldhufendorf, 819 ha | 31 in the middle of the 16th century |
| Mittweida | Waldhufendorf, 687 ha | 35 in 1559 |
| Markersbach, with Unterscheibe | Waldhufendorf, 696 ha | 21 |
| Oberscheibe | Waldhufendorf, a part of the land is in parcels, 403 ha | 31 in 1559 |
| Grünstädtel | Waldhufendorf, 359 ha | 12 |
| Wildenau | Waldhufendorf with farms on **one side** only, 257 ha | 8 |
| Beierfeld | Waldhufendorf, 525 ha | 21 |
| Bernsbach | Waldhufendorf, 486 ha | 11 |
| Lauter | Waldhufendorf, 760 ha | 34 |
| Bermsgrün | Waldhufendorf, 398 ha | 18 |
| Pöhla | Waldhufendorf, 594 ha | 23 in 1559 |
| Breitenbrunn | Waldhufendorf, a part of the land is in blocks, 536 ha | 29 |
| Schwarzbach | Waldhufendorf, 654 ha | 25 |
| Hermannsdorf | Waldhufendorf, 1345 ha | 42 |
| Crandorf | Waldhufendorf, for some time deserted, 279 ha | 16 |
| Sachsenfeld (Obersachsenfeld) | recorded since 1233. **Manor** with blocks of land, 145 ha, but the manor is only mentioned since 1551 | 5 in 1548 |
| Erla | small settlement of an iron works, blocks of land, 80 ha | |

- So nearly all villages of 1450 were Waldhufendörfer. The register calls none of them a "Streusiedlung" (scattered
  farms). The irregular places are all first mentioned after 1450: Waschleithe (1528, a loose row), Kleinpöhla (1572,
  blocks of a manor), Langenberg (1699, a chain of houses), Untersachsenfeld (1790, houses of workers) and Haide (1875).
- The towns: Grünhain and Elterlein have a long market street, and their land is also in Waldhufen. Schwarzenberg has a
  planned layout and blocks of land. Scheibenberg (1522) is a planned grid.
- The numbers are from about 100 years after the game, and villages had grown by then.
- **Sachsenfeld** came to the monastery in 1240 [Sf]. In 1548 it was a village of the Amt Grünhain with 5 farmers, and
  in 1764 only the manor was left [Hv]. So the form in the table is the one of the later manor. In the game it's a small
  village with 5 farms. Their position along the street is an **assumption**.
- **Wildenau** has 8 farms in the game, all of them on the eastern side of the street, where the slope is. On the other
  side there's only a narrow strip of land up to the river. The register doesn't say which side it was, so this is an
  **own conclusion** from the terrain.
- **Mittweida** has 13 farms in the game. There's no space for more, because the street is 27 % shorter than in reality,
  and the river runs close to its northern side.
- The number of farms in the other villages is mostly also a bit smaller, because of the shorter distances.

#### Strips and farms

- The typical village is a "Waldhufendorf": two rows of farms along a brook, with strips of land up the slope. The
  map of 1790 still shows field paths at a right angle to the street, for instance in Raschau.
- The parcels of today [G] still show the strips: they are parallel, or have the same gentle curve along the slope, for
  instance in Breitenbrunn and Schwarzbach. After the last farm there are irregular blocks, steep slopes or forest, but
  **no fans** around the end of the street. Fans exist as a special form elsewhere ("Radialwaldhufendorf" [Kr]). Many
  strips are about 1 km long, in the game they are shorter.
- The farm of the castle in Schwarzenberg has large blocks around it instead of strips [G].
- Each village had a fenced way for the cattle ("Viehzit") to a shared forest [F].
- Farms were small: around 1550 most had 2 to 5 cows, only the few large ones had 12 to 16 [F, p. 350].
- Holzinhain between Beierfeld and Grünhain was already deserted in 1233, the place isn't known [BE].
- Farms in 1535 [Ma]: ground floor of logs or stone, upper floor half-timbered, steep roofs of boards or shingles, smoke
  from chimneys, small sheds, fences of pales around the gardens.

## Houses

Nothing from the 15th century is left around Schwarzenberg. The rules are from pictures and finds in other parts of the
Ore Mountains, and from Franconia, where most of the settlers came from.

| What | Known | In the game |
| --- | --- | --- |
| Farm | house and barn of about the same size, a granary, an oven. The stable is inside of the house, houses in the mountains are narrow, most have one storey [Bd] | the same |
| Village in 1583 | plague painting of Großrückerswalde, 30 km away [Pe]: irregular yards with hedges, wattle fences or low walls around them. Shingled roofs with hips and small holes for the smoke, few chimneys. Barns with vertical boards, granaries of logs, one on posts, ovens with their own roofs, small houses with 1 to 3 windows | this is the model for the villages |
| Rich farms | in the painting only the rectory and the farm of a nobleman have a half-timbered storey, and arched doors in white walls [Pe]. Markersbach had such upper floors in 1535 [Ma] | one farm in each village |
| Walls | logs in the east from the Vogtland on, half-timbered in Franconia [Bd] | logs, clay, boards or stone, half-timbered walls are rare in villages |
| Stone walls | stones from the fields or broken nearby, not worked, with flat pieces to fill the gaps, in clay. They were plastered, because rain washes out the clay. Bare stone is a fashion of today [Rb]. For castles, small rubble between large corner blocks is a sign of plaster [Bu] | plastered, or lime mortar which covers a part of the stones (castles, town walls). Corner blocks are visible |
| Walls around farms | wattle, hedges and low walls [Pe]. Stones from the fields were piled up at the borders of the fields everywhere in the Ore Mountains [Os]. Without mortar: joints of different widths, stones overlap [Tr] | 1 of 5 farms has a low wall without mortar, this is an **assumption**. Others have wattle or pales |
| Parlour | the only room with a stove, made of wood, since about 1300 [Bd]. In a corner, with pairs of windows [Pe] | always made of logs, except in small and rich houses |
| House from Franconia | high thatched roof with hips, it hides most of the walls. Oldest one from 1367, 14.7 x 13.2 m [Bd] | about 1 of 10 farmhouses |
| Umgebinde | posts around the parlour carry the roof. The oldest ones are from the late 16th century [Um] | some houses, this is an **assumption** |
| Miners | houses on a sill or on a low wall, each with a stone oven with a dome of clay [Ec] | cottages at the Roter Berg |
| Town | Schwarzenberg: logs below, half-timbered above, shingles, dung heaps in the street, see above. Freiberg was also built of wood until the 15th century [Fr]. Pirna 1380: two storeys, a steep roof with three floors, the parlour upstairs [Te] | half of the ground floors are made of logs, a few of stone |
| Church | storey of logs on the walls, it hangs over by 0.7 m. Großrückerswalde, wood from 1457 to 1460 [We] | only in Markersbach, **made up** |

### Gardens and orchards

- A garden near the house with a solid fence. Cabbage was the most common plant, also carrots. Flax and hemp had their
  own places. There are hardly any written sources from the Middle Ages [Ba].
- Fruit trees had a hard time in the mountains. Christian Lehmann wrote in 1699 that they had to be content with a few
  of them [Ob]. So orchards are rare, small, and only in low places, and most farms have one to a few apple trees.
- The iron works in Erla had an orchard in 1517 [Bl].
- The fences follow the street at the front, the other sides are straight. This is an **assumption**.

## Mines and iron works

In this area, iron and tin came first. The silver boom only started in Schneeberg around 1470. At the Roter Berg, small
groups of miners worked on their own in open pits in the 14th and 15th century [E, Wk]. So shallow pits, heaps and
maybe a windlass fit better than large buildings (the windlass is an assumption). The altar in Annaberg (1522) shows how
small mines looked: a hut of boards or a cone of wood over each shaft, on top of a light heap of stones [K, fig. 8].

![Mines on the altar in Annaberg, 1522](../images/old-mines-annaberg-1522.jpg)

The middle of the altar by Hans Hesse, 1522. Annaberg is about 5 km east of the map. Heaps of light stones with a hut, a
cone of wood or only a windlass on top, a small gallery with a wooden door, and a cart. Between them are bare slopes
with a few spruces. This is the time of the silver boom, 70 years after the game.

| Place | Where | In the 15th century |
| --- | --- | --- |
| Roter Berg | rocks and rough ground at 342.53 to 342.74, 5598.04 to 5598.26, no old pits are visible, see "Mines in the LIDAR survey". Top at 342.549 5597.956 | the most important iron mine, since the 13th century. Many open pits and heaps of red stone, and a path for the ore to Erla [E, Wk, H] |
| Fürstenberg | pits 345.79 to 346.1, 5602.33 to 5602.52, quarries 345.8 5602.15 and 346.05 5602.18 | worked by the monastery in 1471, probably for marble and lime (unsure) [Mr]. Silver, iron, copper and lead only from 1491 on [Fb]. The pits have no date, so a mine in 1450 is **not proven** |
| Breitenbrunn | the largest field of pits is 1 to 2 km north of the village, 341.0 to 342.3, 5594.8 to 5596.0 | tin since 1380, when the rights for a mine were granted **again** [Bt], so it was already older. Tin washing and a smelter in 1413 [F, p. 102], their places aren't known. The mine St. Christoph is from 1558 [Ch] |
| Beierfeld, Bernsbach | row of pits from 342.12 to 342.50, 5604.01, and 342.62 to 342.70, 5603.90 to 5603.97 | clearly older than 1600, and very probably medieval [BE] |
| Grünhain, Elterlein | a trench of 125 m at the road east of the Oswaldbach, larger ones at 347.3 to 347.5, 5605.05 to 5605.15 (unsure) | probably older than 1600 [BE] |
| Pöhla | around the village | mines in 1406 [W] |
| Beierfeld | not found | silver, first mentioned in 1480 [W]. The monastery had mines somewhere in 1339, also for silver [BE] |
| Emmler | 346.73 to 346.99, 5600.97 to 5601.2 | iron, only from the early 16th century on [W] |
| Graul | 346.03 to 346.28, 5601.5 to 5601.85, and 345.65 to 345.78, 5602.0 to 5602.1 | iron and pyrite, no date before 1500 found |
| Knochen | 345.7 to 345.8, 5600.63 to 5600.83 | later, 17th century |
| Hermannsdorf | 350.67 to 350.71, 5603.22 to 5603.33 | no date found, the area had tin and silver |
| Schwarzbach | 348.12 to 348.51, 5602.03 to 5602.25 | iron, no proof from the Middle Ages |
| Langenberg | 347.45 to 347.48, 5601.58 to 5601.62 | a quarry and pits, no date found |

| Iron works | Where | In the 15th century |
| --- | --- | --- |
| **Smelter at the Glasberg** | 346.38 5605.83 | **from the middle of the 15th century**, excavated. At the Oswaldbach, where the salt road crosses it. For silver and lead ore, not iron, probably owned by the monastery. A felled beech is from 1452 to 1482 [BE] |
| Hammer Erla | 343.02 to 343.06, 5598.67 to 5598.81 | since 1380. In 1517 with a smithy, a ditch with fish, an orchard, meadows and fields. A blast furnace only from 1525 on [Bl]. The name comes from the alders, and there were houses for the workers early on [Go]. Its ore probably came from the Roter Berg [F] |
| Raschauer Hammer | about 347.4 5600.12 (unsure) | since 1401, owned by the monastery from about 1402 [BE] until 1475 |
| Tännicht | in the Schwarzbach valley near Langenberg (unsure) | around 1500 |
| Hammer in Markersbach | at the mouth of the Markersbach (unsure) | around 1500 |
| Oberhammer in Markersbach | at the Mittweida above the village (unsure) | drawn around 1530, see the picture |
| Pfeilhammer | 344.93 5597.68 | from about 1505, so **too late** |
| Obermittweida | 350.40 5598.30 | probably only from the 16th century on |
| Arnoldshammer (Rittersgrün) | 342.80 5595.22 | 16th century |

![Drawing of the hammer in Markersbach, around 1530](../images/old-hammer-markersbach-1530.jpg)

The "Oberhammer" in Markersbach around 1530, the oldest picture of a hammer in this area [K]: a group of wooden
buildings with steep roofs. A weir of logs leads the water into a ditch, and behind the hammer it flows back into the
river. The valley is mostly meadow, the forest only starts on the hills.

- A hammer was a timber building with one hearth to smelt the ore and one to forge, bellows and hammer driven by water
  wheels, chimneys of wood and loam, sheds for charcoal, and a pond [Me]. This describes Upper Lusatia, there are
  hardly any descriptions from before 1750. Blast furnaces are later than the 15th century here.
- An old water ditch of about 400 m starts at 346.60 5605.18, for a mill, a hammer or a smelter. No date [BE].
- Resin was scraped from the trees in all forests of Schwarzenberg for more than 100 years before 1533 [F].
- The professors of the mining academy in Freiberg described the ore deposits, not the medieval mines. Beck (1902) [Be]
  lists all mines around Schwarzenberg by direction, after a manuscript by H. Müller from 1849.

### Mines in the LIDAR survey

The elevation data of the state (DGM1, one point per meter, without trees and houses) shows old mines which are hidden
in the forest today. A program searched the whole area of the game for round hollows at least 0.5 m deep, and the larger
groups were checked by eye. Together with the sites above, this gave the positions in the table.

| ![Row of pits near Bernsbach](../images/page-relief-bernsbach.jpg) | ![Pits and hollow ways at the Fürstenberg](../images/page-relief-fuerstenberg.jpg) |
| --- | --- |
| Bernsbach, 342.08 to 342.52, 5603.84 to 5604.17: about 40 pits in a row along the vein, each with a ring of waste rock | Fürstenberg, 345.77 to 346.09, 5602.29 to 5602.53: pits with their heaps, and a broad bundle of hollow ways |

![Pits north of Breitenbrunn](../images/page-relief-breitenbrunn.jpg)

Breitenbrunn, 341.15 to 341.95, 5594.95 to 5595.55: several parallel rows of pits along the veins, and hundreds of
single ones. The outlines are an own analysis: a program searched for hollows and compared them with the veins in
`layout.c`. In the game, the red ones are worked and the blue ones are overgrown. The yellow ones aren't in the game.
The colors **don't show the age**, the yellow pits aren't known to be later than the others.

- The survey shows the shape, but **not the age**. Only written sources, excavations, or the order in which things lie
  on top of each other can give a date. Small pits side by side are the typical form of the Middle Ages, but poor miners
  still worked like this much later.
- Bernsbach is the best candidate for 1450: the archaeologists also think that it's very probably medieval [BE].
- Breitenbrunn is the largest field, and tin was produced here in 1380 and 1413. But the mines were worked for centuries
  after that, so the age of each single pit is open.
- In the game, the field of Breitenbrunn has the 21 rows and groups of pits which are the clearest in the relief
  (`breitenbrunn_veins` in `layout.c`), with about 400 pits. Only three of them are worked, with a few huts over the
  shafts and bare heaps of grey stones, everything else is overgrown. Which ones were worked is **made up**, and there
  were probably fewer pits in 1450 than in the game. The field was larger in the south, a few pits are left on small
  islands in the fields of today. The place for washing the ore and the smelter are missing.

![The tin field in the game](../images/page-tin.jpg)

- At the Fürstenberg, some heaps seem to lie on top of the hollow ways. Then these pits are younger than the road. This
  is an **own interpretation** of the relief. The mine in the game is at the right place, but its age is a guess.
- The **Roter Berg** was the most important mine, but the relief shows none of its medieval pits:

![Relief of the Roter Berg](../images/page-relief-rothenberg.jpg)

Roter Berg, 342.40 to 343.04, 5597.82 to 5598.30. The sharp shapes (1) are rocks, not pits as an earlier version of this
page said: they are up to 10 m higher than the ground below them. It's unknown if they are natural, or were left
standing between open cuts. The rough ground (2) could be old heaps (unsure). A search for hollows without an outlet, in
600 x 700 m around the top, only found two which are deeper than 1 m: a narrow hole of 3.4 m in a meadow (3), maybe a
shaft which fell in, and one of 2.5 m southwest of the picture, at 342.46 5597.73.

- The mine was in use until 1865, with 161 miners in 1790 and about 250 in 1850 [Fz]. This probably destroyed or buried
  most of the older traces.
- The oldest mines there were small open cuts, "probably" 10 to 15 m deep, on a vein which was mostly 1.5 to 3 m wide,
  and 17 m at most [Fz]. The mine in the game follows this description, not the relief. So the position of its cuts,
  pits and heaps is **made up**, and the rocks are missing.
- **Wismut**, the Soviet company (later Soviet and East German) which mined uranium from 1946 to 1990, worked at many of
  the old places. Its "Objekt 08" had 30 shafts and 79 adits in about 72 km² around Schwarzenberg, and produced about
  1400 t of uranium until 1959 [Wi]. The table shows what is known for the places in the game.
- So some of the pits and heaps in the relief may only be from the late 1940s. This is an **own conclusion**: no source
  was found which says that Wismut destroyed or covered older traces. None mentions the Roter Berg either.

| Old mine | Wismut |
| --- | --- |
| Fürstenberg | mine Katharina, shaft 41, 158 m deep, from 1947. Stopped in 1950 without success [Wi, Ws] |
| Breitenbrunn | mine Margarethe, from November 1946 to April 1951, 4.9 t of uranium [Wi] |
| Raschau | mine Allerheiligen, 1948 to 1954 [Wi] |
| Antonsthal, outside of the game | Weißer Hirsch, 1948 to 1959, with 747 t the largest mine of the area [Wi] |

- The state office for archaeology has a map of mines from before 1410 [La]. The "Fürstenberg" on it is a different one
  near Kirchberg, outside of the game.

### The large mine

The Roter Berg was the most important iron mine of the region, and was worked for centuries [E, Fz]. How bare was it
around 1450?

- Wood was only used on a massive scale from the end of the 15th century on. There was the least forest in the late 17th
  and 18th century [Ka].
- In a mining area in the eastern Ore Mountains, the influence on the forest in the Middle Ages was "rather weak
  compared to the sixteenth century onwards" [To].
- Around 1560, the hammer in Erla burned about 1000 Klafter of wood in a year, that's about 2500 m³ [Bl].
- There's no general proof that making iron alone destroys forests, often they grew again [Il].

So most of the hill has old trenches and heaps with grass, bushes and young trees (`regrowth_density()`). Only 1 to 2 ha
around the vein are bare. This size is an **estimate**, for about a tenth of the later amount of ore.

### Charcoal

A kiln (Meiler) was a round, steep heap: 3 to 4 layers of billets around a shaft, covered with twigs, leaves and earth.
The sides have about 60°, the circle has a diameter of 26 to 30 feet, and it burned for 3 to 4 weeks [Ko]. The same
place was used again and again, and many of these black circles are still visible in the forest.

## Roads

- Old roads weren't single roads: there were several tracks side by side, which became deep hollow ways on slopes. They
  were mostly on the ridges, not in the wet valleys [P].
- The **salt road** from Halle to Prague was the most important one: Zwickau, Lößnitz, Grünhain, Elterlein, Schlettau,
  Preßnitz. It went through Grünhain until 1534 [L]. Unsure: some authors think that the road only moved to Grünhain
  because of the monastery [Mi].
- The second one came from Schneeberg and Lauter to Schwarzenberg, and went on over Scheibenberg to Preßnitz [Si].
- The road to Bohemia over Rittersgrün became important only after 1516, because of Joachimsthal, and was still bad in
  1633. The older way probably went over Breitenbrunn (unsure) [Si].
- Through Schwarzenberg [F, p. 362 to 381]: the road from Lauter first went around the town, as a hollow way below the
  lower gate and the church, and then over the eastern bridge. It was probably only led through the upper gate and the
  market in the 15th century.
- From there, roads went over the hill to Grünstädtel, over Wildenau to Grünhain (a hollow way, "Alte Heerstraße"), from
  the upper gate to Bermsgrün and Bockau, and south along the river to Erla, Crandorf and Breitenbrunn.
- Ruts were up to 1 m deep. They were filled with gravel and brushwood [F].

| Road | Course |
| --- | --- |
| Lößnitz, Grünhain (salt road) [O] | 341.78 5608.15, 342.70 5607.25, 343.25 5606.63, 344.23 5605.95, 344.35 5605.77, 344.46 5605.59 |
| Grünhain, Elterlein (salt road) | 344.99 5605.40, 345.38 5605.37, 345.69 5605.49, 346.19 5605.56, 346.37 5605.77, 346.49 5605.74, 346.87 5605.79, 347.30 5605.79, 347.58 5605.73, 348.02 5605.65, 348.38 5605.56, 348.63 5605.33, 348.93 5605.14 |
| Elterlein, Schlettau (salt road) | 349.21 5604.82, 349.73 5604.62, 349.93 5604.70, 350.57 5604.86, 350.87 5604.67, 351.58 5604.33, 352.2 5603.8, 353.0 5603.43 |
| branch to Hermannsdorf | 350.57 5604.86, 351.4 5605.15, 351.87 5605.47, 352.47 5605.80 |
| Aue, Lauter, Schwarzenberg | 339.0 5604.29, 339.54 5603.92, 339.86 5603.72, 340.11 5603.40, 340.52 5602.96, 340.86 5602.92, 341.22 5602.96 |
| Schwarzenberg, Grünstädtel | 343.46 5600.77 (bridge), 343.53 5600.89, 343.63 5600.88, 343.81 5600.77, 343.93 5600.64, 344.03 5600.51, 344.16 5600.41, 344.33 5600.35, 344.49 5600.25, 344.67 5600.21, 344.80 5600.11 |
| through Wildenau | 343.82 5601.39, 343.83 5601.26, 343.96 5601.09, 343.97 5600.99, 344.09 5600.82, 344.22 5600.80, 344.44 5600.56, 344.59 5600.44, 344.80 5600.37 |
| path to the church, from Pöhla ("Pöhler Steig") | farm of the castle 343.80 5600.35, 343.76 5600.17, 343.78 5599.99, 343.77 5599.81, then southeast to Pöhla |
| Schwarzenberg, Raschau | 344.80 5600.37, 345.43 5600.12, 345.75 5600.08 |
| the same over Grünstädtel | 344.80 5600.11, 344.98 5599.98, 345.28 5599.76, 345.42 5599.73 (bridge), 345.78 5599.83 |
| Grünhain, Raschau | 344.93 5604.97, 344.98 5604.63, 345.11 5604.1, 345.27 5603.58, 345.40 5603.16, 345.46 5602.64, 345.54 5602.50, 345.74 5602.44, 346.0 5602.50, 346.27 5602.36, 346.35 5602.08, 346.44 5601.72, 346.58 5601.36, 346.52 5601.02, 346.41 5600.70, 346.28 5600.08 |
| ridge road from Schwarzbach to Schwarzenberg | 347.8 5603.46, 347.46 5603.08, 347.2 5602.66, 347.02 5602.24, 346.70 5601.88, 346.44 5601.72, 345.88 5601.40, 345.38 5601.25, 345.02 5601.12, 344.80 5601.16 |
| Bernsbach, Sachsenfeld | 342.38 5604.98, 342.5 5604.41, 342.90 5603.84, 342.93 5602.98, 342.89 5602.58, 342.76 5602.27 |
| Beierfeld, Grünhain | 343.64 5603.93, 343.88 5604.28, 344.06 5604.22, then to Grünhain |
| Schwarzenberg, Erla | 343.11 5599.7, 343.24 5599.34, 343.24 5598.91, 343.04 5598.72 |

Except for the first one, all of them are from the map of 1790 [M]. More roads from the same map are only in the table
`roads` in `layout.c`: Elterlein to Scheibe, Elterlein to Schwarzbach, Bernsbach to Lauter, the river road to
Sachsenfeld, Bermsgrün, Erla to Breitenbrunn, and Grünstädtel to Pöhla. Bundles of hollow ways are visible in the
hillshade map [R] at 346.5 to 347.4, 5605.80 to 5606.0 (salt road), and at 345.80 to 346.20, 5602.30 to 5602.43
(Fürstenberg).

## Rocks

Positions of rocks with a name [O], and what's known about them. The data is in `src/world/impl/crags.c`.

- Ottenstein (343.286 5600.976), Totenstein (343.007 5601.144) and the rock of the old town are coarse augen gneiss
  [St], surrounded by mica schist [Be]. In the south, the valley of the Schwarzwasser has phyllite and mica schist [Na].
- Turban, Schiefer Zahn and Felsglocke, near Antonsthal: 20 to 25 m high [O]. The sizes of all others are estimated.
- Most of the rocks are walls in a steep slope, they rarely rise high above their surroundings. Fresh breaks are sharp,
  the color is nearly black, with moss.
- **Scheibenberg**: 807 m high, the rest of a lava flow (augite nephelinite), with vertical columns ("Orgelpfeifen").
  Most have 6 sides, others 5 or 7, a few 4. Broken blocks cover the slopes since the ice age [Sb]. The famous cliff is
  in the northeast at 353.02 to 353.12, 5600.61 to 5600.76 [O], this is **15 to 90 m behind the border of the map**.
  The game has the columns at the rim in the northwest, 352.80 to 353.08, 5600.57 to 5600.77, which is also a cliff in
  the elevation data.
- Stone and sand were taken from there since the town was founded (1522), and in large quarries from 1914 to 1936 [Sb].

## Mountains and legends

Only used for the texts on the map (`src/map/impl/guide.c`). Most legends were written down in the 17th to 19th century
and say nothing about the 15th.

| Place | What |
| --- | --- |
| Spiegelwald | 728 m, once called "Spähwald". M. Enderlein thought that the roads to Bohemia were guarded from here around 1200 [W]. The Sorbs prayed there [Kö, chapter about holy groves]. First tower 1881 [W] |
| Morgenleithe | 812 m, "Leite" is a slope, "Morgen" the east. Tower since 1922 [W] |
| Schatzenstein | 760 m, springs of the Zwönitz, cliffs of phyllite up to 10 m high [W]. Travelling people shared their treasures there [Kö 600] |
| Hoher Hahn | "Hahn" can be "Hain", a grove. Köhler doubts that all of them were holy [Kö] |
| Ottenstein, Totenstein | Count Otto von Siebeneichen, who became a hermit, or an emperor Otto. The knight Georg, who fled from a dragon and jumped [W] |
| Teufelstein | the monk and the soldiers who became stones [Kö 414], a flower which opens a treasure cave [Kö 343] |
| Scheibenberg | the dwarf king Oronomossan [Kö 139] |
| Grünhain, monastery | origin of the name [Kö 531], the treasure of 1657 [Kö 334], the ghost at the hammer of the abbot [Kö 74] |
| Elterlein, Hermannsdorf, Crandorf, Grünstädtel | origin of the names [Kö 528, 529, 530, 519] |
| Markersbach | the "Märktlein" [Kö 727] |
| Wildenau, Sachsenfeld | the Grundtümpel, will-o'-the-wisps and dragons [Kö 228] |
| Raschau, Bernsbach, Lauter, Pöhla | the monk Rosenkranz in 1471 [Kö 355], the rider without a head [Kö 26], the goblin of 1695 [Kö 212], the funeral [Kö 114] |
| Mittweida, Bermsgrün | the singing funeral on the Ämmlerstraße [Kö 108], the pieces of bark [Kö 321] |

Landmarks with their own symbol, the data is in `src/world/impl/layout.c`:

| Landmark | Position | What |
| --- | --- | --- |
| Eduardslinde | exact [O] | natural monument, trunk of 6.65 m around [Li]. "1320" is the start date in [O], without a source |
| Eduardstein | exact [O] | no legend found. The name is probably from Eduard Breitfeld, an owner of the iron works (not proven) |
| Galgenberg | the summit, exact [Ga] | one of the five courts of the lordship, with a seat for the court, gallows and wheels [Ga]. No date is known. Three posts with beams between them were common [Gl]. The table, the benches, the ladder and the path are **made up** |
| Weiße Frau | exact [O] | column of white marble from 1794, for the survey of the forests. The lady waits at midnight [Wf] |
| Dudelskirche | exact | the chapel St. Oswald, 1514 [Kö 415] |
| Prinzenraub | memorial stone from 1822 [O] | the robbery of the princes in 1455, and the charcoal burner who saved one of them [Kö] |
| Grundtümpel | at Wildenau | ghosts and the white horse [Kö 203, 228] |
| Winselmutter | at the Oswaldsbach | the mother who looks for her son [Kö 224] |
| Steinernes Herz | in the Schwarzwasser, the exact place isn't known | the heart of a murderer, from the mine "Trau auf Gott" [Kö 768] |
| Gespenstischer Bergmann | between Rittersgrün and Pöhla | [Kö 162] |
| Zwei weiße Pudel | path to Pöhla | [Kö 119] |
| Mann an der Erbisleite | near Scheibenberg | [Kö 80] |
| Heilbrunnen | Bernsbach | the spring of 1684 [Kö 372] |
| Die Kutte | near Elterlein | origin of the name of a mine [Kö 576] |

Nothing was found about the history of the Hohe Henne, Großer Hemmberg, Ochsenkopf (the one near Rittersgrün, not near
Bockau) and Katzenstein (not the one near Pobershau).

## Differences to the game

The game uses these layouts since December 2026, the data is in `src/world/impl/layout.c`. What is still different:

| Game | Here |
| --- | --- |
| distances between the places are 27 % shorter | real size. Buildings aren't smaller, so towns have fewer houses |
| the castle of Schwarzenberg has its real size, so the rows of houses in the northeast of the town are shorter | the castle is smaller compared to the town |
| the yards of the farms, the storey of logs on the church in Markersbach | nothing is known about them |
| a weir and a ditch only at Hammer Erla, no ponds | pond of the monastery, ditches at the mills and the other iron works |
| the weir in Erla is made of logs, like the one in Markersbach in 1530 [K]. Its place, the heaps of slag, the coal shed and the houses of the workers are made up | not known |
| stacks and bundles of firewood in the forest, stumps with new shoots | not known, an **assumption** |
| no fenced ways for the cattle | each village had one |
| no stone house in Breitenbrunn | first mentioned in 1536, so maybe too late |
| no chapel in Hermannsdorf | destroyed in 1429, the place isn't known |
| no mines at Graul, Emmler, Knochen and Pöhla | no date, too late, or the place isn't known |
| no hammers in Markersbach and Tännicht | around 1500, and the places are unsure |
| no terraces in the monastery | on a slope with terraces |

## Sources

The pictures `docs/images/old-*.jpg`: the drawings are in the public domain. The map `old-map-schwarzenberg-1790.jpg` is
a cropped and rotated part of [M], and has the same license: SLUB Dresden / Deutsche Fotothek,
[CC BY-SA 4.0](https://creativecommons.org/licenses/by-sa/4.0/).
The picture `old-hammer-markersbach-1530.jpg` is a part of figure 8 in [K] (original in the Sächsisches
Hauptstaatsarchiv Dresden), [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/).
`old-mines-annaberg-1522.jpg` and `old-brewer-1425.jpg` are also in the public domain:
<https://commons.wikimedia.org/wiki/File:Annaberger-Bergaltar_middle_section.jpg> and
https://commons.wikimedia.org/wiki/File:Mendel_I_020_v.jpg (Stadtbibliothek Nürnberg, Amb. 317.2°).

The photos `docs/images/photo-*.jpg` are from Wikimedia Commons and were scaled down:

- `photo-gruenhain-fuchsturm.jpg` and `photo-gruenhain-wall.jpg`: Devilsanddust, 2006,
  [CC BY-SA 2.0 DE](https://creativecommons.org/licenses/by-sa/2.0/de/):
  <https://commons.wikimedia.org/wiki/File:Grünhain_Fuchsturm.jpg>,
  <https://commons.wikimedia.org/wiki/File:Grünhain_Klostermauer.jpg>
- `photo-bridge-schwarzenberg.jpg`: Aagnverglaser, 2021,
  [CC BY-SA 4.0](https://creativecommons.org/licenses/by-sa/4.0/):
  <https://commons.wikimedia.org/wiki/File:Steinbrücke_Alte_Annaberger_Straße_(Schwarzenberg)_(2).jpg>
- `photo-totenstein.jpg`: Aagnverglaser, 2021,
  [CC BY-SA 4.0](https://creativecommons.org/licenses/by-sa/4.0/):
  <https://commons.wikimedia.org/wiki/File:Totenstein_(Schwarzenberg)_(2).jpg>
- `photo-ottenstein.jpg` and `photo-schwarzwasser.jpg`: Aagnverglaser, 2020,
  [CC BY-SA 4.0](https://creativecommons.org/licenses/by-sa/4.0/):
  <https://commons.wikimedia.org/wiki/File:Ottenstein_(Schwarzenberg)_(1).jpg>,
  <https://commons.wikimedia.org/wiki/File:Schwarzwasser_bei_der_Hammerbrücke_(Schwarzenberg).jpg>
- `photo-wildenau.jpg` and `photo-meadow.jpg`: Aagnverglaser, 2024,
  [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/):
  <https://commons.wikimedia.org/wiki/File:Blick_vom_Häuersteig_(Wildenau)_nach_Schwarzenberg_(3).jpg>,
  <https://commons.wikimedia.org/wiki/File:Wiese_beim_Kraußturm_in_Wildenau_(Schwarzenberg)_(2).jpg>
- `photo-forest.jpg`: Kora27, 2019, darkened,
  [CC BY-SA 4.0](https://creativecommons.org/licenses/by-sa/4.0/):
  <https://commons.wikimedia.org/wiki/File:Auf_dem_Weg_in_Richtung_Oberer_Reichenbachstolln_2H1A6793WI.jpg>
- `photo-oswaldbach.jpg`: HsBerlin01, 2015, cropped,
  [CC BY-SA 4.0](https://creativecommons.org/licenses/by-sa/4.0/):
  <https://commons.wikimedia.org/wiki/File:Oswaldbach_2.jpg>
- `photo-scheibenberg-basalt.jpg` and `photo-fichtelberg.jpg`: Harke, 2010,
  [CC BY-SA 3.0](https://creativecommons.org/licenses/by-sa/3.0/):
  <https://commons.wikimedia.org/wiki/File:Scheibenberg_Basaltsäulen.jpg>,
  <https://commons.wikimedia.org/wiki/File:Scheibenberg_Blick_zum_Fichtelberg.jpg>
- `photo-castle-schwarzenberg.jpg`: Devilsanddust, 2009, cropped,
  [CC BY-SA 3.0](https://creativecommons.org/licenses/by-sa/3.0/):
  <https://commons.wikimedia.org/wiki/File:Kirche_und_schloss_schwarzenberg.jpg>
- `photo-hundsmarter.jpg` and `photo-lower-basin.jpg`: G.Wansorra, 2019, the second one cropped,
  [CC BY-SA 4.0](https://creativecommons.org/licenses/by-sa/4.0/):
  <https://commons.wikimedia.org/wiki/File:Markersbach_Oberbecken_Luftbild.jpg>,
  <https://commons.wikimedia.org/wiki/File:Markersbach_Unterbecken.jpg>

`page-relief-gruenhain.jpg`, `page-relief-bernsbach.jpg`, `page-relief-fuerstenberg.jpg` and
`page-relief-breitenbrunn.jpg` are also from the DGM1 of GeoSN
([dl-de/by-2-0](https://www.govdata.de/dl-de/by-2-0)), drawn with light from the northwest, and darker where the sky is
partly hidden, so that pits are easy to see. The red lines in the first one are an own tracing after [Ex].
`page-monastery.jpg` shows the same part as the first one, with `x=-636.3 z=-3893.2 yaw=0 pitch=-89.9 fly=190`.

`page-relief-survey.jpg` and `page-relief.jpg` show the pumped-storage plant as a shaded relief, E 347400 to 351333, N
5596550 to 5599500: the DGM1 of GeoSN ([dl-de/by-2-0](https://www.govdata.de/dl-de/by-2-0)), smoothed to about the
resolution of the game, and `data/height.bin`. Both have the same light and colors. The red outlines are the
water of the two basins in the DGM1, the upper one with its ring dam (1, 2), and the terraces of the power station (3),
which were traced by eye.

`old-map-markersbach-1936.jpg` shows the same area on the "Messtischblatt" 5443 of 1936 (© GeoSN,
[dl-de/by-2-0](https://www.govdata.de/dl-de/by-2-0)), and `old-map-hundsmarter-1936.jpg` the summit, E 348375 to 349375,
N 5596810 to 5597560. `page-contours.jpg` and `page-contours-hundsmarter.jpg` are the same with the lines from
`tools/markersbach.txt`, see "The plant in Markersbach" in [world.md](world.md).

`old-castle-1824.jpg` is a detail of a print by Anton Krüger, Dresden, after the fire of 1824. It's in the public domain:
<https://commons.wikimedia.org/wiki/File:Schwarzenberg_1824.jpg>

### Viewpoints of the pictures

Some pictures on the web page show the same view as a photo or drawing. The camera was calculated with a least squares
fit from points which are visible in both, then a second time in the coordinates of the game, because distances and
heights have different scales there. The field of view is set with `fov=` (default: 62 degrees). The complete args of
all pictures are in [screenshots.md](screenshots.md), here are the ones with a calculated camera.

| Picture | Real camera | View in the game |
| --- | --- | --- |
| `page-hundsmarter.jpg` | 348.431 5600.510, 1324 m high, 58.9 mm lens | `x=1814 z=-89 yaw=171.56 pitch=-7.4 fly=595 fov=13.4` |
| `page-lower-basin.jpg` | 346.493 5601.764, 1319 m high | `x=1854 z=-6 yaw=130.39 pitch=-9.1 fly=238 fov=13.4` |
| `page-schwarzenberg.jpg` | drawing [D] | `x=-2320 z=-662 yaw=132.8 pitch=-9.9 fly=21 fov=63.3` |
| `page-gruenhain.jpg` | drawing [D] | `x=-907 z=-3680 yaw=12.3 pitch=-6.8 fly=5 fov=71.9` |
| `page-map.jpg` | same part as `old-map-schwarzenberg-1790.jpg` | `x=-2104 z=-509 map=1.39` |

- The two photos were probably taken on the same flight. The lens and the time (5 September 2019,
  15:37) are only known for the first one. In both, the camera of the game is closer, otherwise the trees are too small.
- For these two, trees were drawn up to 6 km instead of 2.1 km, because the narrow field of view shows places which are
  farther away. This needs changes in the code, see [screenshots.md](screenshots.md).
- The red lines are from the DGM1, projected into the same view: the crest of the upper ring dam, and the visible part
  of the lower lake at 558.4 m. In the photo, the water is about 10 m lower.
- Dilich moved things a bit: with the best viewpoint, the town hall is 90 pixels and the castle 50 pixels away from its
  place in the drawing of Schwarzenberg (1280 pixels wide). In Grünhain, most points are less than 10 pixels away.

The plans in [F] and [BE] aren't copied here, because it's not clear if they are free.

Maps and pictures:

- [M] Meilenblätter von Sachsen, Berlin copy, 1789 to 1791, 1:12000. SLUB Dresden / Deutsche Fotothek, Virtuelles
  Kartenforum, CC BY-SA 4.0: https://www.deutschefotothek.de/documents/obj/70301497,
  https://kartenforum.slub-dresden.de. Sheets df_dk_0002223, 2224, 2248 to 2251, 2269 to 2271
- [R] Hillshade map of GeoSN (WMS, layer `relief`): https://geodienste.sachsen.de/wms_geosn_hoehe/guest
- [O] © OpenStreetMap contributors, ODbL: https://www.openstreetmap.org/copyright. Salt road as a hiking route:
  https://www.openstreetmap.org/relation/939291
- [St] Town map of Schwarzenberg with descriptions of the Ottenstein and Totenstein:
  https://m.unser-stadtplan.de/stadtplan/schwarzenberg/kartenstartpunkt/stadtplan-schwarzenberg.map
- [Na] Management plan for the Schwarzwasser valley: https://www.natura2000.sachsen.de/download/ffh/279_MaP_KF_T.pdf
- [D] Wilhelm Dilich, drawings of Schwarzenberg and Grünhain, 1626 to 1629. In [S8], and Schwarzenberg also on Wikimedia
  Commons: https://commons.wikimedia.org/wiki/File:Schwarzenberg_Dilich.jpg
- [Ma] Drawing of Markersbach, about 1535, Sächsisches Hauptstaatsarchiv Dresden, 12884 Karten und Risse, Schr. 1 F. 3
  Nr. 1: https://commons.wikimedia.org/wiki/File:Ortskern_Markersbach1535.jpg

Buildings:

- [S8] R. Steche, Beschreibende Darstellung der älteren Bau- und Kunstdenkmäler des Königreichs Sachsen, vol. 8,
  Schwarzenberg, 1887: https://archive.org/details/pbc.gda.pl.503382_8_Die_Bau_und_Kunstdenkmaler_1887
- [S4] The same, vol. 4, Annaberg, 1885, p. 68 to 70 (Elterlein, with Dilich's drawing):
  https://archive.org/details/pbc.gda.pl.503382_4_Die_Baund_Kunstdenkmaler_des_1885
- [C] Schwarzenberg castle: https://www.schlossschwarzenberg.de/historie/
- [B] Burgenwelt:
  https://www.burgenwelt.org/deutschland/schwarzenberg_lk-erz/burgenwelt-schwarzenberg_lk-erz-deutschland.pdf
- [Bb] Report about the excavation in Schwarzenberg castle, 2014:
  https://www.burgerbe.de/2014/01/15/mittelalterliche-funde-auf-schloss-schwarzenberg/
- [Ex] Eine Stadt in der Stadt, Revitalisierung Kloster Grünhain, with a plan of all excavations on page 7:
  https://zukunft-westerzgebirge.eu/fileadmin/Dokumente/Inspirieren/Baukultur/Kloster_Gruenhain.pdf
- More about the monastery: https://www.cistopedia.org/index.php?id=11195 and
  https://www.alleburgen.de/bd.php?id=36872
- [Az] TU Chemnitz, building history of Altzella:
  https://www.tu-chemnitz.de/monsax/kloester/altzella_zis/altz_baugeschichte.html
- [Bg] About the right to brew in Schlettau, 1930: https://www.alt-erz.de/die-ehemalige-braugerechtigkeit-schlettaus/
- [Ch] About the brewery in Chorin: https://journals.ub.uni-heidelberg.de/index.php/mitt-dgamn/article/view/17696/11509
- [Fr] Freiberger Altertumsverein, MFA 89:
  https://www.freiberger-altertumsverein.de/images/stories/fav/Hefte-neu/PDF/MFA89.pdf
- [Go] M. L. Gothein, History of Garden Art, plans of monastery gardens:
  https://www.gardenvisit.com/history_theory/library_online_ebooks/ml_gothein_history_garden_art_design/monastery_garden_plans
- [Ho] Hop gardens in Aalen: https://www.aalen.de/sixcms/media.php/166/Hopfeng%C3%A4rten%20in%20Aalen.pdf
- [Mi] K. Mittag about the Grünhain monastery, 2020:
  https://www.tu-chemnitz.de/phil/iesg/professuren/gdma/geschichtskalender/files/CGK_Juni2020_Mittag_Kloster.pdf

Towns and villages:

- [F] W. Fröbe, Herrschaft und Stadt Schwarzenberg bis zum 16. Jahrhundert, 1930 to 1937, the most important book about
  the town: https://digital.slub-dresden.de/werkansicht/dlf/402249/1/. Text recognition of the scans, only the parts
  about the town, castle, villages, hammers, roads and forest were read. Most of its documents are from the 16th
  century.
- [Hv] Historisches Ortsverzeichnis von Sachsen, Institut für Sächsische Geschichte und Volkskunde: https://hov.isgv.de,
  for instance https://hov.isgv.de/21087 (Wildenau) and https://hov.isgv.de/21069 (Obersachsenfeld)
- [Bt] Tin mine of Breitenbrunn in 1380: https://de.wikipedia.org/wiki/Breitenbrunn/Erzgeb.
- [Sf] Sachsenfeld and its manor: https://de.wikipedia.org/wiki/Sachsenfeld and
  https://www.schwarzenberg.de/de/stadtteile-ortschaften/rittergut-sachsenfeld.html
- [W] German Wikipedia, the articles about each place and church, Herrschaft Schwarzenberg, Kloster Grünhain and Schloss
  Schwarzenberg: <https://de.wikipedia.org/wiki/Schwarzenberg/Erzgeb.>
- [Kö] J. A. E. Köhler, Sagenbuch des Erzgebirges, 1886, the numbers are the ones of the legends:
  https://www.gutenberg.org/ebooks/53292
- Richter and Frank: https://www-user.tu-chemnitz.de/~fna/20richter-frank.pdf
- [Go] G. Goldhahn about Crandorf and Erla, 1989: https://slub.qucosa.de/api/qucosa%3A5794/attachment/ATT-0/
- [Li] http://www.natur-im-erzgebirge.de/Schwarzenberg.html
- [Wf] <https://de.wikipedia.org/wiki/Weiße_Frau_(Erzgebirge)>

Houses:

- [Bd] K. Bedal, Bauernhäuser (Spätmittelalter), Historisches Lexikon Bayerns:
  <https://www.historisches-lexikon-bayerns.de/Lexikon/Bauernhäuser_(Spätmittelalter)>
- [Pe] Plague painting of Großrückerswalde, 1583: https://www.deutschefotothek.de/documents/obj/33036300. Described in
  Der Holznagel 1/2024, p. 19: https://www.igbauernhaus.de/de-wAssets/docs/Holznagel/Ausgaben/2024_01_web.pdf
- [We] <https://de.wikipedia.org/wiki/Wehrgangkirche_Großrückerswalde>
- [Um] https://de.wikipedia.org/wiki/Umgebindehaus
- [Rb] Ratgeber Umgebindehaus, B2 Wände (Lusatia, newer than the Middle Ages):
  https://www.stiftung-umgebindehaus.de/uploads/Erhalt/Ratgeber/b_baukonstruktion_b2_waende_teil_1.2999.pdf
- [Bu] H. G. Leistikow in Burgen und Schlösser 1962/1 (Burg Prozelten) and 1964/1 (Rothenburg). **Only the summary of a
  search was read**, the server doesn't allow automatic access:
  https://journals.ub.uni-heidelberg.de/index.php/bus/article/download/41166/34824/132329 and
  https://journals.ub.uni-heidelberg.de/index.php/bus/article/download/41240/34896/132624
- [Tr] Dry stone walls, leaflet of Saxony:
  https://www.smul-foerderung.sachsen.de/download/20240430_MB_A.1_Trockenmauern.pdf
- [Os] "Steinrücken": https://osterzgebirge.org/wp-content/uploads/2025/01/Faltblatt-Lauenstein.pdf
- [Ec] K. Eckstein about mining settlements, Der Anschnitt 46, 1994:
  https://www.bergbaumuseum.de/fileadmin/forschung/zeitschriften/der-anschnitt/1994/1994-04-05/anschnitt-4-5-1994-eckstein-erzgebirge.pdf
- [Te] Tetzelhaus in Pirna: http://www.tetzelhaus.de/index.php?id=baugeschichte
- [Fr] Archaeology in Freiberg: https://www.archaeologie.sachsen.de/download/II_23_fg_01.pdf

Fields and rocks:

- [G] Parcels and relief of GeoSN, dl-de/by-2-0: https://geodienste.sachsen.de/wms_geosn_flurstuecke/guest and
  https://geodienste.sachsen.de/wms_geosn_hoehe/guest
- [Kr] Kreisel, 1974, about forms of villages: https://gh.copernicus.org/articles/29/97/1974/gh-29-97-1974.pdf
- [Sb] Signs of the geological path on the Scheibenberg:
  https://www.geologie.sachsen.de/download/Scheibenberg_Lehrpfadtafeln.pdf and
  https://www.geologie.sachsen.de/download/Scheibenberg_Schautafeln.pdf. Photos: Wikimedia Commons, "Orgelpfeifen am
  Scheibenberg"

Mining and iron:

- [E] https://www.montanregion-erzgebirge.de/welterbe/schwarzenberg/bergbaulandschaft-rother-berg/rother-berg.html
- [Wk] https://weltkulturerbereise.de/bergbaugebiet-schwarzenberg/
- [H] W. Schwabenicky about medieval mining: https://www-user.tu-chemnitz.de/~fna/21schwabenicky.pdf
- [Bl] M. Blechschmidt, 600 Jahre Eisen in Erla: https://d-nb.info/1075858453/34
- [Fb] About the mine at the Fürstenberg: https://www.beierfeld.de/de/tourismus/sehenswertes/schaubergwerk and
  https://www.mineralienatlas.de/?l=9098
- [Wi] Wismut: https://de.wikipedia.org/wiki/Wismut_(Unternehmen), https://de.wikipedia.org/wiki/Wismut_Objekt_08 and
  https://de.wikipedia.org/wiki/Liste_der_Sch%C3%A4chte_des_Bergbauunternehmens_Wismut (depth of the shaft)
- [Ws] Saxon Academy of Sciences about Wismut "Objekt 09", which lists Katharina as "Schacht 41" and mentions the work in
  old mines: https://wismut.saw-leipzig.de/api/de/institutionen/sdag_wismut/objekt_09
- [La] Map of old mines, Landesamt für Archäologie Sachsen:
  https://www.archaeologie.sachsen.de/download/LfA-Sachsen_Bergbaustandorte.pdf
- [Mr] Marmor im Erzgebirge, Bergbaumonographie 16:
  https://publikationen.sachsen.de/bdb/artikel/12187/documents/12542
- [BE] I. Burghardt and R. Elburg, Bergbauliche Unternehmungen des Zisterzienserklosters Grünhain (Erzgebirge) im 13.
  und 14. Jahrhundert, ArchaeoMontan 2014 (Arbeits- und Forschungsberichte zur sächsischen Bodendenkmalpflege, Beiheft
  29), p. 267 and following. Positions were measured in its maps
- [K] K. Kaiser et al., Colluvial sediments originating from past land-use activities in the Erzgebirge Mountains, 2021:
  https://doi.org/10.1007/s12520-021-01469-z. The sites are outside of the game, but figure 8 has old pictures
- [Ch] Mine St. Christoph: https://besucherbergwerk-sankt-christoph.de/bergbaugeschichte/
- [Fz] R. Fritzsch about the Roter Berg, 1989: https://slub.qucosa.de/api/qucosa%3A5795/attachment/ATT-0/
- [Ka] K. Kaiser et al., 2023: https://egqsj.copernicus.org/articles/72/127/2023/
- [To] J. F. Tolksdorf et al., 2020: https://doi.org/10.1007/s10113-020-01638-1
- [Il] L. Iles, 2016: https://eprints.whiterose.ac.uk/103012/3/ILES%20JAMT%20Reviewed%20Sept%202015.pdf
- [Ko] Charcoal kilns, LfUG Sachsen, Merkblatt 15, 2000: https://publikationen.sachsen.de/bdb/artikel/13520/documents/19495

Churches, gardens, courts:

- [Ws] P. Weßels about graveyards in East Frisia, 2019:
  https://bibliothek.ostfriesischelandschaft.de/wp-content/uploads/sites/3/dateiarchiv/12382/EJB-2019-02-Wessels.pdf
- [Sp] C. Spannhoff, Kirchhof:
  https://www.uni-muenster.de/Staedtegeschichte/istg_digital/EinfuehrungStaedtegeschichte/Kirchhof.html
- [Fi] N. Fischer, Vom Gottesacker zum Krematorium: https://webdoc.gwdg.de/ebook/d/1999/fischer/Kap-1.pdf
- [Al] Excavation of the graveyard in Aldingen: https://d-nb.info/1162626410/34
- [Ba] H. Becker, Der Bauerngarten, 2005:
  https://fgg-erlangen.de/fgg/ojs/index.php/mfgg/article/download/64/51/219
- [Ob] Orchards in the Ore Mountains, Naturschutzzentrum Erzgebirge, 2012:
  https://www.naturschutzzentrum-erzgebirge.de/assets/downloads/5ae98d6f/streuobstbroschuere-2012-endversion-klein.pdf
- [Ga] <https://de.wikipedia.org/wiki/Galgenberg_(Schwarzenberg)>, its source is Werte der deutschen Heimat 20, 78
- [Gl] <https://de.wikipedia.org/wiki/Galgen>, and the gallows of Schwäbisch Hall with three pillars:
  https://ratsinfo.schwaebischhall.de/img_auth.php/0/07/Galgenberg.pdf

Mining academy (now TU Bergakademie) Freiberg:

- [Be] R. Beck, Über die Erzlager der Umgebung von Schwarzenberg, Jahrbuch für das Berg- und Hüttenwesen im Königreich
  Sachsen, 1902: https://opac.geologie.ac.at/ais312/dokumente/Beck_1902_Erzlager_Schwarzenberg_Erzgebirge.pdf
- [Me] S. Menzel, Das Eisengewerbe der Oberlausitz, dissertation, 2008:
  https://tubaf.qucosa.de/api/qucosa%3A22633/attachment/ATT-0/

Roads:

- [P] https://de.wikipedia.org/wiki/Erzgebirgspässe
- [Si] Siegert, Die Pässe des Erzgebirges, 1926: https://www.alt-erz.de/die-paesse-des-erzgebirges-3/
- [L] Salt road: https://www.stadt-loessnitz.de/de/wandern/historische-salzstrasse.html

Not read, because they aren't online, or the server doesn't allow automatic access. These would be the next
step for open questions:

- M. Ruttkowski, Altstraßen im Erzgebirge, Arbeits- und Forschungsberichte zur sächsischen Bodendenkmalpflege 44,
  2002
- S. Ruf about the excavations in the Grünhain monastery, Arbeits- und Forschungsberichte zur sächsischen
  Bodendenkmalpflege 46, 2004, p. 325 to 389
- V. Geupel, Burg Schwarzenberg im Mittelalter, Sächsische Heimatblätter 59/3, 2013, p. 246 to 252. In the same issue,
  p. 253 to 261: Y. Hoffmann and K.-U. Heußner about the church in Raschau and the first farmers
- K. Richter about the hammers in the Mittweida valley, in: Das Erzgebirge im 16. Jahrhundert, 2013
- Bergbaumonographie 8, Pöhla-Globenstein, by Hösel
- documents of the mining office Schwarzenberg: Bergarchiv Freiberg, 40052 Bergamt Schwarzenberg
