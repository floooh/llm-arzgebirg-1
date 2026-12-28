// LLM maintained
#include <string.h>
#include "app/guide.h"
#include "base/common.h"

// Only facts from docs/spec/places.md and docs/spec/history.md, stories always start with "Legend:". The font of the
// map only has letters, digits and a few other characters, see font.c.
typedef struct { const char *name, *text; } entry_t;

static const entry_t places[] = {
    { "Schwarzenberg",
        "A town since 1282 at the latest, on a flat rock with the river on three sides. Around 1500, about 48 "
        "burghers lived here with their families. It looked more like a village: wooden houses with roofs of "
        "shingles or straw, streets of rock and mud, and dung heaps in front of the doors. The town burnt in 1430, "
        "and four more times until 1824." },
    { "Elterlein",
        "First mentioned in 1406, a town since 1483 at the latest. The salt road from Halle to Prague goes through "
        "its long market. There was no town wall, only fences. Legend: travellers prayed here at a small altar in "
        "the wild forest, an \"Altärlein\". This became the name of the town." },
    { "Grünhain",
        "Called a small town in 1267, with town rights since 1356. The salt road went through its long market "
        "street until 1534. The town burnt down in 1429 and again in 1553. Legend: the name comes from a green "
        "grove where the Sorbs had put up their idols." },
    { "Kloster Grünhain",
        "Cistercian monks founded this monastery in 1235 or 1236. Its church was about 80 m long. The Hussites "
        "looted it in 1429, by 1460 it had recovered, and in 1536 it was closed. Most of the high wall still "
        "exists. Legend: in 1657, a miner dug for a treasure in the church for six days and nights, but it only "
        "sank deeper." },
    { "Raschau",
        "An old village, here since about 1200, with a mill since 1240 and 30 farms in 1531. Legend: in 1471, the "
        "monk Peter Rosenkranz had a vision of rich iron ore in the ground of Raschau. It was soon found." },
    { "Mittweida",
        "A hamlet between Raschau and Markersbach. Legend: on the old market road north of here, a funeral "
        "procession passes at midnight, with lovely songs high up in the air. Who listens gets lost, and only "
        "finds the way again after turning a piece of clothing inside out." },
    { "Markersbach",
        "Here since 1240. In 1548, 21 farmers and 16 cottagers lived in the village. The monks of Grünhain made "
        "pilgrimages to its church, so it had special rights and was called \"Märktlein\", the little market. A "
        "drawing from about 1535 shows the church, the large mill and wooden fences." },
    { "Unterscheibe",
        "Known since 1402, together with Oberscheibe. The town of Scheibenberg is missing, because it was only "
        "founded in 1522. But there was already a mine at the mountain in 1478." },
    { "Oberscheibe",
        "Known since 1402, together with Unterscheibe. The town of Scheibenberg is missing, because it was only "
        "founded in 1522. But there was already a mine at the mountain in 1478." },
    { "Grünstädtel",
        "Known since 1460, two small places with a chapel. Later, pilgrims came from Annaberg to its picture of "
        "Saint Anne. Legend: the village had its own yearly market and was called \"Städtel\", little town. The "
        "houses towards Pöhla were \"die Grün\", and both became one name." },
    { "Wildenau",
        "Here since 1240, owned by the monastery in Grünhain. Legend: a whirlpool in the Pöhlwasser, the "
        "Grundtümpel, is full of ghosts. At night it leads people astray, and in the morning they find themselves "
        "sitting beside the water." },
    { "Sachsenfeld",
        "A village with a manor, on the way from Schwarzenberg to Bernsbach. Legend: will-o'-the-wisps and fiery "
        "dragons were often seen in the air between here, Schwarzenberg and Wildenau." },
    { "Beierfeld",
        "Here since 1230, with a church from the same time where pilgrims came to pray. The village lived from its "
        "fields, but there were also mines nearby: silver was first mentioned in 1480." },
    { "Bernsbach",
        "Here since 1240, but without a church until 1681. The old pits in the east are very probably from the "
        "Middle Ages. Legend: a rider without a head was often seen on the road to Beierfeld." },
    { "Lauter",
        "Here since the end of the 12th century, on the road from Schneeberg to Schwarzenberg. Legend: before "
        "Christmas 1695, a goblin moved into the tavern. It scratched and knocked every night, and didn't let the "
        "children sleep." },
    { "Bermsgrün",
        "Known since 1448, with farms in two rows. Legend: a woman found neat little heaps of bark in the forest, "
        "and took some home as a toy for her children. There, the bark had become coins. She ran back for the "
        "rest, but it was gone." },
    { "Pöhla",
        "Known since 1406, with mines. The houses are a cluster and not a row, two of the farms were large in "
        "1495. Legend: at midnight, a ghostly funeral passes through the forest below the village. Nobody who "
        "meets it can move, except with a burning cigar. This is no help in 1450." },
    { "Breitenbrunn",
        "Known since 1380, at first with only 10 families, high up in the forest. They were looking for tin: in "
        "1413 there was a place to wash the ore, and a smelter. By 1533, the village had 25 farms." },
    { "Schwarzbach",
        "Here since 1240, burnt in 1322 and built again. Farms in a row, each with a long strip of land up the "
        "slope. The parcels of today still have the same shape." },
    { "Hermannsdorf",
        "From the 13th century, two rows with 20 farms at first. The Hussites destroyed its chapel in 1429. "
        "Legend: the name comes from the nobleman Hermann. His three sons founded the villages Sehma, Walthersdorf "
        "and Konradsdorf." },
    { "Altes Vorwerk",
        "The farm of the castle, much larger than the farms in the villages: more than 30 hectares, mostly with "
        "oats, and meadows at the river." },
    { "Wüstung Crandorf",
        "A lost village: there was one farm in 1380, none in 1464, and the land was empty in 1517. Then 13 farmers "
        "started again before 1531. Legend: refugees of the Hussite wars lived here as charcoal burners. Their low "
        "huts, the \"Kohl-Cram\", gave the village its name." },
    { "Hammer Erla",
        "Iron works since 1380, with an orchard, meadows and fields. Water wheels move the bellows and the heavy "
        "hammer. The ore probably came from the Roter Berg, just over the hill. Iron has been made in Erla for 600 "
        "years." },
    { "Raschauer Hammer",
        "Iron works since 1401. From about 1402 until 1475, they belonged to the monastery in Grünhain. Nobody "
        "knows the exact place, this one is a guess." },
    { "Schmelzhütte am Glasberg",
        "A smelter for silver and lead, from the middle of the 15th century. It was found and excavated by "
        "archaeologists where the salt road crosses the brook, and was probably owned by the monastery. Legend: "
        "near the hammer of the abbot, the ghost of a monk throws drunken people into the water." },
    { "Zeche Roter Berg",
        "The \"red mountain\" is the most important iron mine around here, since the 13th century. Small groups of "
        "miners work on their own in open pits, between heaps of red stone. A path leads the ore down to Hammer "
        "Erla." },
    { "Zeche Fürstenberg",
        "The monastery worked here from 1471 on, probably for marble and lime. How old the pits are isn't known." },
    { "Zechen bei Bernsbach",
        "A row of old pits. They are clearly older than 1600, and very probably from the Middle Ages. Mines were "
        "small: a shaft, a heap of stones, and a hut of boards on top." },
    { "Scheibenberg",
        "The rest of a lava flow, with columns of basalt which are called organ pipes. Legend: the dwarf king "
        "Oronomossan lives in a hole in this mountain. On a cold winter day, a poor girl carried him home in her "
        "basket. He was terribly heavy, and when she looked inside, she only found a lump of pure silver." },
    { "Spiegelwald",
        "Once called \"Spähwald\", the forest of the lookout: maybe the roads to Bohemia were guarded from here "
        "around 1200. Legend: the Sorbs came to this mountain to pray to their gods. The first tower for visitors "
        "was opened in 1881, by the king of Saxony." },
    { "Hoher Hahn",
        "The \"high rooster\" above Bermsgrün, with a wide view. In other names of the mountains, \"Hahn\" is an "
        "old word for a grove. Some people thought that these were holy places, but this is very doubtful." },
    { "Hohe Henne",
        "The \"high hen\", right beside the Hoher Hahn, the \"high rooster\". Around here, the forest is mostly "
        "fir and spruce. Charcoal burners and cattle have probably destroyed the beeches." },
    { "Morgenleithe",
        "\"Leite\" is a slope, and \"Morgen\" is the east where the sun rises: the eastern side of this mountain "
        "is very steep. It has two summits, and a tower since 1922." },
    { "Großer Hemmberg",
        "The high south was the last large closed forest, while the villages had already cut wide gaps for cattle, "
        "charcoal, resin and timber." },
    { "Ochsenkopf",
        "The \"head of the ox\", deep in the forest. The village below it, Rittersgrün, doesn't exist yet: the "
        "first house was built in 1534 or 1535." },
    { "Schatzenstein",
        "The river Zwönitz has its springs on this mountain, and it has cliffs up to 10 m high. Legend: travelling "
        "people had their camp in the forest and shared their treasures at this rock, the \"Schätze\". This is "
        "where the name comes from." },
    { "Katzenstein",
        "The \"rock of the cat\", in the high forest of fir, spruce and beech. In the forests of Schwarzenberg, "
        "resin was scraped from the trees for more than 100 years." },
};

