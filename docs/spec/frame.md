# A frame

This file follows one frame through the code, from the input events to the draw calls. The last section explains what is
different when the player teleports. What the result should look like, and why, is described in
[rendering.md](rendering.md).

## Overview

sokol calls `event()` for all input events before it calls `frame()`. Movement keys and mouse moves are only stored at
this point, while keys that trigger an action (such as N for the next place or M for the map) take effect immediately.

`frame()` in `main.c` then does the following:

1. It measures the time since the last frame. This is capped at 0.1 s, so that the player doesn't leap
   forward after a hiccup.
2. If the world is still loading, it continues loading for up to 45 ms, draws the loading screen and returns. The steps
   below only happen once loading is finished. A browser only starts the next frame together with the display, every
   16.7 ms at 60 Hz. So with shorter steps, a larger part of the time would be lost.
3. It updates the debug UI, and the jump to another place if there is one, see "Teleporting".
4. It advances the time of day and the weather, and moves the player. The movement is split into steps of at most 20 ms,
   otherwise a fast player could end up inside a wall. All of this is paused while the attract mode is running.
5. It updates the attract mode (the automatic camera moves), which starts when there has been no input for a while.
6. It updates the camera, which either follows the player or the attract mode.
7. It updates the hiking map.
8. It computes the sound until the buffer is full again, see [sound.md](sound.md).
9. It draws everything. This is `draw()`, described in the next section.
10. It lowers `state.fade`, which is used to fade in from black after teleporting.

There is only one thread, and the game logic runs exactly once per drawn frame.

Some work would take too long for a single frame, so it is spread over many of them:

| Work | Frames | Details |
| --- | --- | --- |
| clouds | 64 | each frame draws one part of the next picture, which is then blended with the previous one |
| light of the sky | 192 | only when the sun or the weather has changed |
| sun map | 336 | 48 frames for the upload and 288 for blending, only when the sun has moved |
| terrain, trees, plants, details of houses | varies | a few new ones per frame, see "Uploads" |

## Drawing

`draw()` starts with the work that has to happen before the shadow maps and the scene can be drawn:

1. `sky_update()` uploads the sky texture and draws the next part of the clouds.
2. `render_begin_frame()` computes the matrices and fills the two uniform blocks that most shaders share. Nothing is
   sent to the GPU yet.
3. `terrain_update_sun()` does the next step of the sun map, which is either a copy or a render pass.
4. `update_scene()` creates whatever is missing around the camera, and uploads the instances of nearby trees and
   details.

After that come the remaining render passes and `sg_commit()`.

### Passes

These are all passes in the order in which they are drawn, with the texture sizes of `quality=2`. The last two columns
show the number of draw calls in Schwarzenberg during the day. A dash means that the pass wasn't needed in the measured
frame.

| Pass | Target | When | Compute | WebGL2 |
| --- | --- | --- | --- | --- |
| `cloud-dome-pass` | 1536x1536 RGB10A2 | every frame, 1 of 64 parts | 1 | 1 |
| `sun-map-pass` | 1024x1536 RGBA8 | while the sun moves, 1 of 24 strips | 1 | 1 |
| `shadow-pass` | 4096x2048 depth | every frame, two shadow maps side by side | 11 | 169 |
| `shadow-wide-pass` | 2048x2048 depth | after 60 m, or every 5 s because of the sun | 3 | - |
| `ground-pass` | 1024x1024 R8 | together with the wide shadow map | 1 | - |
| `soil-pass` | 256x256 RGBA8 and depth | after 8 m, or when the ground nearby has got more detail | 1 | - |
| `air-pass` (twice) | 1536x432 RGB10A2 | every frame, first the light, then its sum along the view | 2 | 2 |
| `scene-pass` | RGB10A2 and depth, 4x MSAA | every frame, with a resolve at the end | 10 | 704 |
| `display-pass` | the screen | every frame | 3 | 3 |

A typical frame has 5 to 7 passes, with 28 draw calls in the compute version and 880 in the WebGL2 version.

Inside the larger passes, things are drawn in this order:

