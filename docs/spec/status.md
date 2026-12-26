# Status

| Requirement | Status |
| --- | --- |
| R1 walkable terrain, 10x10 km | done |
| R2 real elevation data | done |
| R3 15th century, Schwarzenberg | done, see [history.md](history.md) |
| R4 laptop, WebGL2, GitHub Pages | done: https://floooh.github.io/llm-arzgebirg-1/, updated by starting the workflow `deploy.yml` |
| R5 few assets | done: one file with 150 KB |
| R6 look | done, see the ideas below |
| R7 terrain engine, rivers | done |
| R8 vegetation engine | done |
| R9 civilization engine | done |
| R10 sokol, C | done |
| R11 documentation | done |
| R12 walking speed | done, running is 15 m/s |
| R13 start | done |
| R14 real positions | done, except for mines and mills, which need suitable ground |
| R15 names of places | done, in the direction where they are (`places.c`) |

## Measured

Apple M1 Pro, Chrome, 1280x720, WebGL2: 60 frames per second in the forest, above a village, and with `quality=2`. The
browser limits this to 60, the time which is left isn't known. Loading takes 3 to 5 seconds. 0.76 MB before HTTP
compression.

## Not tested

- Windows and Linux, other browsers than Chrome, integrated Intel or AMD GPUs
- touch input on a real device

## Known problems

- Rock textures are stretched on some slopes.
- Schwarzenberg isn't visible from the start, a hill with forest is in between.
- A stream can go through a town wall without an opening.
- Fields of rye end at the visible range of the plants, further away they are flat.
- The view of a tree changes when the transition to another impostor side is visible.

## Ideas

- smoke from chimneys and kilns, turning mill wheels
- people, animals, sounds
- a map
- interiors of the churches
