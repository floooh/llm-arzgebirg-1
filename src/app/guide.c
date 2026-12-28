// LLM maintained
#include <string.h>
#include "app/guide.h"
#include "app/lang.h"
#include "base/common.h"

// Only facts from docs/spec/places.md and docs/spec/history.md, and the same ones in both languages. Stories always
// start with "Legend:" or "Sage:". The font of the map only has letters, digits and a few other characters, see font.c.
typedef struct { const char *name, *en, *de; } entry_t;

static const entry_t places[] = {
    { "Schwarzenberg",
        "A town since 1282 at the latest, on a flat rock with the river on three sides. Around 1500, about 48 "
        "burghers lived here with their families. It looked more like a village: wooden houses with roofs of "
        "shingles or straw, streets of rock and mud, and dung heaps in front of the doors. The town burnt in 1430, "
        "and four more times until 1824.",
        "Spätestens seit 1282 eine Stadt, auf einem flachen Felsen, den der Fluss von drei Seiten umgibt. Um 1500 "
        "lebten hier etwa 48 Bürger mit ihren Familien. Der Ort sah eher wie ein Dorf aus: Holzhäuser mit Dächern "
        "aus Schindeln oder Stroh, Gassen aus Fels und Schlamm, und Misthaufen vor den Türen. Die Stadt brannte "
        "1430 ab, und bis 1824 noch vier weitere Male." },
    { "Elterlein",
        "First mentioned in 1406, a town since 1483 at the latest. The salt road from Halle to Prague goes through "
        "its long market. There was no town wall, only fences. Legend: travellers prayed here at a small altar in "
        "the wild forest, an \"Altärlein\". This became the name of the town.",
        "1406 zum ersten Mal erwähnt, spätestens seit 1483 eine Stadt. Die Salzstraße von Halle nach Prag führt "
        "über den langen Markt. Eine Stadtmauer gab es nie, nur Zäune. Sage: Reisende beteten hier im wilden Wald "
        "an einem kleinen Altar, dem \"Altärlein\". Daraus wurde der Name der Stadt." },
    { "Grünhain",
        "Called a small town in 1267, with town rights since 1356. The salt road went through its long market "
        "street until 1534. The town burnt down in 1429 and again in 1553. Legend: the name comes from a green "
        "grove where the Sorbs had put up their idols.",
        "1267 ein Städtchen genannt, seit 1356 mit Stadtrecht. Bis 1534 führte die Salzstraße durch den langen "
        "Straßenmarkt. Die Stadt brannte 1429 nieder, und 1553 noch einmal. Sage: Der Name kommt von einem grünen "
        "Hain, in dem die Sorben ihre Götzenbilder aufgestellt hatten." },
    { "Kloster Grünhain",
        "Cistercian monks founded this monastery in 1235 or 1236. Its church was about 80 m long. The Hussites "
        "looted it in 1429, by 1460 it had recovered, and in 1536 it was closed. Most of the high wall still "
        "exists. The brewery, the hops, the herbs and the other gardens are only a guess, after the models of "
        "Altzella and St. Gallen. Legend: in 1657, a miner dug for a treasure in the church for six days and "
        "nights, but it only sank deeper.",
        "Zisterzienser gründeten das Kloster 1235 oder 1236. Die Kirche war etwa 80 m lang. 1429 plünderten es die "
        "Hussiten, um 1460 hatte es sich wieder erholt, und 1536 wurde es aufgelöst. Die hohe Mauer steht heute "
        "noch zum größten Teil. Brauhaus, Hopfen, Kräuter und die anderen Gärten sind nur eine Vermutung nach den "
        "Vorbildern Altzella und St. Gallen. Sage: 1657 grub ein Bergmann in der Kirche sechs Tage und Nächte lang "
        "nach einem Schatz, doch der sank nur immer tiefer." },
    { "Raschau",
        "An old village, here since about 1200, with a mill since 1240 and 30 farms in 1531. Legend: in 1471, the "
        "monk Peter Rosenkranz had a vision of rich iron ore in the ground of Raschau. It was soon found.",
        "Ein altes Dorf, seit etwa 1200, mit einer Mühle seit 1240 und 30 Bauernhöfen im Jahr 1531. Sage: 1471 "
        "hatte der Mönch Peter Rosenkranz eine Vision von reichem Eisenerz im Boden von Raschau. Bald darauf wurde "
        "es gefunden." },
    { "Mittweida",
        "A hamlet between Raschau and Markersbach. Legend: on the old market road north of here, a funeral "
        "procession passes at midnight, with lovely songs high up in the air. Who listens gets lost, and only finds "
        "the way again after turning a piece of clothing inside out.",
        "Ein Weiler zwischen Raschau und Markersbach. Sage: Auf der alten Marktstraße nördlich von hier zieht um "
        "Mitternacht ein Leichenzug vorbei, mit lieblichem Gesang hoch in der Luft. Wer zuhört, verirrt sich, und "
        "findet den Weg erst wieder, wenn er ein Kleidungsstück auf links dreht." },
    { "Markersbach",
        "Here since 1240. In 1548, 21 farmers and 16 cottagers lived in the village. The monks of Grünhain made "
        "pilgrimages to its church, so it had special rights and was called \"Märktlein\", the little market. A "
        "drawing from about 1535 shows the church, the large mill and wooden fences.",
        "Seit 1240. Im Jahr 1548 lebten 21 Bauern und 16 Häusler im Dorf. Die Mönche von Grünhain pilgerten zu "
        "seiner Kirche, deshalb hatte es besondere Rechte und hieß auch \"Märktlein\". Eine Zeichnung von etwa 1535 "
        "zeigt die Kirche, die große Mühle und Holzzäune." },
    { "Unterscheibe",
        "Known since 1402, together with Oberscheibe. The town of Scheibenberg is missing, because it was only "
        "founded in 1522. But there was already a mine at the mountain in 1478.",
        "Seit 1402 bekannt, zusammen mit Oberscheibe. Die Stadt Scheibenberg fehlt, denn sie wurde erst 1522 "
        "gegründet. Aber schon 1478 gab es am Berg ein Bergwerk." },
    { "Oberscheibe",
        "Known since 1402, together with Unterscheibe. The town of Scheibenberg is missing, because it was only "
        "founded in 1522. But there was already a mine at the mountain in 1478.",
        "Seit 1402 bekannt, zusammen mit Unterscheibe. Die Stadt Scheibenberg fehlt, denn sie wurde erst 1522 "
        "gegründet. Aber schon 1478 gab es am Berg ein Bergwerk." },
    { "Grünstädtel",
        "Known since 1460, two small places with a chapel. Later, pilgrims came from Annaberg to its picture of "
        "Saint Anne. Legend: the village had its own yearly market and was called \"Städtel\", little town. The "
        "houses towards Pöhla were \"die Grün\", and both became one name.",
        "Seit 1460 bekannt, zwei kleine Orte mit einer Kapelle. Später kamen Pilger aus Annaberg zum Bild der "
        "heiligen Anna. Sage: Das Dorf hatte einen eigenen Jahrmarkt und hieß \"Städtel\". Die Häuser in Richtung "
        "Pöhla waren \"die Grün\", und aus beiden wurde ein Name." },
    { "Wildenau",
        "Here since 1240, owned by the monastery in Grünhain. Legend: a whirlpool in the Pöhlwasser, the "
        "Grundtümpel, is full of ghosts. At night it leads people astray, and in the morning they find themselves "
        "sitting beside the water.",
        "Seit 1240, im Besitz des Klosters Grünhain. Sage: Ein Strudel im Pöhlwasser, der Grundtümpel, ist voller "
        "Geister. Nachts führt er die Leute in die Irre, und am Morgen finden sie sich am Ufer sitzend wieder." },
    { "Sachsenfeld",
        "A village with a manor, on the way from Schwarzenberg to Bernsbach. Legend: will-o'-the-wisps and fiery "
        "dragons were often seen in the air between here, Schwarzenberg and Wildenau.",
        "Ein Dorf mit einem Rittergut, am Weg von Schwarzenberg nach Bernsbach. Sage: Zwischen hier, Schwarzenberg "
        "und Wildenau sah man oft Irrlichter und feurige Drachen in der Luft." },
    { "Beierfeld",
        "Here since 1230, with a church from the same time where pilgrims came to pray. The village lived from its "
        "fields, but there were also mines nearby: silver was first mentioned in 1480.",
        "Seit 1230, mit einer Kirche aus derselben Zeit, zu der Pilger zum Beten kamen. Das Dorf lebte von seinen "
        "Feldern, aber in der Nähe gab es auch Bergwerke: Silber wird 1480 zum ersten Mal erwähnt." },
    { "Bernsbach",
        "Here since 1240, but without a church until 1681. The old pits in the east are very probably from the "
        "Middle Ages. Legend: a rider without a head was often seen on the road to Beierfeld.",
        "Seit 1240, aber bis 1681 ohne Kirche. Die alten Pingen im Osten stammen sehr wahrscheinlich aus dem "
        "Mittelalter. Sage: Auf der Straße nach Beierfeld sah man oft einen Reiter ohne Kopf." },
    { "Lauter",
        "Here since the end of the 12th century, on the road from Schneeberg to Schwarzenberg. Legend: before "
        "Christmas 1695, a goblin moved into the tavern. It scratched and knocked every night, and didn't let the "
        "children sleep.",
        "Seit dem Ende des 12. Jahrhunderts, an der Straße von Schneeberg nach Schwarzenberg. Sage: Vor Weihnachten "
        "1695 zog ein Kobold im Wirtshaus ein. Er kratzte und klopfte jede Nacht und ließ die Kinder nicht schlafen." },
    { "Bermsgrün",
        "Known since 1448, with farms in two rows. Legend: a woman found neat little heaps of bark in the forest, "
        "and took some home as a toy for her children. There, the bark had become coins. She ran back for the rest, "
        "but it was gone.",
        "Seit 1448 bekannt, mit Höfen in zwei Reihen. Sage: Eine Frau fand im Wald hübsche kleine Häufchen aus "
        "Rinde und nahm einige als Spielzeug für ihre Kinder mit. Zu Hause war die Rinde zu Münzen geworden. Sie "
        "lief zurück, um den Rest zu holen, doch der war verschwunden." },
    { "Pöhla",
        "Known since 1406, with mines. The houses are a cluster and not a row, two of the farms were large in 1495. "
        "Legend: at midnight, a ghostly funeral passes through the forest below the village. Nobody who meets it "
        "can move, except with a burning cigar. This is no help in 1450.",
        "Seit 1406 bekannt, mit Bergwerken. Die Häuser stehen in einem Haufen und nicht in einer Reihe, zwei der "
        "Höfe waren 1495 besonders groß. Sage: Um Mitternacht zieht ein gespenstischer Leichenzug durch den Wald "
        "unterhalb des Dorfes. Wer ihm begegnet, kann sich nicht mehr bewegen, außer mit einer brennenden Zigarre. "
        "Um 1450 hilft das leider nicht." },
    { "Breitenbrunn",
        "Known since 1380, at first with only 10 families, high up in the forest. They were looking for tin: in "
        "1413 there was a place to wash the ore, and a smelter. By 1533, the village had 25 farms.",
        "Seit 1380 bekannt, am Anfang mit nur 10 Familien, hoch oben im Wald. Sie suchten nach Zinn: 1413 gab es "
        "hier eine Erzwäsche und eine Schmelzhütte. Bis 1533 hatte das Dorf 25 Höfe." },
    { "Schwarzbach",
        "Here since 1240, burnt in 1322 and built again. Farms in a row, each with a long strip of land up the "
        "slope. The parcels of today still have the same shape.",
        "Seit 1240, 1322 abgebrannt und wieder aufgebaut. Die Höfe stehen in einer Reihe, jeder mit einem langen "
        "Streifen Land den Hang hinauf. Die Grundstücke von heute haben noch dieselbe Form." },
    { "Hermannsdorf",
        "From the 13th century, two rows with 20 farms at first. The Hussites destroyed its chapel in 1429. Legend: "
        "the name comes from the nobleman Hermann. His three sons founded the villages Sehma, Walthersdorf and "
        "Konradsdorf.",
        "Aus dem 13. Jahrhundert, am Anfang zwei Reihen mit 20 Höfen. Die Hussiten zerstörten 1429 die Kapelle. "
        "Sage: Der Name kommt von dem Edelmann Hermann. Seine drei Söhne gründeten die Dörfer Sehma, Walthersdorf "
        "und Konradsdorf." },
    { "Altes Vorwerk",
        "The farm of the castle, much larger than the farms in the villages: more than 30 hectares, mostly with "
        "oats, and meadows at the river.",
        "Der Gutshof der Burg, viel größer als die Höfe in den Dörfern: mehr als 30 Hektar, vor allem mit Hafer, "
        "und Wiesen am Fluss." },
    { "Wüstung Crandorf",
        "A lost village. Settlers from Franconia probably started it around 1189. There was one farm in 1380, none "
        "in 1464, and before 1531 people came back. The long strips of their fields are still in the ground. "
        "Legend: refugees of the Hussite wars lived here as charcoal burners. Their low huts, the \"Kohl-Cram\", "
        "gave the village its name.",
        "Ein verlassenes Dorf. Siedler aus Franken legten es wahrscheinlich um 1189 an. 1380 gab es noch einen Hof, "
        "1464 keinen mehr, und vor 1531 kamen wieder Leute. Die langen Streifen ihrer Felder sind noch im Boden zu "
        "sehen. Sage: Flüchtlinge aus den Hussitenkriegen lebten hier als Köhler. Ihre niedrigen Hütten, der "
        "\"Kohl-Cram\", gaben dem Dorf den Namen." },
    { "Hammer Erla",
        "Iron works since 1380. A weir leads the Schwarzwasser into a ditch, where water wheels move the bellows "
        "and the heavy hammer. The owner also has an orchard, meadows and fields. The ore probably came from the "
        "Roter Berg, just over the hill. The name comes from the alders at the water, and iron has been made here "
        "for 600 years.",
        "Ein Hammerwerk seit 1380. Ein Wehr leitet das Schwarzwasser in einen Graben, dort treiben Wasserräder die "
        "Blasebälge und den schweren Hammer an. Zum Gut gehören auch ein Obstgarten, Wiesen und Felder. Das Erz kam "
        "wahrscheinlich vom Roten Berg, gleich hinter dem Hügel. Der Name kommt von den Erlen am Wasser, und Eisen "
        "wird hier seit 600 Jahren gemacht." },
    { "Raschauer Hammer",
        "Iron works since 1401. From about 1402 until 1475, they belonged to the monastery in Grünhain. Nobody "
        "knows the exact place, this one is a guess.",
        "Ein Hammerwerk seit 1401. Von etwa 1402 bis 1475 gehörte es dem Kloster Grünhain. Niemand kennt die genaue "
        "Stelle, diese hier ist geraten." },
    { "Schmelzhütte am Glasberg",
        "A smelter for silver and lead, from the middle of the 15th century. It was found and excavated by "
        "archaeologists where the salt road crosses the brook, and was probably owned by the monastery. Legend: "
        "near the hammer of the abbot, the ghost of a monk throws drunken people into the water.",
        "Eine Schmelzhütte für Silber und Blei, aus der Mitte des 15. Jahrhunderts. Archäologen haben sie dort "
        "ausgegraben, wo die Salzstraße den Bach überquert. Wahrscheinlich gehörte sie dem Kloster. Sage: Beim "
        "Hammer des Abtes wirft der Geist eines Mönchs Betrunkene ins Wasser." },
    { "Zeche Roter Berg",
        "The \"red mountain\" is the most important iron mine around here, since the 13th century. A red and a "
        "yellow vein reach the surface, so they were dug out from above. The older pits are already overgrown. "
        "Later it had ore for 11 hammers, and a saying: the Rothenberg makes the owner of the hammer rich, and the "
        "miner red.",
        "Das wichtigste Eisenbergwerk der Gegend, seit dem 13. Jahrhundert. Ein roter und ein gelber Erzgang "
        "reichen bis an die Oberfläche, deshalb wurden sie von oben abgebaut. Die älteren Pingen sind schon wieder "
        "überwachsen. Später gab es hier Erz für 11 Hammerwerke, und einen Spruch: Der Rothenberg macht den "
        "Hammerherrn reich, und den Bergmann rot." },
    { "Zeche Fürstenberg",
        "The monastery worked here from 1471 on, probably for marble and lime. How old the pits are isn't known.",
        "Hier ließ das Kloster ab 1471 graben, wahrscheinlich nach Marmor und Kalk. Wie alt die Pingen sind, ist "
        "nicht bekannt." },
    { "Zechen bei Bernsbach",
        "A row of old pits. They are clearly older than 1600, and very probably from the Middle Ages. Mines were "
        "small: a shaft, a heap of stones, and a hut of boards on top.",
        "Eine Reihe alter Pingen. Sie sind eindeutig älter als 1600, und stammen sehr wahrscheinlich aus dem "
        "Mittelalter. Bergwerke waren klein: ein Schacht, eine Halde und darüber eine Hütte aus Brettern." },
    { "Scheibenberg",
        "The rest of a lava flow, with columns of basalt which are called organ pipes. Legend: the dwarf king "
        "Oronomossan lives in a hole in this mountain. On a cold winter day, a poor girl carried him home in her "
        "basket. He was terribly heavy, and when she looked inside, she only found a lump of pure silver.",
        "Der Rest eines Lavastroms, mit Säulen aus Basalt, die man Orgelpfeifen nennt. Sage: Der Zwergenkönig "
        "Oronomossan wohnt in einem Loch in diesem Berg. An einem kalten Wintertag trug ihn ein armes Mädchen in "
        "seinem Korb nach Hause. Er war furchtbar schwer, und als es hineinsah, fand es nur einen Klumpen aus "
        "reinem Silber." },
    { "Spiegelwald",
        "Once called \"Spähwald\", the forest of the lookout: maybe the roads to Bohemia were guarded from here "
        "around 1200. Legend: the Sorbs came to this mountain to pray to their gods. The first tower for visitors "
        "was opened in 1881, by the king of Saxony.",
        "Früher \"Spähwald\" genannt: Vielleicht wurden von hier aus um 1200 die Straßen nach Böhmen bewacht. Sage: "
        "Die Sorben kamen auf diesen Berg, um zu ihren Göttern zu beten. Den ersten Aussichtsturm eröffnete 1881 "
        "der König von Sachsen." },
    { "Hoher Hahn",
        "The \"high rooster\" above Bermsgrün, with a wide view. In other names of the mountains, \"Hahn\" is an "
        "old word for a grove. Some people thought that these were holy places, but this is very doubtful.",
        "Der Berg über Bermsgrün, mit weiter Aussicht. In anderen Bergnamen ist \"Hahn\" ein altes Wort für einen "
        "Hain. Manche hielten solche Orte deshalb für heilige Haine, aber das ist sehr zweifelhaft." },
    { "Hohe Henne",
        "The \"high hen\", right beside the Hoher Hahn, the \"high rooster\". Around here, the forest is mostly fir "
        "and spruce. Charcoal burners and cattle have probably destroyed the beeches.",
        "Gleich neben dem Hohen Hahn. Der Wald besteht hier vor allem aus Tannen und Fichten. Die Buchen sind "
        "wahrscheinlich den Köhlern und dem Vieh zum Opfer gefallen." },
    { "Morgenleithe",
        "\"Leite\" is a slope, and \"Morgen\" is the east where the sun rises: the eastern side of this mountain is "
        "very steep. It has two summits, and a tower since 1922.",
        "Eine \"Leite\" ist ein Hang, und im Morgen geht die Sonne auf: Die Ostseite dieses Berges ist sehr steil. "
        "Er hat zwei Gipfel, und seit 1922 einen Turm." },
    { "Großer Hemmberg",
        "The high south was the last large closed forest, while the villages had already cut wide gaps for cattle, "
        "charcoal, resin and timber.",
        "Der hohe Süden war der letzte große geschlossene Wald, während die Dörfer schon weite Lücken geschlagen "
        "hatten, für Vieh, Holzkohle, Harz und Bauholz." },
    { "Ochsenkopf",
        "The \"head of the ox\", deep in the forest. The village below it, Rittersgrün, doesn't exist yet: the "
        "first house was built in 1534 or 1535.",
        "Tief im Wald. Das Dorf unterhalb, Rittersgrün, gibt es noch nicht: Das erste Haus wurde 1534 oder 1535 "
        "gebaut." },
    { "Schatzenstein",
        "The river Zwönitz has its springs on this mountain, and it has cliffs up to 10 m high. Legend: travelling "
        "people had their camp in the forest and shared their treasures at this rock, the \"Schätze\". This is "
        "where the name comes from.",
        "Auf diesem Berg entspringt die Zwönitz, und er hat bis zu 10 m hohe Felswände. Sage: Fahrendes Volk hatte "
        "sein Lager im Wald und teilte an diesem Felsen seine Schätze auf. Daher kommt der Name." },
    { "Katzenstein",
        "The \"rock of the cat\", in the high forest of fir, spruce and beech. In the forests of Schwarzenberg, "
        "resin was scraped from the trees for more than 100 years.",
        "Im hohen Wald aus Tannen, Fichten und Buchen. In den Wäldern um Schwarzenberg wurde mehr als 100 Jahre "
        "lang Harz von den Bäumen gekratzt." },
};

