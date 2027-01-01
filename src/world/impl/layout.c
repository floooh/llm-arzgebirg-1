// LLM maintained
//
// The positions of towns, villages, mines, mountains, landmarks and roads, the real ones where they are known. This
// file is only data, and a few functions to read it.
//
// All positions are UTM coordinates in meters, measured in old and new maps. They are converted when the world is
// built, see coords_from_utm() and line_from_utm(). So the numbers here can be compared directly with a map.
//
// The order of the points matters in some lines: houses are on the right side of a row, and the outside of a wall is on
// its right side, too. Where one wall ends and the next one starts there's a gate.
//
// The order of the lists matters, too: Schwarzenberg is the first place, and the most important roads come first,
// because later ones join them.
//
#include "world/impl/layout.h"
#include "world/settlement.h"
#include "world/impl/coords.h"
#include "world/impl/settlement_internal.h"

#define LINE(...) UTM_LINE(__VA_ARGS__)
#define ITEMS(name) name, COUNTOF(name)

//=== towns ====================================================================
// Schwarzenberg: a long market on a rock, the castle is at its east end
static const town_street_t schwarzenberg_streets[] = {
    { .line = LINE(
        { 342902, 5600696 }, { 342913, 5600715 }, { 342925, 5600734 }, { 342961, 5600747 }, { 342983, 5600734 },
        { 343022, 5600735 }, { 343067, 5600741 }, { 343103, 5600743 }
    ), .width = 4.4f },
    { .line = LINE(
        { 342979, 5600881 }, { 342980, 5600843 }, { 342996, 5600828 }, { 343014, 5600806 }, { 343013, 5600767 },
        { 342998, 5600736 }
    ), .width = 3.6f },
    { .line = LINE(
        { 343014, 5600799 }, { 343029, 5600799 }, { 343053, 5600777 }, { 343078, 5600761 }, { 343100, 5600747 }
    ), .width = 2.4f },
    { .line = LINE(
        { 342902, 5600696 }, { 342904, 5600672 }, { 342939, 5600644 }, { 342983, 5600636 }, { 343019, 5600640 },
        { 343067, 5600644 }, { 343089, 5600631 }, { 343111, 5600639 }, { 343156, 5600658 }, { 343256, 5600650 },
        { 343356, 5600647 }
    ), .width = 3.0f, .cottages = true },
    { .line = LINE({ 343019, 5600640 }, { 343016, 5600560 }, { 343030, 5600520 }), .width = 1.6f },
    { .line = LINE(
        { 342983, 5601000 }, { 342975, 5600900 }, { 342986, 5600853 }, { 343022, 5600838 }, { 343078, 5600833 },
        { 343200, 5600819 }, { 343300, 5600833 }, { 343439, 5600772 }, { 343467, 5600768 }, { 343489, 5600814 },
        { 343530, 5600890 }
    ), .width = 3.4f },
};
// the houses are on the right side
static const house_row_t schwarzenberg_rows[] = {
    { .line = LINE(
        { 342921, 5600719 }, { 342946, 5600738 }, { 342986, 5600727 }, { 343067, 5600731 }, { 343104, 5600734 }
    ), .depth = 11.0f },
    { .line = LINE({ 342971, 5600797 }, { 342914, 5600734 }), .depth = 12.0f },
    { .line = LINE({ 342969, 5600828 }, { 342971, 5600797 }), .depth = 9.0f },
    { .line = LINE({ 343063, 5600749 }, { 343023, 5600743 }, { 343003, 5600742 }), .depth = 10.0f },
    { .line = LINE({ 343021, 5600752 }, { 343022, 5600791 }), .depth = 10.0f },
    { .line = LINE({ 343086, 5600768 }, { 343044, 5600799 }), .depth = 8.0f },
    { .line = LINE({ 343122, 5600749 }, { 343084, 5600762 }), .depth = 9.0f },
};
// The outside is on the right. The wall stands on the edges of the rock, only the west side has no steep slope.
static const utm_line_t schwarzenberg_walls[] = {
    LINE(
        { 343146, 5600773 }, { 343116, 5600775 }, { 343085, 5600782 }, { 343058, 5600801 }, { 343025, 5600820 },
        { 343003, 5600834 }, { 342980, 5600843 }
    ),
    LINE(
        { 342980, 5600843 }, { 342939, 5600833 }, { 342919, 5600808 }, { 342900, 5600772 }, { 342902, 5600739 },
        { 342913, 5600715 }
    ),
    LINE(
        { 342913, 5600715 }, { 342920, 5600690 }, { 342937, 5600674 }, { 342958, 5600666 }, { 342991, 5600680 },
        { 343029, 5600693 }, { 343067, 5600702 }, { 343120, 5600716 }
    ),
};