| Pass | Order |
| --- | --- |
| shadow maps | buildings, details, props in the fields, rocks, tree meshes (first map only), impostors |
| wide shadow map | buildings, rocks, impostors |
| scene | buildings, details, props, tree meshes, small plants, impostors, rocks, terrain, sky, stars, water |
| display | the scene with tone mapping, text, map, logo |

The terrain comes late in the scene pass because it has the most expensive shader, and by then a large part of it is
already covered by other things. The stars are a single draw call and only drawn at night. When the map is open, it adds
17 draw calls to the display pass.

The clouds, the sun map, the light in the air, the sky and the tone mapping are each drawn as a single triangle that
covers the whole target.

### Uploads

Some data is written in every frame, with `sg_write_buffer_transient()` and `sg_write_image_transient()`:

| Data | Size | Details |
| --- | --- | --- |
| sky texture | 24 KB | has to be written even if nothing has changed |
| instances of nearby trees | 32 bytes per tree | one buffer for all passes |
| instances of details | 32 bytes per detail | one buffer for all passes, 67 KB in Schwarzenberg, 106 KB in Raschau |
| lists of visible things | 4 to 48 bytes per item | only in the compute version, 210 KB in Schwarzenberg |
| text, names and symbols on the map | varies | the map only when it is open |

This adds up to about 330 KB per frame in the compute version, and 80 KB in the WebGL2 version.

In sokol, such a buffer can't be written again in the same frame once a draw call has used it. That's why the instances
for all passes are collected and uploaded before the first shadow pass, and each draw call uses its own part of the
buffer. The lists of visible things are written right before their draw call, so each list has its own buffer
(`compute_list_t`).

Everything else is uploaded once and stays on the GPU until the camera has moved away. To avoid stutter, each frame only
creates a few new things:

| New data | Per frame | Size of each |
| --- | --- | --- |
| terrain chunks | 6 | 24 KB |
| forest tiles | 2 | up to 31 KB |
| tiles with small plants | 6 | up to 54 KB |
| sections of water | 2 | |
| cells with detailed buildings | 1 | |
| squares with props in the fields | 1 | |
| groups of rocks | 1 | |

The WebGL2 version creates a new buffer for each of them and destroys the old one.

The compute version has a few large storage buffers instead. `compute_upload()` writes the new data into a staging
buffer, and then copies it to the right place in the storage buffer. There are 32 staging buffers with 64 KB each, and
if they are full, the remaining data goes through temporary buffers. sokol only allows copies outside of a render pass,
so all of this happens in `update_scene()`.

When a storage buffer is full, it's replaced by a larger one, and the old content is copied (`grow()`). For the rest of
this frame, no staging buffers are used: with WebGPU, their data is written before all other copies, so the old content
would overwrite the new data. This looked like beams of rock, up to several kilometers long, which hung in the sky.

The sun map works in a similar way. For 48 frames, 128 KB per frame are copied from a staging buffer into a texture. In
the following 288 frames, a render pass blends the new map with the visible one.

### Uniforms

| Slot | Block | Size | Content |
| --- | --- | --- | --- |
| 0 | `vs_frame` | 112 bytes | camera or light, wind, time |
| 1 | `fs_frame` | 496 bytes | shadow matrices, light, haze, fog, clouds |
| 2 | depends on the shader | 16 to 544 bytes | values for impostors, plants, sky, stars or light in the air |

Slot 1 isn't used in the shadow maps and the ground map. In the WebGL2 version, slot 2 also contains 32 bytes for each
terrain chunk. The shaders for clouds, sun map, tone mapping and the hiking map don't need the two shared blocks, and
use slot 0 for their own values.

Uniforms have to be set again after each `sg_apply_pipeline()`, which is done by `render_apply_uniforms()`. This results
in 45 calls per frame in the compute version, and 263 in the WebGL2 version because of the terrain chunks. With Metal
and WebGPU, sokol collects all uniforms of a frame in one large buffer, and each draw call only gets new offsets into
it. With WebGL2, each call ends up in `glUniform4fv()`.