static const entry_t churches[] = {
    { "Schwarzenberg",
        "The old church at the lower market, with a steep roof, a small turret, and a graveyard beside it. It "
        "burnt in 1649. The large church which is there today was built beside the castle, from 1690 to 1699." },
    { "Grünhain",
        "Saint Nicholas. A drawing from 1627 shows it with a tower in the west and tall windows. The church of "
        "today is from 1812." },
    { "Elterlein",
        "Saint Lawrence, in a round churchyard at the edge of the hill. The portal in the south is from about 1500." },
    { "Raschau",
        "A Romanesque church from 1206, only 12 m long and 10 m wide, with a round apse for the altar. The larger "
        "choir was added around 1500." },
    { "Markersbach",
        "Saint Barbara, one of the oldest churches in the mountains. The choir with its vault is from the second "
        "half of the 15th century. A drawing from about 1535 shows white walls, a pointed turret, and a stone wall "
        "with a gate house." },
    { "Beierfeld",
        "Built around 1220 to 1230, long and narrow. Pilgrims came here to pray. It was changed in 1607." },
    { "Lauter",
        "A small church since about 1250. It was replaced by a new one in 1628." },
    { "Grünstädtel",
        "A chapel, mentioned in 1460. The church of today is from 1723." },
    { "Breitenbrunn",
        "Only a chapel. The village got its church in the second half of the 16th century." },
};