// Grünhain: a long market on the slope, and the salt road north of it. No wall, only fences
static const town_street_t gruenhain_streets[] = {
    { .line = LINE(
        { 344400, 5605485 }, { 344537, 5605412 }, { 344642, 5605346 }, { 344729, 5605296 }, { 344767, 5605283 },
        { 344842, 5605225 }
    ), .width = 6.0f },
    { .line = LINE(
        { 344400, 5605683 }, { 344450, 5605600 }, { 344500, 5605550 }, { 344567, 5605504 }, { 344625, 5605450 },
        { 344700, 5605429 }, { 344792, 5605429 }, { 344880, 5605401 }
    ), .width = 4.0f, .cottages = true },
    // no houses at the wall of the monastery
    { .line = LINE({ 344880, 5605401 }, { 344950, 5605379 }, { 345004, 5605396 }), .width = 4.0f },
    { .line = LINE({ 344450, 5605600 }, { 344412, 5605550 }, { 344408, 5605488 }), .width = 2.6f },
    { .line = LINE({ 344842, 5605225 }, { 344900, 5605304 }, { 344946, 5605379 }), .width = 2.8f },
};
static const house_row_t gruenhain_rows[] = {
    { .line = LINE({ 344537, 5605398 }, { 344642, 5605331 }, { 344729, 5605279 }), .depth = 13.0f },
    { .line = LINE({ 344729, 5605311 }, { 344650, 5605361 }), .depth = 13.0f },
    { .line = LINE({ 344642, 5605367 }, { 344558, 5605418 }), .depth = 13.0f },
    { .line = LINE({ 344846, 5605250 }, { 344779, 5605292 }), .depth = 12.0f },
};
// Elterlein: a market with houses in the middle, the suburb is at the brook in the south
static const town_street_t elterlein_streets[] = {
    { .line = LINE(
        { 348933, 5605140 }, { 349020, 5605053 }, { 349060, 5605002 }, { 349080, 5604970 }, { 349107, 5604920 },
        { 349160, 5604860 }, { 349193, 5604823 }, { 349207, 5604817 }, { 349300, 5604743 }
    ), .width = 6.0f },
    { .line = LINE({ 348992, 5604977 }, { 349008, 5604993 }, { 349063, 5604995 }), .width = 4.0f },
    { .line = LINE({ 349063, 5605002 }, { 349083, 5605015 }, { 349113, 5605100 }), .width = 3.4f, .cottages = true },
    { .line = LINE({ 349083, 5605015 }, { 349120, 5604983 }, { 349173, 5604903 }, { 349207, 5604823 }), .width = 3.0f },
    { .line = LINE(
        { 349020, 5605053 }, { 348993, 5604960 }, { 349023, 5604897 }, { 349063, 5604850 }, { 349007, 5604740 },
        { 348993, 5604670 }, { 348980, 5604563 }
    ), .width = 3.0f, .cottages = true },
    { .line = LINE({ 349023, 5604897 }, { 348980, 5604823 }, { 348900, 5604757 }, { 348800, 5604563 }), .width = 3.0f },
};
static const house_row_t elterlein_rows[] = {
    { .line = LINE({ 349183, 5604899 }, { 349130, 5604989 }, { 349101, 5605020 }), .depth = 12.0f },
    { .line = LINE({ 349005, 5604961 }, { 349052, 5604980 }), .depth = 10.0f },
    { .line = LINE({ 349052, 5604980 }, { 349096, 5604913 }), .depth = 12.0f },
    { .line = LINE({ 349096, 5604913 }, { 349056, 5604867 }), .depth = 10.0f },
    { .line = LINE({ 349101, 5604911 }, { 349153, 5604847 }, { 349190, 5604809 }), .depth = 12.0f },
    { .line = LINE({ 349165, 5604869 }, { 349119, 5604925 }, { 349091, 5604971 }), .depth = 11.0f },
};
static const town_t towns[] = {
    {
        .streets = ITEMS(schwarzenberg_streets), .rows = ITEMS(schwarzenberg_rows), .walls = ITEMS(schwarzenberg_walls),
        .ditch = LINE(
            { 342957, 5600860 }, { 342932, 5600843 }, { 342912, 5600814 }, { 342890, 5600775 }, { 342891, 5600737 },
            { 342901, 5600719 }
        ),
        .church = { 342986, 5600804 }, .church_size = 0.85f, .market = { 342957, 5600758 }, .market_size = 7.0f,
        .hall = { 342988, 5600752 }, .hall_dir = { 0, 1 },
    },
    {
        .streets = ITEMS(gruenhain_streets), .rows = ITEMS(gruenhain_rows),
        .church = { 344757, 5605257 }, .church_size = 1.0f, .church_tower = true,
        .market = { 344638, 5605349 }, .market_size = 9.0f,
    },
    {
        .streets = ITEMS(elterlein_streets), .rows = ITEMS(elterlein_rows),
        .church = { 349120, 5605127 }, .church_size = 0.9f, .church_tower = true, .churchyard = 17.0f,
        .market = { 349093, 5604947 }, .market_size = 9.0f,
    },
};

