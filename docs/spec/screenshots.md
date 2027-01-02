# Screenshots

All pictures in `docs/images/` which show Miriquidi, with the exact view, so that they can be taken again after the
world or the light has changed. `tools/screenshots.py` reads the two tables below and takes all of these pictures, or only
some of them:

```
./fibs build
tools/screenshots.py                            # all of them, in about a minute
tools/screenshots.py -o /tmp/new page-river     # a single one, into another directory
```

- The args are described in `src/app/args.h`. The script adds `attract=0 hud=off quality=2 frames=90` and saves the
  picture as a JPEG with quality 80. It needs macOS, because `shot=` only works with Metal.
- A picture has 1280x720 pixels. "Crop" is the part which is kept, as `width x height + left + top`. When the size of a
  picture changes, also change `width` and `height` in the HTML of the page which shows it.
- Look at each new picture before it replaces the old one: a tree or a bush may now stand right in front of the camera.
  In that case, move the camera a bit and change the args here.
- A new view is easy to find with `miriquidi-ui`: "copy view" in the settings window copies the args.

## README and start page

| Picture | Args | Crop |
| --- | --- | --- |
| `schwarzenberg.jpg` | `x=-2300 z=-420 yaw=62 fly=60 pitch=-9 hour=16.8 weather=0.3` | |
| `stream.jpg` | `x=3496 z=1706 yaw=335 pitch=-8 fly=1.8 hour=11 weather=0.2` | |
| `forest.jpg` | `x=4065 z=4216 yaw=12 pitch=5 hour=10.5 weather=0.15` | |
| `morning.jpg` | `place=Morgenleithe hour=6.8 yaw=80 fly=45 pitch=-5 weather=0.25` | |
| `evening.jpg` | `place=Scheibenberg hour=17.55 yaw=250 fly=30 pitch=-4 weather=0.3` | |
| `monastery.jpg` | `x=-625 z=-3752 yaw=-6 pitch=-20 fly=52 hour=15 weather=0.3` | |
| `bridge.jpg` | `x=-2196 z=-1362 fly=5 yaw=55 pitch=-7 hour=11 weather=0.3` | |
| `birches.jpg` | `x=-415 z=-3428 yaw=5 pitch=6 hour=10.5 weather=0.2` | |
| `schatzenstein.jpg` | `place=Schatzenstein hour=17.6 yaw=235 fly=60 pitch=-6 weather=0.3` | |
| `forest-fog.jpg` | `x=4065 z=4216 yaw=92 pitch=8 hour=7.4 weather=0.1 fog=0.6` | |
| `galgenberg.jpg` | `x=-2712 z=-703 fly=2.5 yaw=97 pitch=6 hour=19.8 day=25 weather=0.2 fog=0.5` | |
| `scheibenberg.jpg` | `x=4998 z=-556 fly=7 yaw=118 pitch=9 hour=17.3 weather=0.3` | |
| `night.jpg` | `x=-3240 z=755 fly=320 yaw=40 pitch=-7 hour=4.7 weather=0.3` | |
| `night-sky.jpg` | `x=2262 z=-3668 yaw=200 pitch=22 fly=3 hour=20.4 weather=0.05` | |

The postcard on the start page (`web/postcard.jpg`) is made from `schwarzenberg.jpg`, `scheibenberg.jpg`, `stream.jpg`
and `monastery.jpg`. Open `tools/postcard.html` in a browser window of 1500x750 pixels, take a picture of it, and save
it as a JPEG with quality 80.

## History page and "How it was made"