static const entry_t churches[] = {
    { "Schwarzenberg",
        "The old church at the lower market, with a steep roof, a small turret, and a graveyard beside it, inside "
        "of the town wall. It burnt in 1649. The large church which is there today was built beside the castle, "
        "from 1690 to 1699.",
        "Die alte Kirche am unteren Markt, mit steilem Dach, einem Dachreiter und einem Friedhof daneben, "
        "innerhalb der Stadtmauer. Sie brannte 1649 ab. Die große Kirche von heute wurde von 1690 bis "
        "1699 neben dem Schloss gebaut." },
    { "Grünhain",
        "Saint Nicholas. A drawing from 1627 shows it with a tower in the west and tall windows. The church of "
        "today is from 1812.",
        "St. Nikolaus. Eine Zeichnung von 1627 zeigt sie mit einem Turm im Westen und hohen Fenstern. Die Kirche "
        "von heute ist von 1812." },
    { "Elterlein",
        "Saint Lawrence, in a round churchyard at the edge of the hill. The church of today was begun in 1481, "
        "nobody knows what the one before looked like.",
        "St. Laurentius, in einem runden Kirchhof am Rand des Hügels. Die Kirche von heute wurde 1481 begonnen, "
        "wie die ältere aussah, weiß niemand." },
    { "Raschau",
        "A Romanesque church from 1206, only 12 m long and 10 m wide, with a round apse for the altar. The larger "
        "choir was added around 1500.",
        "Eine romanische Kirche von 1206, nur 12 m lang und 10 m breit, mit einer runden Apsis für den Altar. Der "
        "größere Chor kam um 1500 dazu." },
    { "Markersbach",
        "Saint Barbara, one of the oldest churches in the mountains. The choir with its vault is from the second "
        "half of the 15th century. A drawing from about 1535 shows white walls, a pointed turret, and a stone wall "
        "with a gate house.",
        "St. Barbara, eine der ältesten Kirchen im Gebirge. Der Chor mit seinem Gewölbe ist aus der zweiten Hälfte "
        "des 15. Jahrhunderts. Eine Zeichnung von etwa 1535 zeigt weiße Wände, einen spitzen Dachreiter und eine "
        "Mauer mit einem Torhaus." },
    { "Beierfeld",
        "Built around 1220 to 1230, long and narrow. Pilgrims came here to pray. It was changed in 1607.",
        "Um 1220 bis 1230 gebaut, lang und schmal. Pilger kamen zum Beten hierher. 1607 wurde sie umgebaut." },
    { "Lauter",
        "A small church since about 1250. It was replaced by a new one in 1628.",
        "Eine kleine Kirche, seit etwa 1250. 1628 wurde sie durch eine neue ersetzt." },
    { "Grünstädtel",
        "A chapel, mentioned in 1460. The church of today is from 1723.",
        "Eine Kapelle, 1460 erwähnt. Die Kirche von heute ist von 1723." },
    { "Breitenbrunn",
        "Only a chapel. The village got its church in the second half of the 16th century.",
        "Nur eine Kapelle. Seine Kirche bekam das Dorf erst in der zweiten Hälfte des 16. Jahrhunderts." },
};