// the wall of the monastery, with the entrance in the west. The outside is on the right
static const utm_line_t monastery_wall =
    LINE(
        { 345199, 5605258 }, { 345137, 5605252 }, { 345049, 5605248 }, { 345005, 5605252 }, { 344970, 5605261 },
        { 344946, 5605281 }, { 344944, 5605297 }, { 344957, 5605354 }, { 344960, 5605366 }, { 344982, 5605383 },
        { 345039, 5605392 }, { 345074, 5605395 }, { 345122, 5605394 }, { 345230, 5605392 }, { 345292, 5605383 },
        { 345321, 5605286 }, { 345279, 5605268 }, { 345199, 5605258 }
    );

//=== mines ====================================================================
// The tin field of Breitenbrunn, traced from the LIDAR survey. Nobody knows which pits already existed in 1450, and
// which ones were worked. See "Mines in the LIDAR survey" in docs/spec/places.md.
static const vein_t breitenbrunn_veins[] = {
    // the long row in the east, and the large group of pits south of it
    { .line = LINE({ 341655, 5595100 }, { 341805, 5595175 }, { 341980, 5595255 }), .width = 2.0f, .is_worked = true },
    { .line = LINE({ 341640, 5594990 }, { 341720, 5594970 }), .width = 30.0f, .is_worked = true },
    { .line = LINE({ 341750, 5595125 }, { 341768, 5595060 }), .width = 9.0f },
    { .line = LINE({ 341860, 5595075 }, { 341940, 5595100 }), .width = 6.0f },
    { .line = LINE({ 341940, 5595055 }, { 342000, 5595080 }), .width = 2.0f },
    { .line = LINE({ 342060, 5595142 }, { 342105, 5595162 }, { 342200, 5595215 }), .width = 3.0f },
    // on both sides of the road
    { .line = LINE({ 341400, 5595230 }, { 341485, 5595277 }), .width = 3.0f, .is_worked = true },
    { .line = LINE({ 341510, 5595282 }, { 341600, 5595317 }, { 341700, 5595362 }), .width = 2.0f },
    { .line = LINE({ 341435, 5595318 }, { 341460, 5595312 }), .width = 14.0f },
    { .line = LINE({ 341405, 5595225 }, { 341432, 5595200 }), .width = 10.0f },
    // in the west
    { .line = LINE({ 341210, 5595210 }, { 341345, 5595235 }), .width = 4.0f },
    { .line = LINE({ 341220, 5595220 }, { 341295, 5595280 }), .width = 2.0f },
    { .line = LINE({ 341140, 5595085 }, { 341205, 5595075 }), .width = 30.0f },
    { .line = LINE({ 341205, 5594990 }, { 341235, 5594975 }), .width = 14.0f },
    { .line = LINE({ 341225, 5594930 }, { 341252, 5594830 }), .width = 10.0f },
    // in the north
    { .line = LINE({ 341155, 5595467 }, { 341230, 5595495 }), .width = 2.0f },
    { .line = LINE({ 341150, 5595945 }, { 341270, 5595940 }, { 341420, 5595875 }), .width = 4.0f },
    { .line = LINE({ 341875, 5595275 }, { 342000, 5595340 }), .width = 2.0f },
    { .line = LINE({ 341900, 5595440 }, { 342030, 5595490 }), .width = 2.0f },
    { .line = LINE({ 342100, 5595507 }, { 342200, 5595540 }), .width = 2.0f },
    { .line = LINE({ 342075, 5595547 }, { 342195, 5595590 }), .width = 2.0f },
};

