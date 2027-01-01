# Color guide

How the picture should look, measured in photos of the region. Use it when you change a material, the light or the tone
mapping. How the light works is described under "Light" and "Mood" in [rendering.md](rendering.md).

## What it should look like

- **Sunlight** has contrast. The side of a thing that faces the sun is bright, its other side and its shadow are dark.
- **Greens** are green and not olive, but never bright. They are the largest area in most pictures, so a small shift to
  yellow changes the whole mood. Green stays green in the shade, too.
- **Trees are darker than the meadow** in front of them, even when the sun shines on them. Spruces are about as bright
  as broadleaf trees when seen from above, and only look darker from the side. A forest on a far hill is dark as well.
- **Dry things stay warm.** Rye, straw, thatch and dry grass have more red than green, and that's correct.
- **Forests** are the darkest part of the picture. Inside of them it's really dark, and the few spots where the sun
  breaks through the crowns are as bright as a meadow outside. The light comes from above, so the floor with its moss
  and brown needles is brighter than the gaps between the trunks, also below heavy clouds.
- **Sunrise and sunset** are calm. Only a narrow band of the sky and the edges of the clouds glow, and they are pink
  rather than yellow or orange. The rest of the sky is as grey blue as lead. The land doesn't glow: it's dark, with grey
  blue haze.
- **Shadows** are nearly neutral with a hint of blue, and the sunlight is only a bit warm.
- **Clouds** are grey below, not blue or violet.
- **Rock** is dark grey or reddish brown, often both in the same cliff. Even the brown one is far from red.

## Photos are not the truth

Most photos on the web look like postcards. Before taking a color from one of them, think about what was done to it:

- **Saturation** is often higher than in reality, above all in blue skies, fresh green and sunsets.
- **Shadows are brightened**, by phones even without asking. The forest floor in the shade looks as bright as 87 79 66
  in a photo, while a walker sees something much darker next to a sunny meadow. So the brightness of shadows can't be
  taken from photos, only their color.
- **The exposure is a choice.** When somebody takes a picture of the sun itself, the sky is dark orange and the land is
  black. This isn't what the eye sees in such a moment.
- **The white balance can be wrong**, or there's a filter. If the whole picture has one color, leave it out.

Plain snapshots and photos that document something, for instance a nature reserve, are better than the prettiest ones.
Use several photos for each value.

## How to compare

Take the average color of an area with only one material, in the photo and in a picture of the game from a similar place
at a similar time (`shot=`). Convert each channel to linear light first: `pow(c / 255, 2.2)`. Then compare the ratios
red / green and blue / green. They don't depend on the exposure, only on the color of the thing and of the light. The
saturation of a photo moves them further away from 1, so look at more than one.

Brightness can only be compared within one picture, for instance the grass with the sky above it, or with the trees
behind it. Also look at the game from above (`fly=90 pitch=-75`): close to the eye, the plants hide a wrong color of the
ground.

## Greens

| Photo | RGB | red / green | blue / green |
| --- | --- | --- | --- |
| Meadow, Hermannsdorfer Wiesen [1] | 106 127 68 | 0.68 | 0.26 |
| Meadow, Neustädtel [2] | 98 119 63 | 0.65 | 0.25 |
| Field, Zschorlau [3] | 104 129 55 | 0.63 | 0.15 |
| Meadow, near the Auersberg [4] | 138 158 79 | 0.75 | 0.22 |
| Meadows, Altenberg [5] | 140 162 72 | 0.72 | 0.17 |
| Trees behind a meadow, Hermannsdorfer Wiesen [1] | 80 94 70 | 0.70 | 0.53 |
| Wood in the sun, Pöhlberg [6] | 59 71 42 | 0.68 | 0.31 |
| Wood below clouds, from the Brückenklippe [7] | 42 55 33 | 0.55 | 0.31 |
| Grass beside a ditch, Grüner Graben [8] | 104 128 72 | 0.64 | 0.29 |
| Green field near the Scheibenberg [18] | 100 111 35 | 0.79 | 0.08 |
| Grass at a tunnel, in the sun [18] | 91 106 42 | 0.72 | 0.13 |
| The same grass in the shade [18] | 38 48 31 | 0.61 | 0.38 |
| Broadleaf trees from above [18] | 76 85 53 | 0.78 | 0.36 |
| Spruces from above [18] | 82 89 54 | 0.84 | 0.33 |
| Moss in a spruce forest, below clouds [18] | 75 94 39 | 0.60 | 0.14 |
| Spruce forest below clouds, seen from a drone [18] | 63 68 43 | 0.83 | 0.36 |
| High herbs at the edge of a forest, below clouds [18] | 112 126 69 | 0.77 | 0.26 |
| Uncut hay meadow with seed heads [18] | 99 89 55 | 1.26 | 0.35 |
| Dry grass on the Fichtelberg [18] | 156 132 86 | 1.45 | 0.39 |