static const entry_t landmarks[] = {
    { "Eduardslinde",
        "An old linden which holds the rock with roots up to 5 m long, \"like an eagle its prey\". Today its trunk "
        "is 6.65 m around. On one map it's from 1320, so in 1450 it would already be a big tree. Nobody planted it, "
        "and it's much older than its name.",
        "Eine alte Linde, die mit bis zu 5 m langen Wurzeln den Felsen festhält, \"wie ein Adler seine Beute\". "
        "Heute hat ihr Stamm einen Umfang von 6,65 m. Auf einer Karte steht, sie sei von 1320, dann wäre sie 1450 "
        "schon ein großer Baum. Niemand hat sie gepflanzt, und sie ist viel älter als ihr Name." },
    { "Galgenberg",
        "The \"gallows hill\": one of the five courts of the lordship of Schwarzenberg was up here, with a seat for "
        "the judge, a gallows and wheels. Such places were on open hills, so that everybody on the roads could see "
        "them. Nobody knows what this one looked like, or when it was used first. Three posts with beams between them "
        "were common.",
        "Hier oben war eine der fünf Gerichtsstätten der Herrschaft Schwarzenberg, mit einem Dingstuhl für das "
        "Gericht, einem Galgen und Rädern. Solche Orte lagen auf freien Hügeln, damit jeder sie von den Straßen aus "
        "sehen konnte. Wie dieser hier aussah, und seit wann es ihn gab, ist nicht bekannt. Üblich waren drei Pfosten "
        "mit Balken dazwischen." },
    { "Steinerne Brücke",
        "The old way to Annaberg crosses the Schwarzwasser here, below the castle. First there was a ford, then a "
        "wooden bridge. In 1574 it's already called the \"stone bridge\", so in 1450 it was probably still made of "
        "wood. Two arches and a strong pier with an icebreaker are still there, it's one of the oldest bridges in the "
        "western Ore Mountains.",
        "Hier überquert der alte Weg nach Annaberg unterhalb der Burg das Schwarzwasser. Erst gab es eine Furt, dann "
        "eine Holzbrücke. 1574 heißt sie schon \"Steinerne Brücke\", 1450 war sie also wahrscheinlich noch aus Holz. "
        "Die zwei Bögen und der starke Pfeiler mit dem Eisbrecher stehen noch heute, sie ist eine der ältesten "
        "Brücken im Westerzgebirge." },
    { "Weiße Frau",
        "Not there yet in 1450: a column of white marble, set up in 1794 as the last stone of a large survey of the "
        "forests. Legend: a white lady was left by her husband. She waits for him here at midnight, and cries "
        "loudly.",
        "1450 noch nicht da: eine Säule aus weißem Marmor, 1794 als letzter Stein einer großen Waldvermessung "
        "aufgestellt. Sage: Eine weiße Frau wurde von ihrem Mann verlassen. Um Mitternacht wartet sie hier auf ihn "
        "und weint laut." },
    { "Dudelskirche",
        "The ruin of the church of Saint Oswald. An abbot of Grünhain founded it in 1514, and it was never "
        "finished. Legend: the proud Caspar Klinger had to build it to atone for a murder. When he rang its bell "
        "for the first time, during a thunderstorm, a flash of lightning killed him and burnt the church.",
        "Die Ruine der Kirche St. Oswald. Ein Abt von Grünhain gründete sie 1514, und sie wurde nie fertig. Sage: "
        "Der stolze Caspar Klinger musste sie bauen, um einen Mord zu sühnen. Als er bei einem Gewitter zum ersten "
        "Mal die Glocke läutete, erschlug ihn ein Blitz und verbrannte die Kirche." },
    { "Prinzenraub",
        "In July 1455, the knight Kunz von Kauffungen kidnapped two princes from the castle of Altenburg. Legend: "
        "he picked berries for young Albrecht here, when Georg Schmidt, a charcoal burner, came along with his dog. "
        "The boy whispered who he was, and Schmidt beat the knight with his poker. The other burners came running.",
        "Im Juli 1455 entführte der Ritter Kunz von Kauffungen zwei Prinzen aus dem Schloss in Altenburg. Sage: "
        "Hier pflückte er Beeren für den jungen Albrecht, als der Köhler Georg Schmidt mit seinem Hund vorbeikam. "
        "Der Junge flüsterte ihm zu, wer er war, und Schmidt schlug den Ritter mit seiner Schürstange nieder. Die "
        "anderen Köhler kamen herbeigelaufen." },
    { "Grundtümpel",
        "Legend: in this whirlpool, as large as a room, women, men and horses were seen. A strange white horse once "
        "helped a farmer to plow. When he wanted to stop, it ran off to the pool, with the plow and his own horse.",
        "Sage: In diesem Strudel, so groß wie eine Stube, sah man Frauen, Männer und Pferde. Ein fremder Schimmel "
        "half einmal einem Bauern beim Pflügen. Als der aufhören wollte, rannte das Tier zum Tümpel, mitsamt dem "
        "Pflug und dem Pferd des Bauern." },
    { "Winselmutter",
        "Legend: at midnight, a shadow hurries up and down the Oswaldsbach and wails. A young man drowned himself "
        "here because of a broken promise. His mother looked for him for seven days, and died. She still hasn't "
        "found him.",
        "Sage: Um Mitternacht eilt ein Schatten am Oswaldsbach auf und ab und wehklagt. Ein junger Mann ertränkte "
        "sich hier wegen eines gebrochenen Versprechens. Seine Mutter suchte ihn sieben Tage lang und starb. "
        "Gefunden hat sie ihn bis heute nicht." },
    { "Steinernes Herz",
        "Legend: the owner of the mine \"Trau auf Gott\" promised half of the silver to the miner who finds it. "
        "When one of them did, he killed him in the shaft. The silver was gone at once, and the heart of the "
        "murderer became a huge stone in the Schwarzwasser.",
        "Sage: Der Besitzer der Grube \"Trau auf Gott\" versprach dem Bergmann, der das Silber findet, die Hälfte "
        "davon. Als es einem gelang, erschlug er ihn im Schacht. Sofort war das Silber verschwunden, und das Herz "
        "des Mörders wurde zu einem riesigen Stein im Schwarzwasser." },
    { "Gespenstischer Bergmann",
        "Legend: at a rock beside the brook between Rittersgrün and Pöhla, the ghost of a miner appears with a "
        "burning lamp on his head. At night he scares people, and throws them into the water.",
        "Sage: An einem Felsen am Bach zwischen Rittersgrün und Pöhla erscheint der Geist eines Bergmanns mit einer "
        "brennenden Lampe auf dem Kopf. Nachts erschreckt er die Leute und wirft sie ins Wasser." },
    { "Zwei weiße Pudel",
        "Legend: on some evenings, two white poodles sit beside the path to Pöhla. They have glowing eyes, and are "
        "tied to a chain of fire. White animals were thought to announce a death.",
        "Sage: An manchen Abenden sitzen zwei weiße Pudel am Weg nach Pöhla. Sie haben glühende Augen und hängen an "
        "einer feurigen Kette. Weiße Tiere galten als Vorboten des Todes." },
    { "Mann an der Erbisleite",
        "Legend: at noon in 1632, a worker went to this spring to drink. An ugly stranger was lying beside it and "
        "didn't return his greeting. On the way back, he jumped on him and squeezed him black and blue. The worker "
        "was ill for eight weeks.",
        "Sage: An einem Mittag im Jahr 1632 ging ein Arbeiter zu dieser Quelle, um zu trinken. Daneben lag ein "
        "hässlicher Fremder, der seinen Gruß nicht erwiderte. Auf dem Rückweg sprang er ihn an und drückte ihn grün "
        "und blau. Der Arbeiter war acht Wochen lang krank." },
    { "Heilbrunnen",
        "In 1684, a spring suddenly came up in the middle of the road, when the people walked home from church. "
        "They thought that it could heal everything. Some of them could see better afterwards, others worse. "
        "Legend: there was so much mischief that the spring lost its power and disappeared.",
        "1684 brach plötzlich mitten auf der Straße eine Quelle hervor, als die Leute aus der Kirche kamen. Sie "
        "glaubten, das Wasser könne alles heilen. Manche sahen danach besser, andere schlechter. Sage: Es wurde so "
        "viel Unfug damit getrieben, dass die Quelle ihre Kraft verlor und verschwand." },
    { "Die Kutte",
        "Legend: on a hot day, a monk from Grünhain sat down in the forest, and jumped up again with a cry. A spike "
        "of pure silver stuck out of the ground. He marked the place with his habit, the \"Kutte\", and this became "
        "the name of the mine.",
        "Sage: An einem heißen Tag setzte sich ein Mönch aus Grünhain in den Wald und sprang mit einem Schrei "
        "wieder auf. Eine Zacke aus reinem Silber ragte aus dem Boden. Er markierte die Stelle mit seiner Kutte, "
        "und daher hat die Grube ihren Namen." },
};

