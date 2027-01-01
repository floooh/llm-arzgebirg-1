// LLM maintained
#include <string.h>
#include "map/impl/guide.h"
#include "text/lang.h"
#include "base/common.h"

// Only facts from docs/spec/places.md and docs/spec/history.md, and the same ones in both languages. Written like a
// travel guide for adults, not in the simple English of the comments. Stories always start with "Legend:" or "Sage:".
// The font of the map only has letters, digits and a few other characters, see font.c.
// The English texts use British spelling because their button on the start page shows the flag of the UK.
typedef struct { const char *name, *en, *de; } entry_t;

static const entry_t places[] = {
    { "Schwarzenberg",
        "A town since at least 1282, Schwarzenberg occupies a flat-topped rock enclosed on three sides by the "
        "river. Around 1500 it was home to some 48 burghers and their families, and still had the air of a "
        "village: timber houses under shingle or thatch, lanes of bare rock and mud, and dung heaps at the front "
        "doors. Fire destroyed the town in 1430, and four more times by 1824.",
        "Spätestens 1282 zur Stadt erhoben, liegt Schwarzenberg auf einem Felsplateau, das der Fluss auf drei "
        "Seiten umschließt. Um 1500 zählte es rund 48 Bürger mit ihren Familien und wirkte eher dörflich: "
        "Holzhäuser unter Schindel- oder Strohdächern, Gassen aus blankem Fels und Schlamm, Misthaufen vor den "
        "Haustüren. 1430 wurde die Stadt ein Raub der Flammen, bis 1824 folgten vier weitere Stadtbrände." },
    { "Elterlein",
        "First recorded in 1406, Elterlein held town rights by 1483 at the latest. The salt road from Halle to "
        "Prague runs the length of its elongated market. The town was never walled, only fenced. Legend: "
        "travellers once prayed at a small altar in the wilderness, the \"Altärlein\", from which the town is "
        "said to take its name.",
        "Elterlein wird 1406 erstmals urkundlich erwähnt und besaß spätestens 1483 Stadtrecht. Durch den "
        "langgestreckten Markt verläuft die Salzstraße von Halle nach Prag. Eine Stadtmauer hatte der Ort nie, "
        "lediglich Zäune. Sage: Reisende sollen einst mitten in der Wildnis an einem kleinen Altar, dem "
        "\"Altärlein\", gebetet haben, woraus sich der Ortsname ableitet." },
    { "Grünhain",
        "Described as a small town as early as 1267, Grünhain was granted town rights in 1356. Until 1534 the "
        "salt road passed along its elongated market street. Fires laid the town waste in 1429 and again in "
        "1553. Legend: the name recalls a green grove where the Sorbs venerated their idols.",
        "Bereits 1267 als Städtchen bezeichnet, erhielt Grünhain 1356 das Stadtrecht. Bis 1534 verlief die "
        "Salzstraße über den langgezogenen Straßenmarkt. 1429 und erneut 1553 brannte die Stadt nieder. Sage: "
        "Namensgebend sei ein grüner Hain gewesen, in dem die Sorben ihre Götzenbilder verehrten." },
    { "Kloster Grünhain",
        "This Cistercian monastery was founded in 1235 or 1236, with a church some 80 m long. Plundered by the "
        "Hussites in 1429, it had recovered by 1460, only to be dissolved in 1536. Most of the high precinct wall "
        "survives, and excavations have revealed the plan of the church and cloister. The brewery and the hop, herb "
        "and other gardens shown here are conjectural, modelled on Altzella and St. Gallen. Legend: in 1657 a miner "
        "dug in the church for six days and nights in search of a treasure, which merely sank deeper and deeper.",
        "Das Zisterzienserkloster wurde 1235 oder 1236 gegründet, seine Kirche maß rund 80 m in der Länge. 1429 "
        "plünderten es die Hussiten, 1536 wurde es aufgelöst. Die Klostermauer steht größtenteils noch, der Grundriss "
        "von Kirche und Kreuzgang ist durch Grabungen bekannt. Brauhaus und Gärten sind nach den Vorbildern Altzella "
        "und St. Gallen ergänzt. Sage: 1657 grub ein Bergmann sechs Tage und Nächte in der Kirche nach einem Schatz, "
        "der dabei nur immer tiefer sank." },
    { "Raschau",
        "Established around 1200, the village had a mill by 1240 and numbered 30 farms in 1531. Legend: in 1471 "
        "the monk Peter Rosenkranz had a vision of rich iron deposits beneath Raschau, which soon proved true.",
        "Das um 1200 entstandene Dorf besaß seit 1240 eine Mühle und umfasste 1531 dreißig Höfe. Sage: 1471 "
        "hatte der Mönch Peter Rosenkranz eine Vision von reichen Eisenerzlagern unter Raschau, die sich bald "
        "darauf bestätigte." },
    { "Mittweida",
        "First recorded in 1396, the village between Raschau and Markersbach had grown to 35 farms by 1559. "
        "Legend: at midnight a funeral procession passes along the old market road to the north, accompanied by "
        "sweet singing high in the air. Anyone who stops to listen loses the way, and recovers it only by "
        "turning a garment inside out.",
        "Das 1396 erstmals genannte Dorf zwischen Raschau und Markersbach zählte 1559 bereits 35 Höfe. Sage: Auf "
        "der alten Marktstraße nördlich des Ortes zieht um Mitternacht ein Leichenzug vorüber, begleitet von "
        "lieblichem Gesang hoch in den Lüften. Wer ihm lauscht, verirrt sich und findet erst zurück, wenn er "
        "ein Kleidungsstück auf links wendet." },
    { "Markersbach",
        "Recorded since 1240, and home to 21 farmers and 16 cottagers in 1548. As a place of pilgrimage for the "
        "monks of Grünhain it enjoyed special privileges, hence its byname \"Märktlein\", the little market. A "
        "drawing of about 1535 shows the church, the large mill and wooden fences.",
        "Seit 1240 belegt. 1548 lebten hier 21 Bauern und 16 Häusler. Als Wallfahrtsziel der Grünhainer Mönche "
        "genoss der Ort Sonderrechte und wurde deshalb auch \"Märktlein\" genannt. Eine Zeichnung aus der Zeit "
        "um 1535 zeigt die Kirche, die große Mühle und hölzerne Zäune." },
    { "Unterscheibe",
        "First recorded in 1402, together with Oberscheibe. The neighbouring mining town of Scheibenberg is "
        "nowhere to be found in 1450, as it was founded only in 1522. Mining on the mountain itself, however, is "
        "attested as early as 1478.",
        "Gemeinsam mit Oberscheibe 1402 erstmals genannt. Die benachbarte Bergstadt Scheibenberg sucht man 1450 "
        "vergeblich, sie wurde erst 1522 gegründet. Bergbau ist am Scheibenberg allerdings schon für 1478 "
        "bezeugt." },
    { "Oberscheibe",
        "First recorded in 1402, together with Unterscheibe. The neighbouring mining town of Scheibenberg is "
        "nowhere to be found in 1450, as it was founded only in 1522. Mining on the mountain itself, however, is "
        "attested as early as 1478.",
        "Gemeinsam mit Unterscheibe 1402 erstmals genannt. Die benachbarte Bergstadt Scheibenberg sucht man 1450 "
        "vergeblich, sie wurde erst 1522 gegründet. Bergbau ist am Scheibenberg allerdings schon für 1478 "
        "bezeugt." },
    { "Grünstädtel",
        "First recorded in 1460, when it consisted of two small settlements with a chapel, whose image of Saint "
        "Anne later drew pilgrims from Annaberg. Legend: the village held an annual fair of its own and was "
        "therefore called \"Städtel\", little town, while the houses towards Pöhla were known as \"die Grün\". "
        "The two names eventually merged into one.",
        "Der 1460 erstmals genannte Ort bestand aus zwei kleinen Siedlungen mit einer Kapelle, deren Bildnis der "
        "heiligen Anna später Pilger aus Annaberg anzog. Sage: Weil das Dorf einen eigenen Jahrmarkt abhielt, "
        "hieß es \"Städtel\", die Häuser in Richtung Pöhla dagegen \"die Grün\". Aus beidem entstand der heutige "
        "Name." },
    { "Wildenau",
        "Recorded since 1240 as a possession of Grünhain monastery. The farms form a single row, as their land "
        "lies on only one side of the street. Legend: the Grundtümpel, a whirlpool in the Pöhlwasser, is haunted "
        "by spirits. At night they lead wayfarers astray, who find themselves sitting on the bank the next "
        "morning.",
        "Seit 1240 belegt und im Besitz des Klosters Grünhain. Die Höfe bilden eine einzige Reihe, denn ihr Land "
        "liegt nur auf einer Seite der Straße. Sage: Im Grundtümpel, einem Strudel des Pöhlwassers, treiben "
        "Geister ihr Unwesen. Nachts locken sie Wanderer in die Irre, die sich am nächsten Morgen am Ufer "
        "sitzend wiederfinden." },
    { "Sachsenfeld",
        "A small village that passed to Grünhain monastery in 1240 and numbered just five farms in 1548. The "
        "manor, later rebuilt as a country house, is first mentioned in 1551. Legend: will-o'-the-wisps and "
        "fiery dragons were frequently sighted in the skies between Sachsenfeld, Schwarzenberg and Wildenau.",
        "Kleines Dorf, das 1240 an das Kloster Grünhain kam und 1548 nur fünf Höfe zählte. Das Rittergut, das "
        "man später zum Schloss umbaute, wird erst 1551 erwähnt. Sage: Zwischen Sachsenfeld, Schwarzenberg und "
        "Wildenau wurden häufig Irrlichter und feurige Drachen am Himmel gesichtet." },
    { "Beierfeld",
        "Recorded since 1230, with an equally old church that attracted pilgrims. The village lived mainly from "
        "farming, though there was also mining in the vicinity: silver is first attested in 1480.",
        "Seit 1230 belegt, ebenso alt ist die Kirche, die als Wallfahrtsort diente. Das Dorf lebte vorwiegend "
        "von der Landwirtschaft, doch wurde in der Umgebung auch Bergbau betrieben: Silber ist erstmals für 1480 "
        "bezeugt." },
    { "Bernsbach",
        "Recorded since 1240, although the village had no church of its own until 1681. The old mining pits to "
        "the east most probably date back to the Middle Ages. Legend: many a traveller on the road to Beierfeld "
        "has encountered a headless rider.",
        "Seit 1240 belegt, eine eigene Kirche erhielt der Ort jedoch erst 1681. Die alten Pingen im Osten gehen "
        "mit großer Wahrscheinlichkeit auf das Mittelalter zurück. Sage: Auf der Straße nach Beierfeld ist "
        "vielen ein kopfloser Reiter begegnet." },
    { "Lauter",
        "Founded towards the end of the 12th century on the road from Schneeberg to Schwarzenberg. Legend: "
        "shortly before Christmas 1695 a goblin took up residence in the tavern, scratching and knocking night "
        "after night and robbing the children of their sleep.",
        "Gegen Ende des 12. Jahrhunderts an der Straße von Schneeberg nach Schwarzenberg entstanden. Sage: Kurz "
        "vor Weihnachten 1695 nistete sich im Wirtshaus ein Kobold ein, der Nacht für Nacht kratzte und klopfte "
        "und die Kinder um den Schlaf brachte." },
    { "Bermsgrün",
        "First recorded in 1448, with two rows of farmsteads. Legend: a woman came across neatly piled little "
        "heaps of bark in the forest and took a few home as playthings for her children. There, the bark had "
        "turned into coins. She hurried back for the rest, but it had vanished.",
        "Erstmals 1448 erwähntes Dorf mit zwei Hofreihen. Sage: Eine Frau entdeckte im Wald sorgsam "
        "aufgeschichtete Häufchen aus Rinde und nahm einige davon als Spielzeug für ihre Kinder mit. Zu Hause "
        "hatte sich die Rinde in Münzen verwandelt. Als sie zurückeilte, um auch den Rest zu holen, war er "
        "verschwunden." },
    { "Pöhla",
        "Recorded together with its mines since 1406. Unlike the linear villages around it, Pöhla is a tight "
        "cluster of houses, two of whose farms stood out for their size in 1495. Legend: at midnight a ghostly "
        "funeral procession passes through the forest below the village. Those who meet it are rooted to the "
        "spot, unless they happen to carry a lit cigar. In 1450, admittedly, this is of little help.",
        "Seit 1406 mitsamt seinen Bergwerken bezeugt. Anders als in den umliegenden Reihendörfern stehen die "
        "Häuser dicht gedrängt, zwei Höfe stachen 1495 durch ihre Größe hervor. Sage: Um Mitternacht zieht ein "
        "gespenstischer Leichenzug durch den Wald unterhalb des Dorfes. Wer ihm begegnet, erstarrt, es sei denn, "
        "er hat eine brennende Zigarre bei sich. Im Jahr 1450 ist das freilich keine Hilfe." },
    { "Breitenbrunn",
        "High up in the forest and first recorded in 1380, the village began with just ten families. They had "
        "come for the tin: an ore washery and a smelter are attested in 1413. By 1533 the village had grown to "
        "25 farms.",
        "Das hoch im Wald gelegene, 1380 erstmals erwähnte Dorf zählte anfangs nur zehn Familien. Sie kamen des "
        "Zinns wegen: Für 1413 sind eine Erzwäsche und eine Schmelzhütte belegt. Bis 1533 war der Ort auf 25 "
        "Höfe angewachsen." },
    { "Schwarzbach",
        "Recorded since 1240, burnt down in 1322 and rebuilt. A typical forest village of its kind: behind each "
        "farmstead in the row, a long strip of land extends up the slope. Property boundaries still follow this "
        "pattern today.",
        "Seit 1240 belegt, 1322 niedergebrannt und wieder aufgebaut. Typisches Waldhufendorf: Hinter jedem der "
        "aufgereihten Höfe zieht sich ein langer Flurstreifen den Hang hinauf. Die heutigen Flurstücke folgen "
        "noch immer diesem Zuschnitt." },
    { "Hermannsdorf",
        "Laid out in the 13th century, initially with 20 farms in two rows. Its chapel was destroyed by the "
        "Hussites in 1429. Legend: the village is named after the nobleman Hermann, whose three sons founded "
        "Sehma, Walthersdorf and Konradsdorf.",
        "Im 13. Jahrhundert mit zunächst 20 Höfen in zwei Reihen angelegt. Die Kapelle wurde 1429 von den "
        "Hussiten zerstört. Sage: Namensgeber war der Edelmann Hermann, dessen drei Söhne die Dörfer Sehma, "
        "Walthersdorf und Konradsdorf gründeten." },
    { "Altes Vorwerk",
        "The home farm of the castle far surpassed the farms of the surrounding villages: it comprised more than "
        "30 hectares, mostly sown with oats, together with meadows along the river.",
        "Der Wirtschaftshof der Burg übertraf die Bauernhöfe der umliegenden Dörfer bei weitem: Zu ihm gehörten "
        "über 30 Hektar Land, überwiegend mit Hafer bestellt, sowie Wiesen am Fluss." },
    { "Wüstung Crandorf",
        "A deserted village, probably founded around 1189 by settlers from Franconia. A single farm remained in "
        "1380 and none in 1464, but by 1531 the site had been resettled. The long strips of its fields can still "
        "be traced in the terrain. Legend: refugees from the Hussite wars eked out a living here as charcoal "
        "burners. Their low huts, the \"Kohl-Cram\", gave the village its name.",
        "Vermutlich um 1189 von fränkischen Siedlern angelegt und später aufgegeben: 1380 bestand noch ein "
        "einziger Hof, 1464 keiner mehr. Noch vor 1531 wurde der Ort neu besiedelt. Die langen Ackerstreifen "
        "zeichnen sich bis heute im Gelände ab. Sage: Flüchtlinge der Hussitenkriege schlugen sich hier als "
        "Köhler durch. Ihre niedrigen Hütten, der \"Kohl-Cram\", gaben dem Dorf seinen Namen." },
    { "Hammer Erla",
        "An ironworks recorded since 1380. A weir diverts the Schwarzwasser into the millrace, where water "
        "wheels drive the bellows and the heavy forge hammer. The estate also includes an orchard, meadows and "
        "fields. Its ore probably came from the nearby Roter Berg. The place is named after the alders lining "
        "the river, and its ironworking tradition spans more than 600 years.",
        "Seit 1380 bezeugtes Hammerwerk. Ein Wehr leitet das Schwarzwasser in den Hammergraben, dessen "
        "Wasserräder Blasebälge und Schmiedehammer antreiben. Zum Gut gehören außerdem Obstgarten, Wiesen und "
        "Felder. Das Erz stammte vermutlich vom nahen Roten Berg. Benannt ist der Ort nach den Erlen am Ufer, "
        "und seine Tradition der Eisenverarbeitung reicht mehr als 600 Jahre zurück." },
    { "Raschauer Hammer",
        "An ironworks recorded since 1401, and owned by Grünhain monastery from about 1402 until 1475. Its exact "
        "site is unknown, the location shown on this map is conjectural.",
        "Seit 1401 bezeugtes Hammerwerk, das von etwa 1402 bis 1475 zum Kloster Grünhain gehörte. Sein genauer "
        "Standort ist nicht überliefert, die Lage auf dieser Karte beruht auf einer Vermutung." },
    { "Schmelzhütte am Glasberg",
        "A silver and lead smelter of the mid-15th century, probably owned by the monastery. Archaeologists "
        "uncovered its remains where the salt road crosses the brook. Legend: near the abbot's hammer, the ghost "
        "of a monk pushes drunkards into the water.",
        "Silber- und Bleihütte aus der Mitte des 15. Jahrhunderts, vermutlich im Besitz des Klosters. "
        "Archäologen legten ihre Überreste an der Stelle frei, an der die Salzstraße den Bach quert. Sage: Nahe "
        "dem Hammer des Abtes stößt der Geist eines Mönchs Betrunkene ins Wasser." },
    { "Zeche Roter Berg",
        "The \"red mountain\" has been the foremost iron mine of the area since the 13th century. As a red and a "
        "yellow vein reach the surface, the ore was first extracted from open pits, the older of which are "
        "already overgrown. In later times it supplied eleven ironworks, and gave rise to a saying: the "
        "Rothenberg makes the hammer master rich, and the miner red.",
        "Seit dem 13. Jahrhundert die bedeutendste Eisenerzgrube der Umgebung. Weil ein roter und ein gelber "
        "Erzgang bis an die Oberfläche reichen, wurde zunächst im Tagebau gefördert. Die älteren Pingen sind "
        "bereits wieder überwachsen. Später versorgte der Berg elf Hammerwerke, und der Volksmund wusste: Der "
        "Rothenberg macht den Hammerherrn reich und den Bergmann rot." },
    { "Zeche Fürstenberg",
        "From 1471 onwards the monastery had this site worked, probably for marble and lime. The age of the pits "
        "remains uncertain.",
        "Ab 1471 ließ das Kloster hier graben, vermutlich nach Marmor und Kalk. Das Alter der Pingen ist "
        "ungeklärt." },
    { "Zechen bei Bernsbach",
        "A line of old mining pits, clearly dating from before 1600 and very probably from the Middle Ages. "
        "Mines of the period were modest affairs: a shaft, a spoil heap, and a hut of boards on top.",
        "Pingenzug, der nachweislich vor 1600 und sehr wahrscheinlich schon im Mittelalter entstand. Die Gruben "
        "jener Zeit waren bescheiden: ein Schacht, eine Halde und darüber eine Bretterhütte, die Kaue." },
    { "Zinngruben bei Breitenbrunn",
        "Breitenbrunn owes its first mention to tin: in 1380 the rights to a mine here were granted anew. "
        "Hundreds of pits still line the veins in the forest today. Mining continued for centuries, however, and "
        "nobody knows which of them were already there in 1450.",
        "Dem Zinn verdankt Breitenbrunn seine erste Erwähnung: 1380 wurden hier die Rechte an einem Bergwerk neu "
        "vergeben. Hunderte Pingen reihen sich im Wald noch heute entlang der Erzgänge. Gegraben wurde "
        "allerdings über Jahrhunderte, und welche davon 1450 schon bestanden, weiß niemand." },
    { "Scheibenberg",
        "The remnant of a lava flow, renowned for its basalt columns, the so-called organ pipes. Legend: a cave "
        "in the mountain is home to the dwarf king Oronomossan. On a cold winter's day a poor girl carried him "
        "home in her basket, nearly collapsing under the weight. When she looked inside, she found nothing but a "
        "lump of pure silver.",
        "Überrest eines Lavastroms, bekannt für seine Basaltsäulen, die sogenannten Orgelpfeifen. Sage: In einer "
        "Höhle des Berges haust der Zwergenkönig Oronomossan. An einem kalten Wintertag trug ihn ein armes "
        "Mädchen in seinem Korb nach Hause und brach unter der Last beinahe zusammen. Als es hineinblickte, lag "
        "darin nur noch ein Klumpen gediegenen Silbers." },
    { "Spiegelwald",
        "Originally called \"Spähwald\", or lookout forest: the roads to Bohemia may have been watched from here "
        "around 1200. Legend: the Sorbs once worshipped their gods on this height. The first observation tower "
        "was inaugurated in 1881 by the king of Saxony.",
        "Der Name lautete ursprünglich \"Spähwald\", möglicherweise wurden von hier aus um 1200 die Straßen nach "
        "Böhmen überwacht. Sage: Auf der Höhe huldigten einst die Sorben ihren Göttern. Den ersten Aussichtsturm "
        "weihte 1881 der König von Sachsen ein." },
    { "Hoher Hahn",
        "The \"high rooster\" rises above Bermsgrün and commands wide views. In the names of other mountains, "
        "\"Hahn\" derives from an old word for a grove. The theory that such places were once sacred groves is, "
        "however, considered highly doubtful.",
        "Aussichtsberg oberhalb von Bermsgrün. In anderen Bergnamen geht \"Hahn\" auf ein altes Wort für Hain "
        "zurück. Die daraus abgeleitete Deutung solcher Berge als heilige Haine gilt jedoch als äußerst "
        "fragwürdig." },
    { "Hohe Henne",
        "The \"high hen\", immediate neighbour of the Hoher Hahn, the \"high rooster\". Fir and spruce dominate "
        "the forests here, the beeches having probably fallen victim to charcoal burning and grazing cattle.",
        "Unmittelbarer Nachbar des Hohen Hahns. In den hiesigen Wäldern überwiegen Tannen und Fichten, die "
        "Buchen dürften der Köhlerei und der Waldweide zum Opfer gefallen sein." },
    { "Morgenleithe",
        "\"Leite\" denotes a slope, and \"Morgen\" the direction of the sunrise, a fitting name in view of the "
        "mountain's steep eastern flank. It has two summits, and has been crowned by a tower since 1922.",
        "\"Leite\" bezeichnet einen Hang und \"Morgen\" die Himmelsrichtung des Sonnenaufgangs, ein treffender "
        "Name angesichts der steilen Ostflanke. Der Berg besitzt zwei Gipfel und trägt seit 1922 einen "
        "Aussichtsturm." },
    { "Großer Hemmberg",
        "The high south remained the last great expanse of unbroken forest at a time when cattle, charcoal "
        "burning, resin tapping and logging had already torn wide gaps around the villages.",
        "Der hoch gelegene Süden blieb das letzte große geschlossene Waldgebiet, während Viehweide, Köhlerei, "
        "Harzgewinnung und Holzeinschlag rings um die Dörfer bereits große Lücken gerissen hatten." },
    { "Ochsenkopf",
        "The \"ox head\", a remote summit deep in the forest. The village of Rittersgrün below it does not yet "
        "exist in 1450: its first house was built only in 1534 or 1535.",
        "Abgelegener Gipfel tief im Wald. Das unterhalb gelegene Rittersgrün existiert 1450 noch nicht, sein "
        "erstes Haus entstand erst 1534 oder 1535." },
    { "Schatzenstein",
        "The source of the river Zwönitz, with cliffs up to 10 m high. Legend: travelling folk who camped in the "
        "forest divided their treasures, their \"Schätze\", at this rock, and so gave the mountain its name.",
        "Quellgebiet der Zwönitz mit bis zu 10 m hohen Felswänden. Sage: Fahrendes Volk, das im Wald lagerte, "
        "teilte an diesem Felsen seine Schätze unter sich auf und gab dem Berg so seinen Namen." },
    { "Katzenstein",
        "The \"cat's rock\", set amid tall stands of fir, spruce and beech. For more than a century, resin was "
        "harvested in the forests of Schwarzenberg by scraping it from the trunks.",
        "Inmitten hochstämmiger Tannen, Fichten und Buchen gelegen. In den Schwarzenberger Wäldern wurde über "
        "ein Jahrhundert lang Harz gewonnen, indem man es von den Stämmen kratzte." },
};