The film [18] is less saturated than the photos, and a bit warmer, so its greens have more red.

The game on a sunny afternoon (`hour=15 weather=0.3`, and `hour=11` from the Ochsenkopf), on 1 January 2027:

| Game | RGB | red / green | blue / green |
| --- | --- | --- | --- |
| Meadow at the start | 89 102 50 | 0.74 | 0.21 |
| Trees in the sun at the start | 87 99 59 | 0.76 | 0.32 |
| Forest below the Ochsenkopf | 52 64 43 | 0.64 | 0.42 |
| The same below clouds (`hour=13 weather=0.9`) | 48 56 40 | 0.71 | 0.50 |
| Square in Schwarzenberg, at noon | 105 116 68 | 0.80 | 0.30 |
| Moss in the sun, in a spruce forest | 79 97 36 | 0.63 | 0.11 |

How bright the grass is, with `0.25 red + 0.65 green + 0.10 blue` in linear light:

| Picture | compared with the sky | compared with the trees |
| --- | --- | --- |
| Photos [1] to [4], [8] and two others | 0.11 to 0.46, mostly 0.22 to 0.34 | 1.1 to 3.1 |
| Film [18], trees in the sun (Pöhlberg, sheep) | 0.32 and 0.61 | 1.4 |
| Film [18], trees in front of the sun | 0.21 to 0.34 | 5 to 12 |
| Meadow at the start | 0.25 | 1.2 |

Until January 2027, trees were brighter than the meadow (0.9), which made the picture flat.

Forest 5 km away is 0.16 times as bright as the sky at the horizon, both in the film from the Fichtelberg and from the
Ochsenkopf in the game. The land at the horizon has 0.45 in the film. In the game it was 0.68, so there's less haze now.
Today's forests are planted spruces, so never use them for the mix of trees.

Other things in the film [18]:

| What | RGB | red / green | blue / green |
| --- | --- | --- | --- |
| Floor of a spruce forest, brown needles | 99 72 56 | 2.03 | 0.59 |
| Dark gaps between the trunks there | 39 40 33 | 0.94 | 0.65 |
| Ripe grain from above | 104 79 58 | 1.80 | 0.50 |
| Basalt of the Pöhlberg, in the sun | 166 156 145 | 1.14 | 0.85 |
| Forest 5 km away, from the Fichtelberg | 53 63 68 | 0.70 | 1.19 |
| Dark lower side of a cloud | 129 137 142 | 0.88 | 1.09 |
| Blue sky | 115 157 198 | 0.50 | 1.68 |

Rock in the film [18]. Most of it was filmed below clouds:

| What | RGB | red / green | blue / green |
| --- | --- | --- | --- |
| Reddish brown slabs next to grey ones | 132 123 118 | 1.16 | 0.91 |
| Grey slabs in the same wall | 117 117 114 | 1.00 | 0.93 |
| Lichen on them | 134 131 103 | 1.05 | 0.60 |
| Large slabs of a high cliff | 96 91 81 | 1.14 | 0.78 |
| The reddest slab of a cliff with birches | 84 66 56 | 1.71 | 0.70 |
| Other slabs of this cliff | 75 67 62 to 84 72 61 | 1.27 to 1.39 | 0.69 to 0.82 |
| Dark rock from close up | 63 65 65 | 0.91 | 0.99 |
| Teufelsmauer from above, too bright and dry | 162 160 158 | 1.04 | 0.98 |
| Cliff at a stream in a beech forest | 117 106 84 | 1.25 | 0.60 |