static const char* const kilns[][NUM_LANGS] = {
    { "A charcoal kiln, a \"Meiler\": wood stands around a shaft in the middle, in two or three layers. The rounded "
        "cone is covered with twigs, leaves and black earth, so that the wood doesn't burn, but becomes charcoal.",
        "Ein Kohlenmeiler: Das Holz steht in zwei oder drei Schichten um einen Schacht in der Mitte. Der runde "
        "Kegel ist mit Reisig, Laub und schwarzer Erde bedeckt, damit das Holz nicht verbrennt, sondern zu "
        "Holzkohle wird." },
    { "The burners see what happens inside by the color of the smoke. First it's white, then grey and yellow. When "
        "it's thin and blue, the charcoal is ready.",
        "Die Köhler sehen an der Farbe des Rauchs, was im Inneren passiert. Erst ist er weiß, dann grau und gelb. "
        "Wenn er dünn und blau wird, ist die Holzkohle fertig." },
    { "A large kiln burns for three or four weeks. Somebody has to watch it day and night: if there's a hole in the "
        "cover, everything goes up in flames. So the burners live beside it, in a hut of poles, bark and turf.",
        "Ein großer Meiler brennt drei oder vier Wochen lang. Jemand muss ihn Tag und Nacht bewachen: Wenn die "
        "Decke ein Loch bekommt, geht alles in Flammen auf. Deshalb wohnen die Köhler daneben, in einer Hütte aus "
        "Stangen, Rinde und Rasen." },
    { "Only charcoal makes a fire which is hot enough to melt iron. Around 1560, Hammer Erla alone used 2500 cubic "
        "meters of wood each year. Most of the mountain forest is still there in 1450, but not for long.",
        "Nur mit Holzkohle wird ein Feuer heiß genug, um Eisen zu schmelzen. Um 1560 verbrauchte allein der Hammer "
        "in Erla 2500 Kubikmeter Holz im Jahr. 1450 steht der Bergwald noch zum größten Teil, aber nicht mehr lange." },
    { "The same place was used again and again, because it was level and dry, and because the old black earth made "
        "the best cover. In the forests of today, these round platforms are still visible: archaeologists counted "
        "more than 150 in a part of the eastern mountains.",
        "Dieselbe Stelle wurde immer wieder benutzt, weil sie eben und trocken war, und weil die alte schwarze Erde "
        "die beste Decke ergab. In den Wäldern von heute sieht man die runden Plätze noch: In einem Teil des "
        "Osterzgebirges haben Archäologen mehr als 150 davon gezählt." },
    { "The burners had a signal for danger in the forest: they hit an axe with a large knife. All others who heard "
        "it came running with axes and pokers.",
        "Bei Gefahr hatten die Köhler ein Signal: Sie schlugen mit einem großen Messer an eine Axt. Alle anderen, "
        "die es hörten, kamen mit Äxten und Schürstangen gelaufen." },
};