static const entry_t churches[] = {
    { "Schwarzenberg",
        "The old town church on the lower market, with its steep roof, ridge turret and adjoining graveyard "
        "inside the town wall, was lost to fire in 1649. The large church standing beside the castle today was "
        "built between 1690 and 1699.",
        "Die alte Stadtkirche am unteren Markt, mit steilem Dach, Dachreiter und angrenzendem Friedhof innerhalb "
        "der Stadtmauer, fiel 1649 einem Brand zum Opfer. Die große Kirche, die heute neben dem Schloss steht, "
        "entstand zwischen 1690 und 1699." },
    { "Grünhain",
        "Saint Nicholas. A drawing of 1627 shows the previous building with a west tower and tall windows. The "
        "present church dates from 1812.",
        "St. Nikolaus. Eine Zeichnung von 1627 zeigt den Vorgängerbau mit Westturm und hohen Fenstern. Die "
        "heutige Kirche stammt aus dem Jahr 1812." },
    { "Elterlein",
        "Saint Lawrence, set in a round churchyard on the brow of the hill. The present church was begun in "
        "1481, the appearance of its predecessor is unknown.",
        "St. Laurentius, umgeben von einem runden Kirchhof an der Hangkante. Mit dem Bau der heutigen Kirche "
        "wurde 1481 begonnen, das Aussehen ihrer Vorgängerin ist nicht überliefert." },
    { "Raschau",
        "A Romanesque church of 1206, a mere 12 m long and 10 m wide, with a rounded apse for the altar. The "
        "larger choir was added around 1500.",
        "Romanische Kirche von 1206, lediglich 12 m lang und 10 m breit, mit runder Altarapsis. Der größere Chor "
        "wurde um 1500 angefügt." },
    { "Markersbach",
        "Saint Barbara ranks among the oldest churches of the Ore Mountains. Its vaulted choir dates from the "
        "second half of the 15th century. A drawing of about 1535 shows whitewashed walls, a pointed ridge "
        "turret, and a churchyard wall with a gatehouse.",
        "St. Barbara zählt zu den ältesten Kirchen des Erzgebirges. Der gewölbte Chor stammt aus der zweiten "
        "Hälfte des 15. Jahrhunderts. Eine Zeichnung aus der Zeit um 1535 zeigt weiß verputzte Wände, einen "
        "spitzen Dachreiter und eine Kirchhofsmauer mit Torhaus." },
    { "Beierfeld",
        "A long and narrow building of about 1220 to 1230, once a destination for pilgrims. It was remodelled in "
        "1607.",
        "Schmaler, langgestreckter Bau aus den Jahren um 1220 bis 1230, der als Wallfahrtskirche diente. 1607 "
        "wurde er umgestaltet." },
    { "Lauter",
        "A small church built around 1250, which gave way to a new one in 1628.",
        "Um 1250 errichtete kleine Kirche, die 1628 einem Neubau wich." },
    { "Grünstädtel",
        "A chapel recorded in 1460. The present church was built in 1723.",
        "1460 erwähnte Kapelle. Die heutige Kirche wurde 1723 erbaut." },
    { "Breitenbrunn",
        "For a long time the village had only a chapel. It acquired a church of its own in the second half of "
        "the 16th century.",
        "Zunächst verfügte das Dorf nur über eine Kapelle, eine eigene Kirche erhielt es erst in der zweiten "
        "Hälfte des 16. Jahrhunderts." },
};