In the game, in the sun (`hour=13 weather=0.5`), the brown rock has about 77 69 58 (1.28 and 0.68), and the grey one 86
82 75 (1.11 and 0.81). A first version was redder (1.37), which was too much on large areas.

Open land near the Fichtelberg in the film [18], in the evening with many clouds. The ridges are dry and the hollows
stay green:

| What | RGB | red / green | blue / green |
| --- | --- | --- | --- |
| Meadow in the sun | 132 123 48 | 1.16 | 0.13 |
| Meadow in the shadow of a cloud | 70 73 38 | 0.91 | 0.23 |
| Hollow in the shade | 56 63 28 | 0.78 | 0.17 |
| Fresh grass behind a fence | 86 95 30 | 0.81 | 0.08 |
| Uncut dry grass | 102 85 44 | 1.48 | 0.23 |
| Single trees and bushes | 35 36 31 | 0.91 | 0.69 |
| Spruce forest on the far hill | 90 108 124 | 0.68 | 1.36 |

Older measurements: dry grass on a moor 97 90 68, a meadow in June 54 95 25 to 102 123 47, the edge of a spruce forest
17 18 13, a forest on the next slope 43 51 51.

For the materials this means:

- Red is at most 0.8 of green in the light color of fresh leaves and grass, again in linear light, and 0.65 to 0.7 in
  the dark one. The sunlight adds some red to it. Before, the light colors had 0.85 to 0.95, which looks fine in the
  texture but olive in the sun.
- When you change a green, keep its brightness. Leaves only reflect a few percent of the light.
- The same green is in several places, and all of them must fit together: the leaves and the grass (`foliage.c`), the
  ground (`materials.c`, `terrain.glsl`), the color of the land from far away (`land_color()` in `landcover.c`), the
  differences between single trees (`leaf_tint()` in `forest.c`) and the plants (`plants.c`).

## Sunrise and sunset

| Photo | Sky further up | Glowing band or clouds | Land |
| --- | --- | --- | --- |
| Saxon Switzerland [9] | 92 143 195 | 159 132 171 | 52 75 104 |
| Rathmannsdorf [10] | 96 91 98 | 193 113 111 | |
| Garnsdorfer Berg [11] | 140 145 155 | 220 134 114 | |
| Diethensdorf [12] | 133 148 174 | 201 137 137 | |
| Dresden [13] | 122 134 147 | | |
| Kleiner Winterberg [14] | 142 130 135 | | 61 57 54 |
| Kleiner Winterberg [15] | 172 132 121 | | 42 41 42 |
| Kleiner Winterberg [16] | | | 35 35 49 |
| Rauenstein [17] | | | 43 50 53 |

Further up, the sky is nearly grey: its strongest and weakest channel are often only 10 to 40 apart. In the glowing
parts, blue is about as strong as green, which makes them pink. With less blue they'd be orange. The land is neutral or
bluish, and hardly ever red.

The game, seen from the Ochsenkopf towards the sun with `weather=0.3`:

| Time | Sky further up | Glowing band or clouds | Land |
| --- | --- | --- | --- |
| `hour=18.4`, the sun is just above the horizon | 152 139 157 | 183 154 164 | 69 54 59 |
| `hour=18.8`, after sunset | 76 83 110 | 176 154 174 | 22 26 30 |

## Where to change what

| What | Where |
| --- | --- |
| difference between light and shadow | `SUNSHINE` in `sky.c` and `ambient` in `render_params_t`, both also change the brightness of the whole picture |
| contrast, saturation, warm light and cool shadows | `post.glsl` with the parameters in `render_params_t`. Not the materials |
| colors of a low sun, and where the sky is pink or grey blue | `twilight_color()` in `sky.c` |
| how much the haze in front of the land glows | `glow` in `render_light_t` |
| how dark the evening is | the end of `gain` in `finish_light()`, and `shade` for the land |
| how much the eye adapts in a forest | `FOREST_ADAPTATION` in `camera.c` |
| how red the rock is, and how much of it | `tint_rock()` in `rock.glsl` |
| a single color which is wrong in every light | the material |

