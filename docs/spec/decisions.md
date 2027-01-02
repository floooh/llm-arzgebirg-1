# Decisions

- **WebGL2 and WebGPU.** Until December 2026 there was only the WebGL2 version, because it runs in more browsers. But it
  needs a buffer and a draw call for each piece of the world, up to 900 draw calls in a frame. With storage buffers and
  compute shaders, a few are enough. Both versions are built from the same code, see "Two versions" in
  [rendering.md](rendering.md).
- **Two versions at compile time.** The shaders of a WebGL2 build can't contain storage buffers, so there's nothing to
  choose when the program runs. The start page doesn't select one of them automatically either, it only
  puts the recommended one at the top.
- **Computed sounds.** Recordings of 20 species, water and wind would be many megabytes, and each call would always be
  the same. Computed calls were close enough to the spectrograms of real ones.
- **No clutter on the ground.** In December 2026, the compute version had thousands of small things around the player:
  blades of grass, twigs, leaves, stones, herbs. A compute shader placed them in every frame. It was removed again,
  because one hardly noticed it, except for the grass in meadows. It took 7 % of the time of a frame (up to 12 %) and
  1600 lines of code, and the WebGL2 version didn't have it. The short grass and the flowers beside the roads were worth
  keeping, they're now in `plants.c`.
- **Compressed heights as the only assets.** Forest, roads and villages are derived from the elevation data. Real maps
  of the land use would show the present.
- **Embedded data.** `height.bin` and `outer.bin` are compiled into the program: no loading code, no additional request.
- **Bright Star Catalogue for the sky.** Old, but it has all stars which the eye can see, with their movement and color,
  and it's small. The catalog is from Yale and NASA's Astronomical Data Center, NASA offers it as open data. The Milky
  Way has no texture, a band of noise is enough.
- **Copernicus DEM for the surroundings.** One free source for Saxony and Bohemia, a download of only 7 MB. It needs an
  additional credit line. The mirrored terrain which was there before had wrong mountains on the horizon.
- **5 m between the height samples.** 10 m was too smooth for edges, stream channels and mining pits. 2.5 m would need 2
  to 4 times more space, and the maps for land use and normals also have 5 m.
- **Own compression.** PNG needs several times more space, and a decoder. The decoder in `heightmap.c` is small.
- **One function for the ground height.** A separate height texture for the GPU would save time, but plants and
  buildings would float or sink in where it has less detail.
- **More levels of the quadtree for roads and streams**, instead of cutting them out of the terrain and adding special
  meshes. This would need seams between both, and a second source for the height. Only walls and overhanging banks would
  look better that way.
- **Impostors rendered at the start.** Trees can be changed in code, without a tool which creates images.
- **MSAA with alpha-to-coverage.** Leaves need smooth edges without sorting. Temporal anti-aliasing would need motion
  vectors for everything which moves in the wind.
- **Tone mapping in the scene shaders.** MSAA resolve of HDR values has hard edges, and RGBA8 is much cheaper on
  integrated GPUs.
- **No glow around bright light.** There was one until December 2026, with 11 render passes in each frame. Pictures with
  and without it looked the same, even the lit windows in the evening.
- **Letters made of lines for the map.** The font of sokol_debugtext has no umlauts and can't be turned. Letters from
  lines need no font file and no texture, are sharp in each size, and can follow a river.
- **Tab opens and closes the map**, it doesn't have to be held down: the hand is free for the mouse, and walking works
  while the map is open.
- **Metal is the reference on macOS.** The first version had additional configs for OpenGL, only for screenshots. The
  screenshots now use Metal, and WebGL2 is tested in a browser.