| Picture | Args | Crop |
| --- | --- | --- |
| `page-basalt.jpg` | `x=5015 z=-562 yaw=125 pitch=9 fly=2 hour=16 weather=0.3` | |
| `page-castle.jpg` | `x=-2060 z=-440 yaw=15 pitch=3 fly=22 fov=46.8 hour=14 weather=0.4` | 960x720+160+0 |
| `page-farm.jpg` | `x=-1990 z=-2335 yaw=80 pitch=-35 fly=50 hour=11 weather=0.2` | |
| `page-forest.jpg` | `x=99 z=-3094 yaw=212 pitch=-2 fly=1.9 hour=12.5 weather=0.05` | |
| `page-gruenhain.jpg` | `x=-907 z=-3680 yaw=12.3 pitch=-6.8 fly=5 fov=71.9 hour=15 weather=0.3` | 1280x560+0+130 |
| `page-hammer.jpg` | `x=-2325 z=932 yaw=91 pitch=-21 fly=48 hour=14.5 weather=0.2` | |
| `page-horizon.jpg` | `x=5085 z=-380 yaw=171 pitch=-3 fly=32 hour=10 weather=0.35` | |
| `page-markersbach.jpg` | `x=2340 z=60 yaw=345 pitch=-13 fly=30 hour=15 weather=0.2` | |
| `page-meadow.jpg` | `x=-1716 z=-3690 yaw=192 pitch=-2 fly=4 hour=14 weather=0.4` | |
| `page-mines.jpg` | `x=-2555 z=1186 yaw=136 pitch=-18 fly=130 hour=15.5 weather=0.3` | |
| `page-monastery.jpg` | `x=-636.3 z=-3893.2 yaw=0 pitch=-89.9 fly=190 hour=13 weather=0.1` | 960x720+160+0 |
| `page-oswaldbach.jpg` | `x=312 z=-2041 yaw=5 pitch=-12 fly=2 hour=13 weather=0.15` | |
| `page-ottenstein.jpg` | `x=-2037 z=-607 yaw=32 pitch=4 fly=4 hour=15 weather=0.35` | |
| `page-ridge.jpg` | `x=335 z=-165 yaw=16 pitch=-9 fly=2.6 hour=16 weather=0.35` | |
| `page-river.jpg` | `x=-2149 z=155 yaw=5 pitch=-6 fly=3.5 hour=13 weather=0.3` | |
| `page-schwarzenberg.jpg` | `x=-2320 z=-662 yaw=132.8 pitch=-9.9 fly=21 fov=63.3 hour=15.3 weather=0.2` | 1280x560+0+60 |
| `page-sky-day.jpg` | `x=1036 z=-5032 yaw=180 pitch=10 fly=40 hour=13 weather=0.45` | |
| `page-sky-evening.jpg` | `x=4290 z=-4676 yaw=234 pitch=8 fly=44 hour=18.1 weather=0.45` | |
| `page-sky-fog.jpg` | `x=430 z=1420 yaw=344 pitch=-8 fly=195 hour=6.2 weather=0.3 fog=0.4` | |
| `page-sky-night.jpg` | `x=1036 z=-5032 yaw=180 pitch=22 fly=40 hour=20.6 weather=0.1` | |
| `page-spruce-forest.jpg` | `x=2280 z=2886 yaw=75 pitch=4 fly=2 hour=14 weather=0.3` | |
| `page-spruce-open.jpg` | `x=1534 z=-3580 yaw=9 pitch=16 hour=12 weather=0.2` | |
| `page-stars.jpg` | `x=-1935 z=-420 yaw=331 pitch=17 fly=8 fov=38 hour=22 weather=0` | |
| `page-strips.jpg` | `x=4680 z=-4100 yaw=357 pitch=-13.5 fly=115 hour=14 weather=0` | |
| `page-tin.jpg` | `x=-3112 z=3708 yaw=338 pitch=-15 fly=13 hour=15 weather=0.3` | |
| `page-totenstein.jpg` | `x=-2130 z=-798 yaw=279 pitch=9 fly=6 hour=10 weather=0.25` | |
| `page-wildenau.jpg` | `x=-1400 z=-1150 yaw=235 pitch=-6 fly=3 hour=11 weather=0.45` | |

## Pictures which need more than args

The script can't take these pictures, because they need the mouse, a small change in the code, or another program. Make
such changes in a copy of the project.

| Picture | Args | What else is needed |
| --- | --- | --- |
| `map.jpg` | `x=-2250 z=-396 yaw=92 pitch=6 fly=45 hour=15.8 weather=0.4 map=0.22` | the mouse is above the castle, at pixel 901, 386 |
| `debug-ui.jpg` | `x=-2300 z=-420 yaw=62 fly=60 pitch=-9 hour=16 weather=0.3` | `miriquidi-ui`, with "elevation" selected in the map window |
| `page-map.jpg` | `x=-2104 z=-509 map=1.39 lang=en hour=12` | crop 768x576+489+126 |
| `page-legend-en.jpg`, `page-legend-de.jpg` | `x=4200 z=-300 map=0.22 lang=en hour=12`, and `lang=de` | the mouse is above the Scheibenberg, at pixel 1223, 380. Crop 822x588+445+120 |
| `page-bridge.jpg` | `x=-1847 z=-594 yaw=200 pitch=-16 fly=5 day=290 hour=17.3 weather=0.2` | `MONTH (366.0f)` in `src/main.c`. It normally limits `day` to 30, but the sun only reaches this side of the bridge in June |
| `page-hundsmarter.jpg` | `x=1814 z=-89 yaw=171.56 pitch=-7.4 fly=595 fov=13.38 hour=15 weather=0 frames=900` | trees up to 6 km, see below, and the red lines |
| `page-lower-basin.jpg` | `x=1854 z=-6 yaw=130.39 pitch=-9.1 fly=238 fov=13.4 hour=16.6 weather=0 frames=900` | the same. Crop 960x720+160+0 |
| `page-step-1.jpg` to `page-step-4.jpg` | | maps of 860x860 pixels from a small program, which uses `world` and `procgen` like `tools/mapdump.c` |
| `page-surfaces.jpg` | | eight of the materials which `procgen` paints, put side by side |
| `page-sounds.jpg` | | `sounddump` with `animal=yellowhammer`, `chiffchaff` and `robin`, then `tools/spectrogram.py` with `page=1 columns=3 seconds=2.7 max=9 range=45` |

- Trees up to 6 km: `FOREST_GRID (128)` and `FOREST_RANGE (6000.0f)` in `vegetation.c`, `smoothstep(5400.0, 6000.0, d)`
  in `terrain.glsl`, and a larger buffer pool in `sg_setup()`. `FOREST_GRID` must be a power of two.
- The red lines are described in "Viewpoints of the pictures" in [places.md](places.md).
- The reliefs (`page-relief*.jpg`) and contour lines (`page-contours*.jpg`) don't show Miriquidi but the survey of the
  state. `old-*.jpg` and `photo-*.jpg` come from other sources, see [places.md](places.md).