### Bindings

`render_bind()` fills in the textures that all shaders in the scene need, so these stay the same during the whole pass.
Each subsystem then adds its own:

| View slot | Content |
| --- | --- |
| 0, 13 | the two close shadow maps, and the wide one |
| 1, 2 | sun map, cloud map |
| 3, 4 | colors and normals of the materials (in the sky and the water: the two pictures of the clouds) |
| 5 to 10 | textures of the shader: leaves, impostors, or the six maps of the terrain |
| 11, 12 | color and height of the soil map (in the terrain, slot 11 is the ground map) |
| 14, 15 | sky texture, light in the air |
| 16 to 19 | storage buffers: list, vertices, indices, instances (only in the compute version) |

When drawing into the shadow maps, only leaves and impostors need a texture.

The compute version calls `sg_apply_bindings()` once per draw call, and only slots 3 to 10 and 16 to 19 really change
between two calls. The WebGL2 version calls it for each chunk, tile or mesh, because each of them has its own vertex and
index buffer or a different offset into the instances. In Schwarzenberg this happens 776 times. Parts that share a mesh,
such as the simple buildings or the water, also share the call.

sokol skips bindings that haven't changed. With WebGPU, all textures, buffers and samplers of a draw call form one bind
group, and sokol keeps these in a cache.

### Draw calls

Every subsystem draws things the same way. It makes a list of what is visible (`culling_is_visible()`), applies the
pipeline and the uniforms, and passes the list to one of three functions in `render`:

- `blocks_draw()` draws the terrain chunks.
- `tiles_draw()` draws distant trees (impostors) and small plants.
- `meshes_draw()` draws everything else: nearby trees, buildings, props, rocks and water.

The two versions store the geometry in different ways, and therefore also draw it differently.

#### Compute version

Each of these functions draws its whole list with a single `sg_draw(0, num_elements, num_instances)`. This only works if
all instances have the same number of vertices, so the geometry is split into batches of a fixed size. An instance is
therefore not a copy of an object, as it usually would be, but one of these batches.

There are no vertex buffers. The geometry is in large storage buffers, and the vertex shader fetches it from there. To
find the right place, it needs the list, which the CPU writes in every frame. The list has one item for each visible
batch:

```
item   = list[gl_InstanceIndex]              // which batch is this?
vertex = storage_buffer[item.first + ...]    // where is its data?
```

| | Blocks | Tiles | Meshes |
| --- | --- | --- | --- |
| One instance | one terrain chunk | 64 trees or plants | up to 128 or 16 triangles of a mesh |
| List item | position, size, first vertex | first tree or plant | first index, index count, first vertex, copy |
| Size of a list item | 48 bytes | 4 bytes | 16 bytes |
| Index buffer | one for all chunks | one, with the shape repeated 64 times | none |
| `num_elements` | 6912 indices | 384 indices (trees) or 1536 (plants) | 384 or 48 vertices |

##### Blocks

All chunks have the same triangles, so they share one small index buffer. The storage buffer has room for the vertices
of 2048 chunks. A vertex only consists of the height, the normal and some information about the ground, each of them
also for the next lower level of detail (20 bytes). The shader calculates x and z from the number of the vertex and the
position of the chunk in the list item.

##### Tiles

The shapes are so simple that they aren't stored at all. An impostor is a quad, a small plant consists of two planes,
and the shader calculates their corners from `gl_VertexIndex`. The storage buffer only contains 20 bytes for each tree
or plant, with its position, type and look.

A tile with 200 trees needs 4 list items. The last batch is filled up with zeros, which the shader turns into invisible
trees.

##### Meshes

These are real meshes of different sizes. One storage buffer contains all vertices, and a second one contains all
indices. The draw call has no index buffer, because the shader reads the indices itself.

The size of a batch is set for each kind of mesh, with `piece_triangles` in `meshes_desc_t`. The default is 128
triangles. A mesh with 300 triangles then needs 3 list items, with 128, 128 and 44 triangles. The unused triangles of
the last batch have no area, so nothing is drawn for them, but the vertex shader still runs for all of their vertices.
That's why small details have batches of 16 triangles: most of them are so simple that they would only fill a small part
of a larger batch.