static const entry_t landmarks[] = {
    { "Eduardslinde",
        "With roots up to 5 m long, this ancient linden clasps the rock \"like an eagle its prey\". Its trunk "
        "now measures 6.65 m in girth. One map dates it to 1320, which would make it a sizeable tree by 1450. It "
        "was never planted by human hand, and is far older than its name.",
        "Mit bis zu 5 m langen Wurzeln umklammert die alte Linde den Felsen, \"wie ein Adler seine Beute\". Ihr "
        "Stamm misst heute 6,65 m im Umfang. Eine Karte datiert sie auf 1320, demnach wäre sie 1450 bereits ein "
        "stattlicher Baum gewesen. Gepflanzt wurde sie nie, und ihren Namen erhielt sie erst Jahrhunderte später." },
    { "Galgenberg",
        "The \"gallows hill\" was one of five places of justice in the lordship of Schwarzenberg, equipped with "
        "a judge's seat, a gallows and wheels. Such sites were set on open hills, in full view of the roads. "
        "Neither the appearance nor the age of this one is recorded. Gallows of three posts joined by beams were "
        "common.",
        "Hier befand sich eine der fünf Gerichtsstätten der Herrschaft Schwarzenberg, ausgestattet mit "
        "Dingstuhl, Galgen und Rädern. Solche Stätten lagen auf freien, von den Straßen aus weithin sichtbaren "
        "Anhöhen. Aussehen und Entstehungszeit der hiesigen Anlage sind nicht überliefert. Verbreitet waren "
        "Galgen aus drei Pfosten mit verbindenden Querbalken." },
    { "Steinerne Brücke",
        "Below the castle, the old road to Annaberg crosses the Schwarzwasser, at first by a ford and later by a "
        "wooden bridge. The name \"stone bridge\" is not attested until 1574, so in 1450 the crossing was "
        "probably still made of timber. The surviving structure, with two arches and a massive central pier with "
        "an icebreaker, is one of the oldest bridges in the western Ore Mountains.",
        "Unterhalb der Burg quert der alte Weg nach Annaberg das Schwarzwasser, zuerst durch eine Furt, später "
        "über eine Holzbrücke. Als \"Steinerne Brücke\" ist der Übergang erst 1574 belegt, 1450 dürfte er also "
        "noch aus Holz gewesen sein. Das erhaltene Bauwerk mit zwei Bögen und mächtigem Mittelpfeiler samt "
        "Eisbrecher gehört zu den ältesten Brücken des Westerzgebirges." },
    { "Weiße Frau",
        "This column of white marble was erected only in 1794, as the final stone of an extensive forest survey. "
        "Legend: a white lady, abandoned by her husband, awaits him here at midnight and breaks into loud lament.",
        "Die weiße Marmorsäule wurde erst 1794 aufgestellt, als letzter Stein einer umfangreichen "
        "Waldvermessung. Sage: Eine von ihrem Gemahl verlassene weiße Frau erwartet ihn hier um Mitternacht und "
        "bricht in lautes Wehklagen aus." },
    { "Dudelskirche",
        "The ruined church of Saint Oswald, endowed in 1514 by an abbot of Grünhain and never completed. Legend: "
        "the haughty Caspar Klinger had to build it in atonement for a murder. When he rang the bell for the "
        "first time, in the midst of a thunderstorm, he was struck by lightning and the church went up in flames.",
        "Ruine der Kirche St. Oswald, 1514 von einem Abt des Klosters Grünhain gestiftet und nie vollendet. "
        "Sage: Der hochmütige Caspar Klinger musste sie als Sühne für einen Mord errichten. Als er während eines "
        "Gewitters zum ersten Mal die Glocke läutete, traf ihn der Blitz, und die Kirche ging in Flammen auf." },
    { "Prinzenraub",
        "In July 1455 the knight Kunz von Kauffungen abducted two princes from Altenburg castle. Legend: he was "
        "picking berries here for young Albrecht when the charcoal burner Georg Schmidt came by with his dog. "
        "The boy whispered his identity, whereupon Schmidt felled the knight with his poker and fellow burners "
        "rushed to his aid.",
        "Im Juli 1455 entführte der Ritter Kunz von Kauffungen zwei Prinzen aus dem Altenburger Schloss. Sage: "
        "Als er hier für den jungen Albrecht Beeren pflückte, kam der Köhler Georg Schmidt mit seinem Hund des "
        "Weges. Der Knabe gab sich ihm flüsternd zu erkennen, worauf Schmidt den Ritter mit der Schürstange "
        "niederschlug und weitere Köhler zu Hilfe eilten." },
    { "Grundtümpel",
        "Legend: women, men and horses have been seen in this whirlpool, which is as large as a room. A stray "
        "white horse once helped a farmer with his ploughing. When he wished to call it a day, the animal bolted "
        "into the pool, taking the plough and his own horse with it.",
        "Sage: In dem stubengroßen Strudel erschienen Frauen, Männer und Pferde. Einst half ein herrenloser "
        "Schimmel einem Bauern beim Pflügen. Als dieser Feierabend machen wollte, stürmte das Tier samt Pflug "
        "und Ackergaul in den Tümpel davon." },
    { "Winselmutter",
        "Legend: at midnight a wailing shadow hurries up and down the Oswaldsbach. A young man had drowned "
        "himself here over a broken promise. His mother searched for him for seven days before she, too, died. "
        "Her search continues to this day.",
        "Sage: Um Mitternacht irrt eine wehklagende Schattengestalt am Oswaldsbach umher. Ein junger Mann hatte "
        "sich hier eines gebrochenen Versprechens wegen ertränkt. Sieben Tage lang suchte ihn seine Mutter, dann "
        "starb auch sie. Ihre Suche dauert bis heute an." },
    { "Steinernes Herz",
        "Legend: the owner of the mine \"Trau auf Gott\" promised half of the silver to the miner who struck it. "
        "When one of them succeeded, he slew him in the shaft. The silver vanished at once, and the murderer's "
        "heart turned into a huge stone in the Schwarzwasser.",
        "Sage: Der Besitzer der Grube \"Trau auf Gott\" versprach dem Bergmann, der auf Silber stoße, die Hälfte "
        "des Fundes. Als es einem von ihnen gelang, erschlug er ihn im Schacht. Augenblicklich verschwand das "
        "Silber, und das Herz des Mörders verwandelte sich in einen gewaltigen Stein im Schwarzwasser." },
    { "Gespenstischer Bergmann",
        "Legend: a rock beside the brook between Rittersgrün and Pöhla is haunted by the ghost of a miner, a "
        "burning lamp upon his head. He strikes terror into those who pass by night, and hurls them into the "
        "water.",
        "Sage: An einem Felsen am Bach zwischen Rittersgrün und Pöhla geht der Geist eines Bergmanns um, auf dem "
        "Kopf ein brennendes Grubenlicht. Nächtliche Wanderer versetzt er in Angst und Schrecken und stößt sie "
        "ins Wasser." },
    { "Zwei weiße Pudel",
        "Legend: on certain evenings two white poodles with glowing eyes sit beside the path to Pöhla, bound by "
        "a chain of fire. White animals were regarded as harbingers of death.",
        "Sage: An manchen Abenden sitzen am Weg nach Pöhla zwei weiße Pudel mit glühenden Augen, an eine feurige "
        "Kette gelegt. Weiße Tiere galten als Vorboten des Todes." },
    { "Mann an der Erbisleite",
        "Legend: when a labourer came to drink at this spring one noon in 1632, an ugly stranger lying beside it "
        "left his greeting unanswered. On the way back the figure leapt upon him and squeezed him black and "
        "blue. The man was ill for eight weeks.",
        "Sage: Als ein Arbeiter im Jahr 1632 zur Mittagszeit an dieser Quelle trinken wollte, lag daneben ein "
        "hässlicher Fremder, der seinen Gruß unerwidert ließ. Auf dem Rückweg sprang ihn die Gestalt an und "
        "drückte ihn grün und blau. Acht Wochen lang lag der Mann danach krank." },
    { "Heilbrunnen",
        "In 1684 a spring suddenly burst forth in the middle of the road as the congregation was walking home "
        "from church, and was soon credited with the power to heal all ills. Some saw better after using it, "
        "others worse. Legend: so much mischief was made with the water that the spring lost its power and ran "
        "dry.",
        "1684 brach beim Heimweg der Kirchgänger mitten auf der Straße eine Quelle hervor, der man alsbald "
        "Heilkraft gegen jedes Leiden zuschrieb. Manche sahen nach ihrer Anwendung besser, andere schlechter. "
        "Sage: Weil mit dem Wasser allerlei Unfug getrieben wurde, verlor die Quelle ihre Kraft und versiegte." },
    { "Die Kutte",
        "Legend: on a hot day a monk from Grünhain settled down in the forest, only to leap up again with a cry: "
        "a spike of pure silver was jutting from the ground. He marked the spot with his habit, the \"Kutte\", "
        "which gave the mine its name.",
        "Sage: An einem heißen Tag ließ sich ein Grünhainer Mönch im Wald nieder und fuhr mit einem Aufschrei "
        "wieder hoch, denn aus dem Boden ragte eine Zacke gediegenen Silbers. Die Fundstelle markierte er mit "
        "seiner Kutte, die der Grube ihren Namen gab." },
};

