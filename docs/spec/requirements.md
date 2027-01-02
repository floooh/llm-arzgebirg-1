# Requirements

## From the project owner

- R1: A walkable terrain of about 10x10 km, with slightly compressed distances as in Skyrim or Oblivion.
- R2: Based on real elevation data from geodaten.sachsen.de.
- R3: Ore Mountains in the 15th century, the area around Schwarzenberg.
- R4: Runs on a laptop, in WebGL2, hosted on GitHub Pages. WebGPU only if compute shaders make sense.
- R5: As few asset files as possible, procedural generation is preferred.
- R6: Realistic look, or a semi-realistic video game look.
- R7: A terrain engine with details at walking level, small rivers in the valleys.
- R8: A vegetation engine: spruce, fir, beech, oak, linden and more.
- R9: A simple procedural civilization engine: forest villages with strips of land, one or two small towns with church,
  market place and castle.
- R10: sokol headers, modern C, coding style like the sokol samples.
- R11: AGENTS.md and docs/spec/ keep track of requirements and progress.
- R12: Walking is fast, about 5 m/s.
- R13: The start is in Bermsgrün, where the garage of the fire department is today, looking towards the
  Fichtelberg.
- R14: The places are at their real positions.
- R15: The names of villages, towns and prominent mountains are shown at the top of the screen
  (since R40 only while the map is open).
- R16: Realistic, not too bright greens for grass and trees. Trees don't look like a pile of polygons.
- R17: No high DPI framebuffer. The text is scaled by `sapp_dpi_scale()` and uses a thin font (Oric).
- R18: A rough and cold place, not an idyll: dark forests, bad weather, poor soil.
- R19: Forest cover as in the 15th century: much wood was already cut for mines, iron works and fields.
- R20: More contrast and slightly stronger colors, so that it looks less like a video game.
- R21: The species of the trees are the ones of that time and region, each with the right bark. With many
  birches, and also willow and aspen.
- R22: "Made with" and a small sokol logo in the lower left corner, in the web version it's a link to the
  sokol repository.
- R23: A second version `miriquidi-ui` with a debug UI: sokol_gfx_imgui.h, sokol_app_imgui.h, windows for changing
  parameters, and a map.
- R24: An attract mode: slow pans over scenic views, at the start and whenever the player is idle for 30 seconds. A key
  starts it too. The top of the screen shows where the view is, and what it looks at. The first pan is over the starting
  point (R13), and a click starts on the ground at the current position of the camera.
- R25: Plants close to the camera have contrast and details in the light. The inside of trees is dark.
- R26: Leaf trees are dark, except for linden trees. The shapes are like in photos, the branches of spruces hang.
- R27: Small ecosystems instead of a random mix: height above the sea, light or shadow, water, and a border of the
  forest which is different from its inside.
- R28: Lines of trees and shrubs at roads, streams and the edges of fields.
- R29: The web page has a fullscreen button in the upper right corner.
- R30: The surroundings are real terrain with a much lower resolution, 20 km in each direction, not mirrored.
- R31: The heightmap has a resolution of 5 m, without modern structures in the valleys. The download can grow for this.
- R32: The picture has depth and strong colors, with interesting light and air: haze, rays of light, clouds with
  volume. Sunrise and sunset are calm and rather pink than yellow, often with a sky as grey blue as lead. The clouds
  are as big as on a summer day, not too tall, and they move. There are lower quality levels for phones.
- R33: Open land in medium distance isn't bland: distant trees and houses have shadows, meadows and fields
  have structure.
- R34: Fields are long and narrow, grain has a height from a distance, and there are more small things in the landscape.
  This must not make drawing slower.
- R35: Rock is nearly black and mossy, with sharp details, not round. There are no large boulders in the meadows. Steep
  areas are covered with large rocks like the Ottenstein and Totenstein, which rarely rise high above the ground.
  In some parts of the forest, slabs of the bedrock stick out of the ground.
- R36: The fields of a village are parallel strips without fans at its ends. The farm of the castle has large fields and
  not a circle.
- R37: The Scheibenberg is a landmark: basalt with vertical columns, not gneiss. It's in the attract mode.
- R38: The inside of a forest is dark and open: high trunks with crowns only at the top, enough space between them, and
  a floor of brown leaves and needles with a bit of moss. The crowns are wide and hide most of the sky. The edge of a
  forest is clearly visible: one row of full trees with low branches, and bushes. Dense forest must not be much slower
  than open land.
- R39: Roads are worn into the ground by carts and rain, with ruts. Streams have a clear bed with stones, and banks.
  Rivers like the Schwarzwasser are wide and fast, creeks in the forest are shallow and have irregular bends.