The sliders of `miriquidi-ui` change most of the parameters while the program is running.

After a change, look at all of these, a correction for one of them often breaks another one: a sunny meadow, a village
with shadows, a forest with spots of sun, rye, heavy clouds, fog, sunrise and sunset towards the sun **and** away from
it, the ground in a village at dusk, and a night with and without the moon.

## Photos

They were only used to measure colors. All except the last one are on Wikimedia Commons:

- [1] Kora27, CC BY-SA 4.0:
  <https://commons.wikimedia.org/wiki/File:Naturschutzgebiet_%22Hermannsdorfer_Wiesen%22.2H1A9613WI.jpg>
- [2] Aagnverglaser, CC BY 4.0:
  <https://commons.wikimedia.org/wiki/File:Steinberg_(Zschorlau)_und_Auersberg,_Blick_bei_der_Fundgrube_Daniel_(Neust%C3%A4dtel)_(1).jpg>
- [3] Aagnverglaser, CC BY-SA 4.0:
  <https://commons.wikimedia.org/wiki/File:Fundgrube_Daniel_Ausblick_zum_Auersberg_und_zum_Steinberg_bei_Zschorlau.jpg>
- [4] Aagnverglaser, CC BY-SA 4.0:
  <https://commons.wikimedia.org/wiki/File:Fundgrube_T%C3%BCrk_mit_dem_Auersberg_(1).jpg>
- [5] Kora27, CC BY-SA 4.0:
  <https://commons.wikimedia.org/wiki/File:Altenberger_Binge_(Einzeldenkmal_zu_%E2%80%9EBergbaumonumente_Altenberg%E2%80%9C)_2H1A3572WI.jpg>
- [6] Aagnverglaser, CC BY 4.0:
  <https://commons.wikimedia.org/wiki/File:St._Annenkirche_(Annaberg),_Blick_vom_P%C3%B6hlberg.jpg>
- [7] Lukas Beck, CC BY-SA 4.0:
  <https://commons.wikimedia.org/wiki/File:Br%C3%BCckenklippe_Aussicht.jpg>
- [8] Lukas Beck, CC BY-SA 4.0:
  <https://commons.wikimedia.org/wiki/File:Gr%C3%BCner_Graben_Erzgebirge.jpg>
- [9] Michael Gäbler, CC BY 3.0:
  <https://commons.wikimedia.org/wiki/File:Sunset_in_Saxon_Switzerland.jpg>
- [10] Geoprofi Lars, CC BY-SA 4.0:
  <https://commons.wikimedia.org/wiki/File:2018-07-21_Sonnenuntergang_Rathmannsdorf_04.jpg>
- [11] Aagnverglaser, CC BY-SA 4.0:
  <https://commons.wikimedia.org/wiki/File:Mogenrot_am_Garnsdorfer_Berg_(1).jpg>
- [12] Aagnverglaser, CC BY-SA 4.0:
  <https://commons.wikimedia.org/wiki/File:Morgenrot_in_Diethensdorf.jpg>
- [13] Bybbisch94, CC BY-SA 4.0:
  <https://commons.wikimedia.org/wiki/File:20251104.Albertbr%C3%BCcke.Dresden.-010.jpg>
- [14] Raasg0106, CC BY-SA 4.0:
  <https://commons.wikimedia.org/wiki/File:Aussicht_genie%C3%9Fen,_am_kleinen_Winterberg.jpg>
- [15] Raasg0106, CC BY-SA 4.0:
  <https://commons.wikimedia.org/wiki/File:Aussicht_kleiner_Winterberg.jpg>
- [16] Philipp Konetschni, CC BY-SA 4.0:
  <https://commons.wikimedia.org/wiki/File:S%C3%A4chsischeSchweiz_KleinerWinterberg_2.jpg>
- [17] Solitan08, CC BY-SA 4.0:
  <https://commons.wikimedia.org/wiki/File:Sonnenaufgang-S%C3%A4chsische-Schweiz-Rauenstein-2023-1.jpg>
- [18] Single pictures from a TV documentary, "Das Erzgebirge - Von Hochwiesen und Silberstraßen", part 1 of 2. One
  scene with sheep on a pasture has a blue cast, so only its brightness was used.