static const char* const kilns[][NUM_LANGS] = {
    { "A charcoal kiln, or \"Meiler\": billets of wood are stacked upright in two or three layers around a "
        "central shaft. A cover of twigs, leaves and black earth over the rounded cone ensures that the wood "
        "does not burn, but turns into charcoal.",
        "Kohlenmeiler: Rings um einen zentralen Schacht werden Holzscheite in zwei oder drei Lagen aufgestellt. "
        "Eine dichte Decke aus Reisig, Laub und schwarzer Erde über dem gerundeten Kegel sorgt dafür, dass das "
        "Holz nicht verbrennt, sondern verkohlt." },
    { "The burners judge the progress of the kiln by the colour of its smoke: white at first, then grey and "
        "yellow. Once it rises thin and blue, the charcoal is ready.",
        "Den Fortgang der Verkohlung lesen die Köhler an der Farbe des Rauchs ab: Anfangs ist er weiß, später "
        "grau und gelb. Steigt er nur noch dünn und bläulich auf, ist die Holzkohle gar." },
    { "A large kiln burns for three to four weeks and has to be watched around the clock, since a single hole "
        "in the cover can send it up in flames. The burners therefore live right beside it, in a hut of poles, "
        "bark and turf.",
        "Ein großer Meiler brennt drei bis vier Wochen und muss rund um die Uhr bewacht werden, denn schon ein "
        "Loch in der Decke kann ihn in Flammen aufgehen lassen. Die Köhler hausen deshalb direkt daneben in "
        "einer Hütte aus Stangen, Rinde und Grassoden." },
    { "Only charcoal provides the heat required to smelt iron. Around 1560, Hammer Erla alone consumed 2500 "
        "cubic metres of wood a year. In 1450 the mountain forest is still largely intact, but this will soon "
        "change.",
        "Nur Holzkohle liefert die Hitze, die zum Schmelzen von Eisen erforderlich ist. Allein der Hammer Erla "
        "verbrauchte um 1560 jährlich 2500 Kubikmeter Holz. Im Jahr 1450 ist der Bergwald noch weitgehend "
        "intakt, doch das wird sich bald ändern." },
    { "Kiln sites were used time and again, as they were level and dry, and their old black earth made the "
        "best cover. The circular platforms can still be made out in the forests of today: archaeologists have "
        "counted more than 150 in one part of the eastern Ore Mountains alone.",
        "Meilerplätze wurden über lange Zeit immer wieder genutzt, da sie eben und trocken waren und die alte, "
        "mit Kohle durchsetzte Erde die beste Abdeckung ergab. Die kreisrunden Podien sind in den heutigen "
        "Wäldern noch erkennbar: Allein in einem Teil des Osterzgebirges zählten Archäologen über 150 davon." },
    { "In times of danger the burners had an alarm signal of their own: they struck an axe with a large knife. "
        "All who heard it hurried to help, armed with axes and pokers.",
        "In Gefahr verständigten sich die Köhler durch ein eigenes Alarmsignal: Sie schlugen mit einem großen "
        "Messer gegen eine Axt. Wer es vernahm, eilte mit Axt und Schürstange zu Hilfe." },
};