- R40: M or Tab opens a map which slides into the picture, and unlocks the mouse. The help text and the names of the
  places (R15) are only visible together with it, otherwise there's only a hint about these keys. It looks like a hiking
  map: contour lines, roads and ways, rivers, towns, villages, names of landmarks. The mouse shows the place and the
  height, a double click moves the player there.
- R41: On the map, landmarks, towns and villages have a short text for tourists, from the historical research.
- R42: The iron mines at the Roter Berg (Rothenberg) were the biggest ones in the region, and look like it: heaps of
  rubble, dirt, fewer trees. But not more damage than what is known about the 15th century, and no pockmarks.
- R43: The deserted village Crandorf still looks like a settlement: some walls are left, and the old fields are visible.
- R44: Many different buildings from rules, based on research about the region, or Franconia, where most settlers came
  from. Charcoal kilns have their real shape.
- R45: More local legends, with landmarks on the map: charcoal kilns, the Eduardslinde beside the Eduardstein, the Weiße
  Frau near Bermsgrün, and others. They can be younger than 1450.
- R46: Graveyards near the churches. Most farms have at least an apple tree and a small garden, some an orchard. Hammer
  Erla looks like its descriptions: weir, ditch, orchard. Fences follow the street at the front.
- R47: The map has a German translation. The language is chosen with two flags on the start page of the web version.
- R48: Gallows on the Galgenberg near Schwarzenberg, as a landmark.
- R49: The night has the real sky of the late summer of 1450: stars and planets with the right position and brightness.
  The Milky Way is simple and procedural, without a large texture. Now and then there's a meteor.
- R50: The moon moves through the sky.
- R51: Sharp text on the map, also without a high DPI framebuffer (R17).
- R52: The bridge below the castle of Schwarzenberg is made of stone, like the real one. All other bridges connect to
  the road on both sides, and cross the river at about 90 degrees.
- R53: The path to the northern gate of the castle isn't too steep.
- R54: Haycocks and sheaves aren't arranged in a grid.
- R55: The "Made with sokol" logo is only 1/2 (text) to 2/3 (logo) of its first size.
- R56: Elterlein looks like a small town around 1450 and not artificial, and its attract view isn't too dark.
- R57: Gardens in the unused areas close to the town wall of Schwarzenberg. The graveyard is where it really was.
- R58: The stone bridge of Schwarzenberg is a landmark on the map.
- R59: The area inside of the wall of the monastery in Grünhain has the typical details of a monastery: gardens for
  vegetables, herbs and hops, and a brewery.
- R60: The flowers are real species which are typical for the Ore Mountains. None of them is too bright.
- R61: `history.md` and `places.md` have reference pictures, and also describe the plants which aren't trees.
- R62: Trees have the same size in all levels of detail, also during the transition.
- R63: Free-standing spruces and firs are wide and not like cypresses. Young ones aren't small copies of old ones, they
  are wider.
- R64: The texts on the map are written like a good travel guide, in English and in German.
  The English has British spelling, because its button shows the flag of the UK.
- R65: The README has a picture of the night sky.
- R66: Old pictures of the trees and their leaves in the README and in history.md.
- R67: Fields of grain keep their height when the player comes closer.
- R68: A ball and a plain iron cross on the spires of the churches.
- R69: Loading is faster, without a change of the world or the textures, and without more work for each frame.
- R70: A day takes one hour (first 20 minutes). Clouds and fog change by themselves.
- R71: The web page starts with a choice of three versions: WebGL2, WebGPU, and WebGPU without modern features. The
  recommended one for the browser is at the top. The quality can also be chosen there. It says when the page was last
  updated.
- R72: Much more detail on the ground close to the player, everywhere and of very different kinds: plants, rubble and so
  on. The version with compute shaders may look better than the one for WebGL2.
- R73: Two web pages, linked on the start page, for educated visitors who aren't technical. One explains which details
  are historical and which are made up, with reference pictures. The other one explains how the world is generated, and
  which rules guide it, for instance what grows where.
- R74: The web page works on phones and tablets: landscape format where that's possible, two subtle rings at the lower
  corners which show where the fingers walk and look around, and low quality as the default.
- R75: Everything on the map screen which has a key, like the time of day, also has a button.
- R76: Generated sounds with `sokol_audio.h`: wind, water (the Schwarzwasser rushes, small streams only gurgle),
  grasshoppers in open fields, humming insects, and birds by species and habitat. No noises of people for now.
- R77: The sound can be switched off with a button next to the fullscreen button of the web page, and the map screen has
  a slider for the volume.

## Derived

- D1: 60 frames per second on an Apple M1 in the browser.
- D2: The download is smaller than about 5 MB (1 MB before R31), the world is created in a few seconds.
- D3: The same input always creates the same world, on all platforms.
- D4: The licenses of the elevation data require the attribution in the README and on the webpage.
- D5: GitHub Pages can't set HTTP headers, so there are no threads (SharedArrayBuffer needs COOP/COEP).