static const entry_t rocks[] = {
    { "Eduardstein",
        "A small rock above the Schwarzwasser, held together by the roots of an old linden. The name is probably "
        "from the 19th century: Eduard Breitfeld was an owner of the iron works in the valley. It seems that the "
        "rock doesn't have a legend.",
        "Ein kleiner Felsen über dem Schwarzwasser, den die Wurzeln einer alten Linde zusammenhalten. Der Name ist "
        "wahrscheinlich aus dem 19. Jahrhundert: Eduard Breitfeld war ein Besitzer des Eisenwerks im Tal. Eine Sage "
        "hat der Felsen anscheinend nicht." },
    { "Bärenhöhle",
        "The \"cave of the bear\". The last bear here was shot in 1702. In 1450, there were still bears, wolves and "
        "lynxes in these forests.",
        "Der letzte Bär wurde hier 1702 geschossen. 1450 gab es in diesen Wäldern noch Bären, Wölfe und Luchse." },
    { "Ottenstein",
        "Legend: the count Otto von Siebeneichen wanted to marry the daughter of a knight in the castle. When she "
        "died, he lived on this rock as a hermit until his end. Others say that the name comes from one of the "
        "emperors called Otto.",
        "Sage: Der Graf Otto von Siebeneichen wollte die Tochter eines Burgritters heiraten. Als sie starb, lebte "
        "er bis zu seinem Ende als Einsiedler auf diesem Felsen. Andere sagen, der Name kommt von einem der Kaiser, "
        "die Otto hießen." },
    { "Totenstein",
        "The \"rock of the dead\". Legend: the knight Georg fled from a dragon and tried to jump from here to the "
        "Ottenstein, on the other side of the valley. He fell into the Schwarzwasser and died.",
        "Sage: Der Ritter Georg floh vor einem Drachen und wollte von hier zum Ottenstein springen, auf der anderen "
        "Seite des Tals. Er stürzte ins Schwarzwasser und starb." },
    { "Teufelstein",
        "The \"rock of the devil\". Legend: a monk from Grünhain met an army here, and gambled away the candlestick "
        "of his monastery. The abbot came along and cursed them all. With a clap of thunder, the monk and the "
        "soldiers turned to stone.",
        "Sage: Ein Mönch aus Grünhain traf hier auf ein Heer und verspielte den Leuchter seines Klosters. Der Abt "
        "kam dazu und verfluchte sie alle. Mit einem Donnerschlag wurden der Mönch und die Soldaten zu Stein." },
    { "Turban",
        "One of three high rocks in the forest, together with Schiefer Zahn and Felsglocke. They are 20 to 25 m "
        "high.",
        "Einer von drei hohen Felsen im Wald, zusammen mit Schiefer Zahn und Felsglocke. Sie sind 20 bis 25 m hoch." },
    { "Schiefer Zahn",
        "The \"crooked tooth\", one of three high rocks in the forest, together with Turban and Felsglocke. They "
        "are 20 to 25 m high.",
        "Einer von drei hohen Felsen im Wald, zusammen mit Turban und Felsglocke. Sie sind 20 bis 25 m hoch." },
    { "Felsglocke",
        "The \"bell of rock\", one of three high rocks in the forest, together with Turban and Schiefer Zahn. They "
        "are 20 to 25 m high.",
        "Einer von drei hohen Felsen im Wald, zusammen mit Turban und Schiefer Zahn. Sie sind 20 bis 25 m hoch." },
    { "Orgelpfeifen",
        "The \"organ pipes\": columns of basalt, most of them with six sides. They formed when a lava flow cooled "
        "down. The high cliff of today is mostly the work of a quarry, which was closed in 1936.",
        "Säulen aus Basalt, die meisten mit sechs Seiten. Sie entstanden, als ein Lavastrom abkühlte. Die hohe Wand "
        "von heute ist vor allem das Werk eines Steinbruchs, der 1936 geschlossen wurde." },
};