//=== places ===================================================================
// The first place must be Schwarzenberg.
static const place_plan_t places[] = {
    { "Schwarzenberg", PLACE_TOWN, LINE(
        { 342913, 5600715 }, { 342925, 5600734 }, { 342983, 5600732 }, { 343067, 5600740 }, { 343139, 5600743 },
        { 343242, 5600703 }
    ), .core = 44.0f, .mill = { 343030, 5600520 }, .town = &towns[0] },
    { "Elterlein", PLACE_TOWN, LINE(
        { 348933, 5605140 }, { 349020, 5605053 }, { 349103, 5604923 }, { 349193, 5604823 }
    ), .core = 56.0f, .town = &towns[2] },
    { "Grünhain", PLACE_TOWN, LINE(
        { 344400, 5605485 }, { 344537, 5605412 }, { 344642, 5605346 }, { 344767, 5605283 }
    ), .core = 52.0f, .town = &towns[1] },
    { "Kloster Grünhain", PLACE_MONASTERY, LINE({ 344954, 5605327 }, { 345321, 5605342 }), .core = 56.0f },
    { "Raschau", PLACE_VILLAGE, LINE(
        { 345400, 5599730 }, { 345600, 5599820 }, { 345780, 5599850 }, { 346050, 5599950 }, { 346400, 5600020 },
        { 346733, 5599978 }, { 346933, 5600044 }, { 347133, 5600067 }, { 347289, 5600133 }
    ), .farms = 30, .church = { 346400, 5600120 }, .church_size = 0.8f },
    { "Mittweida", PLACE_VILLAGE, LINE(
        { 348044, 5600289 }, { 348167, 5600300 }, { 348244, 5600420 }, { 348333, 5600420 }, { 348533, 5600356 },
        { 348711, 5600289 }
    ), .farms = 18 },
    { "Markersbach", PLACE_VILLAGE, LINE(
        { 348800, 5600200 }, { 348933, 5600056 }, { 349067, 5599967 }, { 349156, 5599978 }, { 349267, 5600110 },
        { 349344, 5600167 }
    ), .farms = 16, .church = { 349170, 5600070 }, .church_size = 0.8f, .churchyard = 15.0f,
        .mill = { 349120, 5599960 } },
    { "Unterscheibe", PLACE_VILLAGE, LINE(
        { 349656, 5600251 }, { 349819, 5600228 }, { 350098, 5600147 }, { 350214, 5600112 }, { 350320, 5600120 }
    ), .farms = 8 },
    { "Oberscheibe", PLACE_VILLAGE, LINE(
        { 350516, 5600147 }, { 350702, 5600251 }, { 350819, 5600309 }, { 351005, 5600344 }, { 351121, 5600391 },
        { 351319, 5600309 }
    ), .farms = 12 },
    { "Grünstädtel", PLACE_VILLAGE, LINE(
        { 345080, 5599850 }, { 345280, 5599750 }, { 345330, 5599550 }, { 345420, 5599200 }, { 345460, 5598950 }
    ), .farms = 12, .church = { 345180, 5599700 }, .church_size = 0.6f },
    { "Wildenau", PLACE_VILLAGE, LINE(
        { 343820, 5601390 }, { 343830, 5601260 }, { 343960, 5601090 }, { 343970, 5600990 }, { 344090, 5600820 }
    ), .farms = 8, .sides = SIDES_LEFT },
    { "Sachsenfeld", PLACE_VILLAGE, LINE(
        { 342640, 5602120 }, { 342750, 5602140 }, { 343000, 5602110 }, { 343130, 5602095 }
    ), .farms = 6 },
    { "Beierfeld", PLACE_VILLAGE, LINE(
        { 343120, 5602530 }, { 343360, 5602670 }, { 343390, 5602860 }, { 343360, 5603220 }, { 343480, 5603700 },
        { 343640, 5603930 }
    ), .farms = 20, .church = { 343300, 5603300 }, .church_size = 0.8f },
    { "Bernsbach", PLACE_VILLAGE, LINE(
        { 341579, 5604333 }, { 341757, 5604452 }, { 341829, 5604571 }, { 342019, 5604738 }, { 342186, 5604810 },
        { 342305, 5605000 }, { 342364, 5605214 }, { 342448, 5605333 }, { 342590, 5605429 }
    ), .farms = 20 },
    { "Lauter", PLACE_VILLAGE, LINE(
        { 339020, 5603580 }, { 339138, 5603571 }, { 339470, 5603440 }, { 339710, 5603357 }, { 340043, 5603357 },
        { 340162, 5603430 }, { 340376, 5603548 }, { 340620, 5603780 }
    ), .farms = 18, .church = { 339510, 5603450 }, .church_size = 0.8f },
    { "Bermsgrün", PLACE_VILLAGE, LINE(
        { 342270, 5599590 }, { 342250, 5599380 }, { 342470, 5599200 }, { 342690, 5598950 }
    ), .farms = 12 },
    { "Pöhla", PLACE_VILLAGE, LINE(
        { 345230, 5597950 }, { 345200, 5597700 }, { 345050, 5597400 }, { 344950, 5597100 }
    ), .farms = 12 },
    { "Breitenbrunn", PLACE_VILLAGE, LINE(
        { 340910, 5593650 }, { 341190, 5593700 }, { 341440, 5593850 }, { 341700, 5593820 }, { 341890, 5593890 }
    ), .farms = 14, .church = { 341920, 5593960 }, .church_size = 0.6f },
    { "Schwarzbach", PLACE_VILLAGE, LINE(
        { 348733, 5603956 }, { 348800, 5603756 }, { 348956, 5603644 }, { 348978, 5603533 }, { 348867, 5603378 },
        { 348889, 5603156 }, { 348844, 5602956 }, { 348733, 5602778 }
    ), .farms = 16 },
    { "Hermannsdorf", PLACE_VILLAGE, LINE({ 352020, 5606120 }, { 352450, 5606140 }, { 352800, 5606170 }), .farms = 20 },
    { "Altes Vorwerk", PLACE_FARM, LINE({ 343800, 5600360 }, { 343860, 5600340 }), .core = 26.0f, .fields = 230.0f },
    { "Wüstung Crandorf", PLACE_DESERTED, LINE(
        { 343080, 5598350 }, { 343100, 5597990 }, { 343160, 5597560 }, { 343080, 5597200 }
    ), .fields = 330.0f },
    { "Hammer Erla", PLACE_HAMMER, LINE({ 342958, 5598646 }, { 343115, 5598688 }), .core = 24.0f, .fields = 105.0f },
    { "Raschauer Hammer", PLACE_HAMMER, LINE({ 347400, 5600120 }) },
    { "Schmelzhütte am Glasberg", PLACE_HAMMER, LINE({ 346380, 5605830 }) },
    { "Zeche Roter Berg", PLACE_MINE, LINE(
        { 342710, 5598260 }, { 342600, 5598150 }, { 342640, 5597860 }, { 342690, 5597740 }
    ), .fields = 95.0f },
    { "Zeche Fürstenberg", PLACE_MINE, LINE({ 345800, 5602400 }, { 345950, 5602500 }, { 346100, 5602500 }) },
    { "Zechen bei Bernsbach", PLACE_MINE, LINE(
        { 342120, 5604010 }, { 342500, 5604010 }, { 342620, 5603900 }, { 342700, 5603970 }
    ) },
    { "Zinngruben bei Breitenbrunn", PLACE_MINE, LINE({ 341640, 5595060 }), .veins = ITEMS(breitenbrunn_veins) },
    { "Scheibenberg", PLACE_MOUNTAIN, LINE({ 352900, 5600620 }), .fields = 160.0f },
    { "Spiegelwald", PLACE_MOUNTAIN, LINE({ 343660, 5605030 }), .fields = 160.0f },
    { "Hoher Hahn", PLACE_MOUNTAIN, LINE({ 341570, 5598968 }), .fields = 280.0f },
    { "Morgenleithe", PLACE_MOUNTAIN, LINE({ 339235, 5599500 }) },
    { "Hohe Henne", PLACE_MOUNTAIN, LINE({ 340606, 5598890 }) },
    { "Großer Hemmberg", PLACE_MOUNTAIN, LINE({ 350614, 5595290 }) },
    { "Ochsenkopf", PLACE_MOUNTAIN, LINE({ 344948, 5594410 }) },
    { "Schatzenstein", PLACE_MOUNTAIN, LINE({ 347416, 5606880 }) },
    { "Katzenstein", PLACE_MOUNTAIN, LINE({ 352463, 5593290 }) },
};

