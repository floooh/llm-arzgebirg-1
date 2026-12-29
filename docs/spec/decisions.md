# Decisions

- **WebGL2 instead of WebGPU.** Compute shaders would help with culling and placing plants on the GPU. The CPU needs
  little time for this, because the work is done per tile. WebGL2 runs in more browsers, and one version is enough.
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
