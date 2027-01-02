# Miriquidi

A [Sokol](https://github.com/floooh/sokol) vibe doodle via Opus 5.6

*This README was written by an LLM.*

A walkable 10x10 km piece of the Ore Mountains around Schwarzenberg, set around the year 1450. *Miriquidi* ("dark
forest") is the medieval name of the forest in this area.

The terrain comes from the elevation data of Saxony, and from Copernicus for the horizon. The layout of towns, villages
and roads is from old maps. Everything else (streams, forests, buildings, textures) is generated at startup. The web
version is a download of about 1.1 MB.

**[Run it in the browser](https://floooh.github.io/llm-arzgebirg-1/)** (WebGL2 or WebGPU)

Two pages in English and German are linked there, for readers without technical knowledge:
[how historical the landscape is](https://floooh.github.io/llm-arzgebirg-1/history.html), and
[how the landscape is generated](https://floooh.github.io/llm-arzgebirg-1/making.html).

![Schwarzenberg with its castle in the evening](docs/images/schwarzenberg.jpg)

| ![A stream in the forest](docs/images/stream.jpg) | ![Inside the forest](docs/images/forest.jpg) |
| --- | --- |
| Stream in the forest | Forest |
| ![Morning mist in the valleys](docs/images/morning.jpg) | ![Evening sun above the forest](docs/images/evening.jpg) |
| Morning on the Morgenleithe | Evening on the Scheibenberg |
| ![Birches](docs/images/birches.jpg) | ![Forest with misty valleys behind it](docs/images/schatzenstein.jpg) |
| Pasture near Grünhain | View from the Schatzenstein |
| ![The monastery of Grünhain](docs/images/monastery.jpg) | ![A wooden bridge over the Schwarzwasser](docs/images/bridge.jpg) |
| The monastery of Grünhain | Bridge over the Schwarzwasser |
| ![Sunlight between the trees in the morning fog](docs/images/forest-fog.jpg) | ![Gallows below the full moon](docs/images/galgenberg.jpg) |
| Morning fog in the forest | Full moon on the Galgenberg |

![Columns of basalt on the Scheibenberg](docs/images/scheibenberg.jpg)

![Mist in the valleys at the end of the night](docs/images/night.jpg)

![The Milky Way above Elterlein, before the moon rises](docs/images/night-sky.jpg)

Some of the trees in Miriquidi, in pictures from 1885. There are more in [history.md](docs/spec/history.md#trees), also
of the flowers:

| ![Silver fir](docs/images/old-fir-1885.jpg) | ![Spruce](docs/images/old-spruce-1885.jpg) | ![Beech](docs/images/old-beech-1885.jpg) | ![Silver birch](docs/images/old-birch-1885.jpg) | ![Rowan](docs/images/old-rowan-1885.jpg) | ![Alder](docs/images/old-alder-1885.jpg) |
| --- | --- | --- | --- | --- | --- |
| Silver fir | Spruce | Beech | Silver birch | Rowan | Alder |

## Controls

| Key | |
| --- | --- |
| M or Tab | map, names of the places around, and all keys |
| WASD, up and down arrow, mouse | walk and look around, click to catch the mouse |
| Q/E, left and right arrow | turn the camera |
| Shift, Space | run, jump |
| F | fly in the direction of the view |
| N | next place |
| T/G | time of day |
| C | attract mode |
| H, I | hide the text, show numbers |
| V | debug view: only the geometry, with a color for each block, mesh and tile |

The map is moved with the mouse and zoomed with the mouse wheel. It shows the place and the height below the mouse. For
towns, villages, castle, churches, mines, mountains and rocks it also tells their history or a legend. A double click
goes there. The panel beside the map has buttons for the time of day, the next place, flying, the attract mode and the
sound with its volume. M, Tab, Esc or a click beside the map closes it. On the web, the language is chosen with the two
flags on the start page, otherwise with `lang=de`.

![The map with a text about the castle of Schwarzenberg](docs/images/map.jpg)

Touch screens: the left side moves, the right side looks around, two rings show where the fingers are. A tap on the
text at the top opens the map, a tap on a name shows its history. On phones, landscape format is the best.

The program starts in attract mode (slow pans over the landscape), and returns to it after 30 seconds without input. A
click or a tap puts you on the ground where the camera is, a key returns to where you were before. `attract=0` switches
the automatic start off.

While the map is open, the labels at the top show the direction of towns (yellow), villages (white) and mountains
(green).

There's also a version with a [debug UI](https://floooh.github.io/llm-arzgebirg-1/webgl2/miriquidi-ui.html): sliders for
light, colors, weather and plants, a map of the data behind the world and the sokol debug windows. U hides the UI, M
this map. The start page has a link to it for each version.

![Debug UI with the elevation map](docs/images/debug-ui.jpg)

A day takes one hour, and clouds and fog change with it. With the `hour` option, time and weather stand still.

Options are URL args or command line args, for instance `?place=Raschau&hour=18`, see [args.h](src/app/args.h). Try
`quality=0` or `scale=0.7` on slow computers, the start page also has a choice of the quality.

## Places

Schwarzenberg with its castle, Elterlein, Grünhain with its monastery, 16 villages and a deserted one, two hammer mills,
a smelter, three mining areas, and charcoal kilns in the forest. Positions, streets, roads and churches follow old maps
and documents, see [places.md](docs/spec/places.md), but 14x14 km are squeezed into 10x10 km. Single houses are made up,
see [history.md](docs/spec/history.md).

## Build

Needs [Deno](https://deno.com), CMake, Ninja and a C compiler.

```
./fibs config macos-ninja-release   # or linux-ninja-release, win-vstudio-release
./fibs build
./fibs run miriquidi                # or miriquidi-ui, the version with the debug UI
```

For the web version:

```
./fibs emsdk install
./fibs config emsc-ninja-release
./fibs build
./fibs run miriquidi
```

The complete web page, with the start page and all three web versions, is built and shown with these two commands. The
second one needs `npm install -g http-server`, like `./fibs run` for the web version:

```
./fibs webpage build
./fibs webpage serve
```

`emsc-wgpu-ninja-release` uses WebGPU instead of WebGL2, with storage buffers, like `macos-ninja-release` with Metal.
`emsc-wgpu-basic-ninja-release` and `macos-basic-ninja-release` are the versions without them. `linux-vk-ninja-release`
and `win-vk-vstudio-release` use Vulkan instead of OpenGL and D3D11, on Windows this needs the
[Vulkan SDK](https://vulkan.lunarg.com).

`macos-xcode-debug` and `macos-basic-xcode-debug` create an Xcode project, which is opened with `./fibs open`.

`git config core.hooksPath .githooks` activates the git hook, once for each clone. It refuses commit messages with a
co-author line for Claude.

More about the project is in [docs/spec](docs/spec/README.md).

## Elevation data

Map: Geobasisdaten: © GeoSN, [dl-de/by-2-0](https://www.govdata.de/dl-de/by-2-0). The data (DGM1) was changed:
resampled, compressed, and modern structures were removed with the help of WebAtlasSN. Source:
[geodaten.sachsen.de](https://www.geodaten.sachsen.de/).

Surroundings, up to 20 km outside of the map: produced using Copernicus WorldDEM-90 © DLR e.V. 2010-2014 and © Airbus
Defence and Space GmbH 2014-2018 provided under COPERNICUS by the European Union and ESA; all rights reserved. The data
([Copernicus DEM GLO-90](https://doi.org/10.5270/ESA-c5d3d65)) was changed: resampled and compressed. The organisations
in charge of the Copernicus programme by law or by delegation do not incur any liability for any use of the Copernicus
WorldDEM-90.

Stars: [Bright Star Catalogue](http://tdc-www.harvard.edu/catalogs/bsc5.html), 5th revised edition (D. Hoffleit, W. H.
Warren, 1991), moved back to the year 1450.

The code has the license in [LICENSE](LICENSE).