//=== landmarks ================================================================
// Some of them are younger than 1450. The first ones are at their real position, nobody knows the exact place of the
// others. See "Mountains and legends" in docs/spec/places.md.
static const landmark_plan_t landmarks[] = {
    { "Eduardslinde", LANDMARK_TREE, { 343277, 5598740 } },
    { "Galgenberg", LANDMARK_GALLOWS, { 342327, 5600960 } },
    { "Steinerne Brücke", LANDMARK_BRIDGE, { 343468, 5600768 } },
    { "Weiße Frau", LANDMARK_MONUMENT, { 340819, 5598743 } },
    { "Dudelskirche", LANDMARK_CHAPEL, { 346357, 5602226 } },
    { "Prinzenraub", LANDMARK_KILN, { 345763, 5602168 } },
    { "Grundtümpel", LANDMARK_POOL, { 344080, 5601010 } },
    { "Winselmutter", LANDMARK_POOL, { 346565, 5603893 } },
    { "Steinernes Herz", LANDMARK_HEART, { 341050, 5596850 } },
    { "Gespenstischer Bergmann", LANDMARK_POOL, { 344500, 5595900 } },
    { "Zwei weiße Pudel", LANDMARK_LEGEND, { 344690, 5596640 } },
    { "Mann an der Erbisleite", LANDMARK_LEGEND, { 352298, 5595966 } },
    { "Heilbrunnen", LANDMARK_LEGEND, { 341990, 5604705 } },
    { "Die Kutte", LANDMARK_SHAFT, { 347450, 5605480 } },
};