static const entry_t rocks[] = {
    { "Eduardstein",
        "A small rock above the Schwarzwasser, held together by the roots of an old linden. Its name probably "
        "dates from the 19th century and recalls Eduard Breitfeld, an owner of the ironworks in the valley. No "
        "legend appears to be attached to it.",
        "Kleiner Felsen über dem Schwarzwasser, zusammengehalten vom Wurzelwerk einer alten Linde. Der Name "
        "dürfte aus dem 19. Jahrhundert stammen und auf Eduard Breitfeld zurückgehen, einen Besitzer des "
        "Eisenwerks im Tal. Eine Sage ist zu diesem Felsen offenbar nicht überliefert." },
    { "Bärenhöhle",
        "The \"bear's cave\". The last bear in the area was shot here in 1702. In 1450, bears, wolves and lynxes "
        "still roamed these forests.",
        "1702 wurde hier der letzte Bär erlegt. Um 1450 streiften noch Bären, Wölfe und Luchse durch die Wälder." },
    { "Ottenstein",
        "Legend: Count Otto von Siebeneichen courted the daughter of a knight of the castle. After her death he "
        "spent the rest of his days on this rock as a hermit. According to another interpretation, the name "
        "recalls one of the emperors called Otto.",
        "Sage: Graf Otto von Siebeneichen warb um die Tochter eines Burgritters. Nach ihrem Tod verbrachte er "
        "den Rest seines Lebens als Einsiedler auf diesem Felsen. Einer anderen Deutung zufolge erinnert der "
        "Name an einen der Kaiser namens Otto." },
    { "Totenstein",
        "The \"rock of the dead\". Legend: fleeing from a dragon, the knight Georg attempted to leap from here "
        "to the Ottenstein on the opposite side of the valley. He plunged into the Schwarzwasser and met his "
        "death.",
        "Sage: Auf der Flucht vor einem Drachen wagte Ritter Georg von hier aus den Sprung zum Ottenstein auf "
        "der gegenüberliegenden Talseite. Er stürzte in das Schwarzwasser und fand den Tod." },
    { "Teufelstein",
        "The \"devil's rock\". Legend: a monk from Grünhain came upon an army here and gambled away the "
        "candlestick of his monastery. The abbot, happening upon the scene, cursed the entire company, and with "
        "a clap of thunder the monk and the soldiers turned to stone.",
        "Sage: Ein Grünhainer Mönch stieß hier auf ein Heer und verspielte den Leuchter seines Klosters. Der "
        "hinzukommende Abt verfluchte die ganze Runde, worauf Mönch und Soldaten unter einem Donnerschlag zu "
        "Stein erstarrten." },
    { "Turban",
        "Together with Schiefer Zahn and Felsglocke, one of a group of three striking forest rocks, 20 to 25 m "
        "high.",
        "Bildet zusammen mit Schiefem Zahn und Felsglocke eine Gruppe von drei markanten, 20 bis 25 m hohen "
        "Waldfelsen." },
    { "Schiefer Zahn",
        "The \"crooked tooth\". Together with Turban and Felsglocke, one of a group of three striking forest "
        "rocks, 20 to 25 m high.",
        "Bildet zusammen mit Turban und Felsglocke eine Gruppe von drei markanten, 20 bis 25 m hohen Waldfelsen." },
    { "Felsglocke",
        "The \"rock bell\". Together with Turban and Schiefer Zahn, one of a group of three striking forest "
        "rocks, 20 to 25 m high.",
        "Bildet zusammen mit Turban und Schiefem Zahn eine Gruppe von drei markanten, 20 bis 25 m hohen "
        "Waldfelsen." },
    { "Orgelpfeifen",
        "The \"organ pipes\", mostly six-sided columns of basalt, formed as a lava flow cooled. The cliff owes "
        "its present height mainly to a quarry, which closed in 1936.",
        "Überwiegend sechseckige Basaltsäulen, die beim Erkalten eines Lavastroms entstanden. Ihre heutige Höhe "
        "verdankt die Felswand vor allem einem Steinbruch, der 1936 stillgelegt wurde." },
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
        "The round keep dates from the 12th or 13th century. Its walls are 3.4 m thick, and the entrance lies "
        "high above the ground. At 17.5 m it was two storeys lower than today. A wooden drawbridge spans the "
        "ditch cut into the rock. The onion dome and the large windows are additions of about 1555.",
        "Der runde Bergfried stammt aus dem 12. oder 13. Jahrhundert. Seine Mauern sind 3,4 m stark, der Zugang "
        "liegt hoch über dem Boden. Mit 17,5 m war er zwei Stockwerke niedriger als heute. Eine hölzerne "
        "Zugbrücke überspannt den in den Fels geschlagenen Graben. Zwiebelhaube und große Fenster sind Zutaten "
        "aus der Zeit um 1555."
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
        "Like most rocks of the area, a nearly black, moss-covered wall on a steep slope.",
        "Wie die meisten Felsen der Gegend eine beinahe schwarze, moosbewachsene Wand in steiler Hanglage."
    );
}
