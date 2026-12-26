# Miriquidi

Walk through the Ore Mountains around Schwarzenberg, as they could have looked around 1450. *Miriquidi* ("dark forest")
is the medieval name of the forest which covered these mountains.

The shape of the terrain is real, it's made from the elevation data of Saxony. Streams, forests, villages, towns and all
textures are generated when the program starts. There are no other assets, the web version is a download of about
0.8 MB.

**[Run it in the browser](https://floooh.github.io/llm-arzgebirg-1/)** (WebGL2)

Written by Claude (an LLM) in C, with the [sokol headers](https://github.com/floooh/sokol). The debug version also uses
[Dear ImGui](https://github.com/ocornut/imgui).

![View from the hill Hoher Hahn over Bermsgrün](docs/images/bermsgruen.jpg)

| ![A stream in the forest](docs/images/stream.jpg) | ![Inside the forest](docs/images/forest.jpg) |
| --- | --- |
| A stream in the forest | Inside the forest |
| ![Morning mist in the valleys](docs/images/morning.jpg) | ![Evening sun above the forest](docs/images/evening.jpg) |
| Morning mist behind the forest on the Morgenleithe | Evening on the Scheibenberg |
| ![Pines on a meadow](docs/images/pines.jpg) | ![Forest with misty valleys behind it](docs/images/schatzenstein.jpg) |
| Pines in the evening light | View from the Schatzenstein |

![Mist in the valleys at the end of the night](docs/images/night.jpg)

## Controls

| Key | |
| --- | --- |
| WASD or arrow keys, mouse | walk and look around, click to catch the mouse |
| Shift, Space | run, jump |
| F, E/Q | fly, up/down |
| N | next place, except for those in the forest |
| T/G | time of day |
| C | slow camera moves over the landscape |
| H, I | hide the text, show numbers |

After 30 seconds without input, the camera moves start by themselves. A key, a click or a tap leads back to where you
were, `attract=0` switches the automatic start off.

The names at the top of the screen show where towns (yellow), villages (white) and mountains (green) are.

On touch screens, the left side moves and the right side looks around.

There's a second version with a [debug UI](https://floooh.github.io/llm-arzgebirg-1/miriquidi-ui.html): sliders for
light, colors, weather and plants, a map (double-click to go there), and windows which show what the sokol headers are
doing. Tab hides the UI, M the map.

Options can be added to the URL, or as command line args, for instance `?place=Raschau&hour=18`. Use `quality=0` or
`scale=0.7` on slow computers. All of them are described in [args.h](src/app/args.h).

## Places

Schwarzenberg with its castle, Elterlein, Grünhain and its monastery, 17 villages, three hammer mills, four mines,
and charcoal kilns in the forest. The places are where they are in reality, but the area of 14x14 km is squeezed
into 10x10 km. The layout of the settlements is made up, see [history.md](docs/spec/history.md).

## Build

Needs [Deno](https://deno.com), CMake, Ninja and a C compiler.

```
./fibs config macos-ninja-release   # or linux-ninja-release, win-vstudio-release
./fibs build
./fibs run miriquidi               # or miriquidi-ui, the version with the debug UI
```

For the web version:

```
./fibs emsdk install
./fibs config emsc-ninja-release
./fibs build
./fibs run miriquidi
```

The project is described in [docs/spec](docs/spec/README.md).

## Elevation data

Geobasisdaten: © GeoSN, [dl-de/by-2-0](https://www.govdata.de/dl-de/by-2-0). The data (DGM1) was changed: resampled,
compressed, and modern reservoirs were removed. Source: [geodaten.sachsen.de](https://www.geodaten.sachsen.de/).

The code has the license in [LICENSE](LICENSE).