//=== roads ====================================================================
// The course is from the map of 1790, only roads with .free are made up. The most important ones are first, the others
// end at the next one which already exists.
static const road_t roads[] = {
    { .name = "salt road Lößnitz - Grünhain",
      .line = LINE(
        { 342930, 5606980 }, { 343250, 5606630 }, { 344230, 5605950 }, { 344350, 5605770 }, { 344400, 5605683 }
    ), .width = 4.4f, .hollow = 1.6f, .tracks = true },
    { .name = "salt road Grünhain - Elterlein",
      .line = LINE(
        { 345004, 5605396 }, { 345230, 5605403 }, { 345300, 5605396 }, { 345392, 5605367 }, { 345690, 5605490 },
        { 346190, 5605560 }, { 346370, 5605770 }, { 346490, 5605740 }, { 346870, 5605790 }, { 347300, 5605790 },
        { 347580, 5605730 }, { 348020, 5605650 }, { 348380, 5605560 }, { 348630, 5605330 }, { 348933, 5605140 }
    ), .width = 4.4f, .hollow = 1.6f, .tracks = true },
    { .name = "salt road Elterlein - Schlettau",
      .line = LINE(
        { 349300, 5604743 }, { 349511, 5604644 }, { 349733, 5604622 }, { 349930, 5604700 }, { 350311, 5604822 },
        { 350570, 5604860 }, { 350870, 5604670 }, { 351290, 5604490 }, { 351580, 5604330 }, { 352200, 5603800 },
        { 352980, 5603430 }
    ), .width = 4.4f, .hollow = 1.6f, .tracks = true },
    { .name = "Elterlein - Hermannsdorf",
      .line = LINE(
        { 350570, 5604860 }, { 351089, 5604933 }, { 351378, 5605122 }, { 351870, 5605470 }, { 352470, 5605800 },
        { 352450, 5606140 }
    ), .width = 3.2f },
    { .name = "east of Hermannsdorf",
      .line = LINE({ 352800, 5606170 }, { 352980, 5606200 }), .width = 3.2f },
    // from Aue to the upper gate, and the older way below the town
    { .name = "Aue - Lauter",
      .line = LINE(
        { 339020, 5604350 }, { 339160, 5604167 }, { 339470, 5603976 }, { 339830, 5603738 }, { 340040, 5603548 },
        { 340150, 5603357 }
    ), .width = 3.6f, .hollow = 1.0f },
    { .name = "Lauter - Schwarzenberg",
      .line = LINE(
        { 340150, 5603357 }, { 340305, 5603274 }, { 340424, 5603167 }, { 340495, 5603048 }, { 340519, 5602976 },
        { 340733, 5602976 }, { 340880, 5602920 }, { 341050, 5602550 }, { 341270, 5602120 }, { 341680, 5601900 },
        { 341970, 5601800 }, { 341970, 5601660 }, { 342220, 5601520 }, { 342570, 5601240 }, { 342600, 5601050 },
        { 342700, 5600850 }, { 342800, 5600728 }, { 342833, 5600694 }, { 342880, 5600690 }, { 342902, 5600696 }
    ), .width = 3.6f, .hollow = 1.0f },
    { .name = "old road below Schwarzenberg",
      .line = LINE({ 342570, 5601240 }, { 342880, 5601100 }, { 342983, 5601000 }), .width = 3.4f, .hollow = 1.0f },
    { .name = "Schwarzenberg - Grünstädtel",
      .line = LINE(
        { 343530, 5600890 }, { 343630, 5600880 }, { 343810, 5600770 }, { 343930, 5600640 }, { 344030, 5600510 },
        { 344160, 5600410 }, { 344330, 5600350 }, { 344490, 5600250 }, { 344670, 5600210 }, { 344800, 5600110 },
        { 344980, 5599980 }, { 345080, 5599850 }
    ), .width = 3.6f, .hollow = 1.0f },
    { .name = "bridge in Grünstädtel",
      .line = LINE({ 345280, 5599750 }, { 345400, 5599730 }), .width = 3.4f },
    { .name = "Wildenau - Raschau",
      .line = LINE(
        { 344090, 5600820 }, { 344220, 5600800 }, { 344440, 5600560 }, { 344590, 5600440 }, { 344800, 5600370 },
        { 345430, 5600120 }, { 345750, 5600080 }, { 345780, 5599850 }
    ), .width = 3.2f, .hollow = 1.0f },
    { .name = "Schwarzenberg - Wildenau",
      .line = LINE({ 343530, 5600890 }, { 343960, 5601090 }), .width = 2.8f, .free = true },
    { .name = "Raschau - Mittweida",
      .line = LINE({ 347289, 5600133 }, { 347510, 5600178 }, { 347778, 5600178 }, { 348044, 5600289 }), .width = 3.4f },
    { .name = "Mittweida - Markersbach",
      .line = LINE({ 348711, 5600289 }, { 348800, 5600200 }), .width = 3.4f },
    { .name = "Markersbach - Unterscheibe",
      .line = LINE(
        { 349344, 5600167 }, { 349478, 5600056 }, { 349500, 5600178 }, { 349600, 5600233 }, { 349656, 5600251 }
    ), .width = 3.4f, .hollow = 1.0f },
    { .name = "Unterscheibe - Oberscheibe",
      .line = LINE({ 350320, 5600120 }, { 350516, 5600147 }), .width = 3.4f },
    { .name = "Oberscheibe - Schlettau",
      .line = LINE(
        { 351319, 5600309 }, { 351505, 5600414 }, { 351505, 5600600 }, { 351667, 5600670 }, { 351865, 5600751 },
        { 352342, 5601112 }, { 352493, 5601228 }, { 352726, 5601391 }, { 352980, 5601484 }
    ), .width = 3.4f, .hollow = 1.0f },
    { .name = "Elterlein - Oberscheibe",
      .line = LINE(
        { 349733, 5604622 }, { 349878, 5604522 }, { 349933, 5604356 }, { 350111, 5604133 }, { 350289, 5603989 },
        { 350422, 5603911 }, { 350533, 5603711 }, { 350778, 5603511 }, { 350933, 5603511 }, { 351200, 5603267 },
        { 351444, 5602956 }, { 351633, 5602600 }, { 351702, 5602437 }, { 351980, 5602088 }, { 352121, 5601879 },
        { 352167, 5601507 }, { 352342, 5601112 }
    ), .width = 3.2f },
    { .name = "Grünhain - Raschau",
      .line = LINE(
        { 344842, 5605225 }, { 344833, 5605158 }, { 344930, 5604970 }, { 344980, 5604630 }, { 345110, 5604100 },
        { 345270, 5603580 }, { 345400, 5603160 }, { 345460, 5602640 }, { 345540, 5602500 }, { 345740, 5602440 },
        { 346000, 5602500 }, { 346270, 5602360 }, { 346350, 5602080 }, { 346440, 5601720 }, { 346580, 5601360 },
        { 346520, 5601020 }, { 346410, 5600700 }, { 346280, 5600080 }, { 346300, 5599990 }
    ), .width = 3.2f, .hollow = 1.0f },
    { .name = "ridge road Elterlein - Wildenau",
      .line = LINE(
        { 348800, 5604563 }, { 348620, 5604333 }, { 348467, 5604044 }, { 348200, 5603844 }, { 347800, 5603460 },
        { 347460, 5603080 }, { 347200, 5602660 }, { 347020, 5602240 }, { 346700, 5601880 }, { 346440, 5601720 },
        { 345880, 5601400 }, { 345380, 5601250 }, { 345020, 5601120 }, { 344800, 5601160 }, { 344450, 5600950 },
        { 344220, 5600800 }
    ), .width = 3.0f, .hollow = 1.0f },
    { .name = "ridge path Raschau - Scheibenberg",
      .line = LINE(
        { 346520, 5601020 }, { 347000, 5600980 }, { 347356, 5601110 }, { 347956, 5601556 }, { 348244, 5601711 },
        { 348600, 5601722 }, { 348889, 5601822 }, { 348978, 5601911 }, { 349311, 5601978 }, { 349870, 5602040 },
        { 350050, 5601880 }, { 350307, 5601740 }, { 350630, 5601530 }, { 350888, 5601414 }, { 351144, 5601135 },
        { 351420, 5600950 }, { 351633, 5600693 }, { 351667, 5600670 }
    ), .width = 2.4f },
    { .name = "Elterlein - Schwarzbach",
      .line = LINE({ 348980, 5604563 }, { 348922, 5604244 }, { 348711, 5604156 }, { 348733, 5603956 }), .width = 2.8f },
    { .name = "Bernsbach - Sachsenfeld",
      .line = LINE(
        { 342305, 5605000 }, { 342380, 5604980 }, { 342500, 5604410 }, { 342900, 5603840 }, { 342930, 5602980 },
        { 342890, 5602580 }, { 342760, 5602270 }, { 342750, 5602140 }
    ), .width = 3.0f, .hollow = 1.0f },
    { .name = "Sachsenfeld - Beierfeld",
      .line = LINE({ 342760, 5602270 }, { 343120, 5602530 }), .width = 3.0f },
    { .name = "Beierfeld - Grünhain",
      .line = LINE({ 343640, 5603930 }, { 343880, 5604280 }, { 344100, 5604750 }, { 344400, 5605485 }), .width = 3.0f },
    { .name = "Bernsbach - Lauter",
      .line = LINE(
        { 341579, 5604333 }, { 340995, 5604357 }, { 340710, 5604167 }, { 340662, 5603905 }, { 340620, 5603780 }
    ), .width = 2.8f },
    { .name = "Schwarzenberg - Sachsenfeld",
      .line = LINE(
        { 342983, 5600950 }, { 343030, 5601100 }, { 343370, 5601420 }, { 343210, 5601620 }, { 342920, 5601920 },
        { 342770, 5601980 }, { 342750, 5602140 }
    ), .width = 3.0f },
    { .name = "river path Sachsenfeld - Lauter",
      .line = LINE(
        { 342640, 5602120 }, { 342550, 5602100 }, { 342550, 5601980 }, { 342280, 5602170 }, { 342170, 5602600 },
        { 341720, 5602980 }, { 341543, 5602929 }, { 341186, 5602976 }, { 340876, 5602920 }
    ), .width = 2.6f },
    { .name = "Sachsenfeld - Wildenau",
      .line = LINE({ 343130, 5602095 }, { 343270, 5602080 }, { 343450, 5601950 }, { 343820, 5601390 }),
      .width = 2.8f },
    { .name = "Schwarzenberg - Bermsgrün",
      .line = LINE(
        { 342903, 5600683 }, { 342867, 5600639 }, { 342822, 5600561 }, { 342720, 5600400 }, { 342600, 5600300 },
        { 342240, 5600050 }, { 342350, 5599650 }, { 342270, 5599590 }
    ), .width = 3.0f, .hollow = 1.0f },
    { .name = "Schwarzenberg - Erla",
      .line = LINE(
        { 342822, 5600561 }, { 342844, 5600450 }, { 342850, 5600350 }, { 342930, 5600050 }, { 342900, 5599600 },
        { 343030, 5599600 }, { 343230, 5599350 }, { 343240, 5598920 }, { 343050, 5598730 }
    ), .width = 3.2f },
    { .name = "Erla - Breitenbrunn",
      .line = LINE(
        { 343050, 5598730 }, { 343040, 5598600 }, { 343100, 5598350 }, { 343100, 5597990 }, { 343150, 5597550 },
        { 343090, 5597200 }, { 343050, 5597100 }, { 342620, 5596950 }, { 342550, 5596720 }, { 342570, 5596400 },
        { 342480, 5596100 }, { 342100, 5595650 }, { 341980, 5595500 }, { 341700, 5595450 }, { 341550, 5595380 },
        { 341440, 5595100 }, { 341420, 5594750 }, { 341300, 5594500 }, { 341100, 5594350 }, { 341300, 5594100 },
        { 341440, 5593850 }
    ), .width = 3.0f, .hollow = 1.0f },
    { .name = "Breitenbrunn - Bohemia",
      .line = LINE(
        { 341890, 5593890 }, { 341880, 5593750 }, { 342050, 5593630 }, { 342300, 5593300 }, { 342350, 5593020 }
    ), .width = 3.0f },
    { .name = "second street in Bermsgrün",
      .line = LINE({ 342690, 5598950 }, { 342550, 5598840 }, { 342330, 5598830 }, { 342200, 5598780 }), .width = 2.6f },
    { .name = "Bermsgrün - Erla",
      .line = LINE({ 342690, 5598950 }, { 343050, 5598730 }), .width = 2.6f, .free = true },
    { .name = "ore path Roter Berg - Erla",
      .line = LINE(
        { 342690, 5597740 }, { 342670, 5597950 }, { 342690, 5598220 }, { 343040, 5598720 }
    ), .width = 2.4f, .free = true },
    // over the mountains to Bohemia, the southern part is made up
    { .name = "Grünstädtel - Pöhla",
      .line = LINE(
        { 345460, 5598950 }, { 345400, 5598600 }, { 345200, 5598330 }, { 345130, 5598180 }, { 345200, 5598130 },
        { 345230, 5597950 }
    ), .width = 3.0f },
    { .name = "southern end of Pöhla",
      .line = LINE({ 344950, 5597100 }, { 344750, 5596950 }, { 344710, 5596780 }), .width = 2.6f },
    { .name = "forest path Pöhla - Bohemia",
      .line = LINE({ 344710, 5596780 }, { 344400, 5593020 }), .width = 2.4f, .free = true },
    { .name = "path to the Galgenberg",
      .line = LINE({ 342700, 5600850 }, { 342590, 5600835 }, { 342460, 5600890 }, { 342350, 5600945 }),
      .width = 1.8f, .free = true },
    { .name = "church path Schwarzenberg - Pöhla",
      .line = LINE(
        { 343930, 5600640 }, { 343755, 5600360 }, { 343750, 5600170 }, { 343780, 5599990 }, { 343770, 5599810 },
        { 344020, 5599620 }, { 344250, 5599450 }
    ), .width = 2.2f },
    // made up, but the mill and the farm both belonged to the castle, and the footbridge must lead somewhere
    { .name = "path from the mill to the farm of the castle",
      .line = LINE({ 343030, 5600520 }, { 343250, 5600440 }, { 343500, 5600400 }, { 343755, 5600360 }), .width = 2.0f },
    { .name = "church path, southern part",
      .line = LINE(
        { 344250, 5599450 }, { 344600, 5598950 }, { 344920, 5598550 }, { 345130, 5598200 }
    ), .width = 2.2f, .free = true },
    // paths in the forest, to the mines and to the mountains
    { .name = "Markersbach, into the forest",
      .line = LINE({ 349156, 5599978 }, { 349320, 5599750 }, { 349500, 5599500 }), .width = 2.6f },
    { .name = "forest path Mittweida valley",
      .line = LINE({ 349500, 5599500 }, { 351600, 5593020 }), .width = 2.2f, .free = true },
    { .name = "path to the mines at Bernsbach",
      .line = LINE({ 342120, 5604010 }, { 342500, 5604010 }, { 342800, 5603970 }), .width = 2.2f, .free = true },
    { .name = "path to the Scheibenberg",
      .line = LINE({ 351865, 5600751 }, { 352900, 5600620 }), .width = 2.2f, .free = true },
    { .name = "path Bernsbach - Spiegelwald",
      .line = LINE({ 342448, 5605333 }, { 343660, 5605030 }), .width = 2.4f, .free = true },
    { .name = "path Spiegelwald - Grünhain",
      .line = LINE({ 343660, 5605030 }, { 344400, 5605485 }), .width = 2.4f, .free = true },
};

//=== access ===================================================================
// Number of places.
int layout_num_places(void) {
    return COUNTOF(places);
}

// One of the places. Its .pos isn't set here, settlement.c calculates it.
const place_plan_t* layout_place(int index) {
    return &places[index];
}

// Number of landmarks.
int layout_num_landmarks(void) {
    return COUNTOF(landmarks);
}

// One of the landmarks.
const landmark_plan_t* layout_landmark(int index) {
    return &landmarks[index];
}

// Number of roads.
int layout_num_roads(void) {
    return COUNTOF(roads);
}

// One of the roads, the most important ones are first.
const road_t* layout_road(int index) {
    return &roads[index];
}

// The wall of the monastery in Grünhain.
const utm_line_t* layout_monastery_wall(void) {
    return &monastery_wall;
}