Buildings, props, rocks and water are stored in world space, and each mesh exists only once in the world. Nearby trees
and small details, such as fence sections, logs or vegetables, use the same mesh many times. The positions of these
copies are in a third storage buffer, which is written in every frame, and the list item says which copy the batch
belongs to. Two copies of the mesh above therefore need 6 list items, but the mesh is only stored once.

#### WebGL2 version

WebGL2 has no storage buffers, so each chunk, tile and mesh has its own vertex buffer. The CPU loops over the list and
makes one draw call for each item. Here, an instance has its usual meaning: it is one tree or plant in a tile, or one
copy of a mesh. Terrain chunks are drawn without instancing.

## Teleporting

There are three ways to teleport: the N key, a double click on the map, and the debug UI. The attract mode does nearly
the same each time it switches to another view, but it only moves the camera and not the player.

### Before the jump

None of them moves the player at once. They call `request_jump()`, and `update_jump()` in `main.c` first raises
`state.fade` to 1 within 0.25 s, which makes the screen black and the sound silent. The first frame at the new place
takes so long that the browser runs out of samples and repeats the last ones until the frame is done. Therefore the jump
waits until `sound_is_silent()` is true, which means that only silence is left in the buffer. This takes about 0.6 s
altogether, or 0.25 s if the sound is off. After 1 s the player jumps in any case.

### Finding a position

If the target is a named place, `arrival_point()` first looks for a road close to it. `player_place()` then searches for
the closest point that isn't inside a building, and puts the player on the ground there. A player who is flying stays at
the same height above the ground after a double click on the map.

Nothing has to be loaded for this, because the description of the whole world is always in memory. Only the meshes for
the new surroundings are missing.

### The first frame

While the screen is black, neither stutter nor half-finished scenery is visible, so the usual per-frame limits are
lifted:

- `update_scene()` creates everything that is missing at the new place in one go.
- Both pictures of the clouds are drawn completely, which takes 128 draw calls.
- The wide shadow map and the ground map are drawn in every frame.
- The light in the air isn't blended with the previous frame, and the eyes adapt to the new brightness at once.

The light of the sky and the sun map only depend on the time and the weather, so they usually stay as they are. Each
view of the attract mode has its own time of day, and there they are updated at once as well.

All of this makes the first frame very long. On an M1 Pro it takes about 0.6 s, with more than 0.5 s for trees and
plants, and 0.08 s for the terrain. These are the numbers for a jump from Bermsgrün to the next place:

| | Compute | WebGL2 |
| --- | --- | --- |
| passes | 10 | 10 |
| draw calls | 157 | 1463 |
| uploads | 1100 copies | 1098 new buffers |
| uploaded data | 22 MB | 23 MB |

The staging buffers of the compute version only have room for 2 MB, so most of the data goes through temporary buffers.
If a storage buffer is too small, it is replaced by a larger one and the old content is copied.

### Fading in

`state.fade` then goes back to 0, which takes 0.7 s. The per-frame limits apply again as soon as it drops below 0.9. The
sound also starts again at this point, and not earlier, because each frame before can be a long one.

The terrain usually isn't complete at this point. There is room for 2048 terrain chunks, but a single place already
needs about 900, and old chunks can only be replaced once they have been unused for 120 frames. Until then, some parts
of the ground are drawn with less detail. It takes 50 to 150 frames until everything is there. The soil map is only
drawn again when the ground nearby has got more detail.

The other meshes from the old place don't cause any problems. Trees and plants are overwritten by the new ones, and the
rest is deleted because it is too far away.

### Attract mode

The attract mode has its own fade. Before it switches to another view, it also waits for the silence, for up to 1 s.
Then it keeps the screen black until nothing is missing, but for no longer than 3 s.

A click ends the attract mode and puts the player where the camera is, at the same time of day. A key press returns to
the place where the player was before. Both are jumps like the ones above, so the picture first fades out.