static const char* find(const entry_t* entries, int num, const char* name) {
    for (int i = 0; i < num; i++) {
        if (0 == strcmp(entries[i].name, name)) {
            return tr(entries[i].en, entries[i].de);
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
    return tr(
        "The round keep is from the 12th or 13th century. Its walls are 3.4 m thick, the entrance is high above the "
        "ground, and it was only 17.5 m high, two storeys lower than today. A wooden drawbridge leads over a ditch "
        "in the rock. The onion dome and the large windows came later, around 1555.",
        "Der runde Bergfried ist aus dem 12. oder 13. Jahrhundert. Seine Mauern sind 3,4 m dick, der Eingang liegt "
        "hoch über dem Boden, und er war nur 17,5 m hoch, zwei Stockwerke niedriger als heute. Eine hölzerne "
        "Zugbrücke führt über einen Graben im Fels. Die Zwiebelhaube und die großen Fenster kamen erst um 1555."
    );
}

const char* guide_landmark(const char* name) {
    return find(landmarks, COUNTOF(landmarks), name);
}

const char* guide_kiln(int index) {
    return kilns[index % COUNTOF(kilns)][lang_get()];
}

const char* guide_rock(const char* name) {
    const char* text = find(rocks, COUNTOF(rocks), name);
    return text ? text : tr(
        "Like most rocks here, it's a wall in a steep slope, nearly black and covered with moss.",
        "Wie die meisten Felsen hier ist er eine Wand in einem steilen Hang, fast schwarz und mit Moos bedeckt."
    );
}