static const entry_t rocks[] = {
    { "Ottenstein",
        "Legend: the count Otto von Siebeneichen wanted to marry the daughter of a knight in the castle. When she "
        "died, he lived on this rock as a hermit until his end. Others say that the name comes from one of the "
        "emperors called Otto." },
    { "Totenstein",
        "The \"rock of the dead\". Legend: the knight Georg fled from a dragon and tried to jump from here to the "
        "Ottenstein, on the other side of the valley. He fell into the Schwarzwasser and died." },
    { "Teufelstein",
        "The \"rock of the devil\". Legend: a monk from Grünhain met an army here, and gambled away the "
        "candlestick of his monastery. The abbot came along and cursed them all. With a clap of thunder, the monk "
        "and the soldiers turned to stone." },
    { "Turban",
        "One of three high rocks in the forest, together with Schiefer Zahn and Felsglocke. They are 20 to 25 m "
        "high." },
    { "Schiefer Zahn",
        "The \"crooked tooth\", one of three high rocks in the forest, together with Turban and Felsglocke. They "
        "are 20 to 25 m high." },
    { "Felsglocke",
        "The \"bell of rock\", one of three high rocks in the forest, together with Turban and Schiefer Zahn. They "
        "are 20 to 25 m high." },
    { "Orgelpfeifen",
        "The \"organ pipes\": columns of basalt, most of them with six sides. They formed when a lava flow cooled "
        "down. The high cliff of today is mostly the work of a quarry, which was closed in 1936." },
};

static const char* find(const entry_t* entries, int num, const char* name) {
    for (int i = 0; i < num; i++) {
        if (0 == strcmp(entries[i].name, name)) {
            return entries[i].text;
        }
    }
    return 0;
}

const char* guide_place(const char* name) {
    return find(places, COUNTOF(places), name);
}

const char* guide_church(const char* place) {
    return find(churches, COUNTOF(churches), place);
}

const char* guide_castle(void) {
    return "The round keep is from the 12th or 13th century. Its walls are 3.4 m thick, the entrance is high above the "
        "ground, and it was only 17.5 m high, two storeys lower than today. A wooden drawbridge leads over a ditch in "
        "the rock. The onion dome and the large windows came later, around 1555.";
}

const char* guide_rock(const char* name) {
    const char* text = find(rocks, COUNTOF(rocks), name);
    return text ? text : "Like most rocks here, it's a wall in a steep slope, nearly black and covered with moss.";
}
