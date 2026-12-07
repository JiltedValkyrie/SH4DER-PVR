---
title: "Planar reflection [pl4nar]: the world mirrored in a floor, car paint or a wet road"
tags: [effect, pl4nar, reflection]
updated: 2026-12-06
sources: [include/sh4der_pl4nar.h, src/sh4der_pl4nar.c, README.md "The pl4nar effect", AGENTS.md "Call order: pl4nar", AGENTS.md "pl4nar in an engine that has no normals", demo/pl4nar/AGENT_WORKFLOW.md, tools/pl4nar_normals.py]
---
# Planar reflection [pl4nar]: the world mirrored in a floor, car paint or a wet road

![A car in a lit garage with the ceiling lights reflected in its paint](../images/pl4nar.png)

**What you will learn:** how the world is mirrored into a small picture that is then looked up for each vertex, the steps in order, the settings that matter, and how to add it to an engine whose meshes have no normals.
**For:** a programmer adding reflections to car paint, glass, chrome, a wet road, water or a polished floor.

> **In plain words.** The world is drawn a second time, turned upside down, into a small picture in video memory (a [render to texture](../glossary.md)). Shiny things show that picture, so they look like a mirror of the street. The reflection is strongest where a surface is seen at a sharp angle. Use it when a shiny floor or car body must show its surroundings, and the frame has room for a second, small pass of the world.

## What it looks like

Car paint shows a faint reflection of the street that grows where the paint is seen at a sharp angle. Glass and chrome show stronger ones. A wet road, a polished floor or a pool shows the world upside down in its plane.

## How it works

1. **The mirror pass.** The world is mirrored about a plane (a road, a floor, water, a window). It is drawn at low detail into a small target, a texture of `w x h` RGB565 pixels (16-bit colour, 5 bits red, 6 green, 5 blue).
2. **The lookup.** A surface near the plane, such as a car body, sends its view ray off the surface, follows the ray a set distance, and then projects the point it reaches using the mirror pass's own view. A surface lying in the plane takes the texel (one pixel of the target) under its own screen position. This gives the exact planar reflection.
3. **The layer.** The lookup gives a texel position and a Fresnel share. The Fresnel share is how much of the light is reflected at that angle, given by Schlick's formula: F0 + (1 - F0)(1 - n.v)^5. Here F0 is the reflection share seen straight on, n is the surface normal, and v is the direction to the eye. The share becomes the vertex alpha (the see-through amount) of one translucent layer. That layer is drawn over the opaque surface, with the target as its texture.

## How to add it

Header: [sh4der_pl4nar.h](../../include/sh4der_pl4nar.h). The seven steps below are the whole call order. The worked client is `demo/pl4nar/src/demo.c`. For an engine whose meshes have no normals (the surface directions that lighting needs), read [Adding it to an engine with no normals](#adding-it-to-an-engine-with-no-normals) as well.

**1. At load: the target, the layer header and the materials.**

```c
sh4der_pl4nar_target_t target;
uint32_t layer_hdr[8] __attribute__((aligned(32)));   /* a pvr_poly_hdr_t, 32 bytes */

if (!sh4der_pl4nar_target_init(&target, 256, 128))
    /* 0: no video memory, so draw no layer */;
sh4der_pl4nar_layer_header(&target, layer_hdr, 1);      /* 1: additive (paint); 0: blended (glass, water) */
sh4der_pl4nar_material_t paint = sh4der_pl4nar_preset(SH4DER_PL4NAR_PAINT);
```

- The target's width and height are powers of two, from 8 to 1024.
- Build with `-DSH4DER_PL4NAR_HAVE_RTT` on a KallistiOS that has `pvr_scene_begin_rtt` (the call that draws into a texture). Without it, the picture's rows are 1024 pixels apart in video memory.
- `sh4der_pl4nar_layer_header` returns 0 and zeroes the header when there is no target. Check the header with `sh4der_poly_hdr_ok` on its eight words before a vertex is sent.
- `sh4der_pl4nar_preset` gives one of the six starting materials (table below). Tune its fields in your own table.

**2. Each frame, before the screen's scene: the view.**

```c
sh4der_pl4nar_plane_t plane = { { nx, ny, nz }, d };    /* unit normal toward the camera's side; dot(n, x) = d */
sh4der_pl4nar_view_t view;

if (!sh4der_pl4nar_view_build(&view, &plane, eye, at, up, fov, znear,
                              (float)target.w, (float)target.h, SH4DER_PL4NAR_FADE_W))
    /* 0: draw no layer this frame */;
```

- `eye`, `at` (the point the camera looks at) and `up` describe the main camera in world space. Take them from wherever the engine builds its view. Do not rebuild them from the matrix.
- `fov` is the main vertical field of view in radians. For a body, multiply it by `SH4DER_PL4NAR_FOV_SCALE`. For a flat surface, use it as it is (times 1).
- `fade_w` is `SH4DER_PL4NAR_FADE_W`, or a quarter of the longest reach in use.
- `sh4der_pl4nar_view_build` leaves the view in XMTRX (the SH-4's 4 by 4 matrix register, the one that the transform calls use).

**3. The mirror pass, before the screen's scene.**

```c
sh4der_pl4nar_pass(&target, &view, draw, user);
```

`draw` has the type `void draw(const sh4der_pl4nar_view_t *view, void *user)`. Inside it, draw the world with the mirrored view already in XMTRX:

- open the opaque list (the PVR, the Dreamcast's graphics chip, has a list for solid things), draw the world, and close the list;
- use low detail, and cull the other way round, because a mirrored world has its winding reversed (the order its corners run in is flipped);
- skip what lies under the plane. `sh4der_pl4nar_sphere_side(&plane, centre, radius)` returns -1 for a sphere wholly under the plane, which you skip. It returns 1 for a sphere wholly above the plane, which you draw. It returns 0 for a sphere that crosses the plane, which you draw only where the part below is hidden;
- skip the reflecting surface itself.

`sh4der_pl4nar_pass` returns 1 when it ran. It returns 0 with nothing drawn when the view, the draw or the target is missing.

**4. The screen's scene.** Draw the opaque surface as always, and keep its screen vertices. The layer is a copy of them.

**5. The lookups.**

- **A body near the plane** (paint, glass): call `sh4der_pl4nar_shade_n(&view, pos, pos_stride, nrm, nrm_stride, &mat, out, count)`. `pos` and `nrm` are arrays of `float[3]` at strides that are multiples of 4 bytes. The normals are unit world normals. The call loads the view itself. For a single vertex, call `sh4der_pl4nar_begin(&view)`, then `sh4der_pl4nar_shade(&view, pos, n, &mat, &sample)`.
- **A surface lying in the plane** (water, a wet road, a floor): call `sh4der_pl4nar_flat_n(&view, pos, pos_stride, &mat, out, w, count)`. `w` receives the view depth of each vertex, or may be NULL. For a single vertex, first call `sh4der_pl4nar_begin(&view)`, then `sh4der_pl4nar_flat`.
- **Cut the large flat triangles.** The texture is looked up by screen position, so a big flat triangle's picture slides about as the camera moves. `sh4der_pl4nar_tri_split(w3, SH4DER_PL4NAR_SPLIT_RATIO)` takes the three view depths of a triangle. It returns the edge to cut (edge k joins corner k and corner k + 1). It returns -1 when no edge needs cutting. It also returns -1 when a corner is at or behind the camera, or when a corner's depth is not a finite number or is not above `SH4DER_PL4NAR_W_MIN`. A corner behind the camera must be clipped before this call. To cut, cut the returned edge at its middle in world space, shade the new point, and ask again for both halves. You choose the depth at which to stop cutting. The header's example stops at a depth of 4, which turns one triangle into 16.
- **Layer vertices.** Copy the opaque vertex, keeping its x, y and z. Set its `u` to `sample.u * target.u_scale`, its `v` to `sample.v`, and its colour to `sh4der_pl4nar_argb(&sample, &mat)`.

**6. The layer, in the translucent list (the PVR's list for see-through things).** Send the layer header, then the triangles. Test each triangle with `sh4der_tri_area_ok(a, b, c, near_z, min_area2)` from `sh4der_guard.h`, or with your own signed-area test. A signed-area test checks that the triangle has real area and faces the right way.

**7. At a size change or at exit:** call `sh4der_pl4nar_target_free(&target)`. It waits for the PVR to finish with the target, and then frees it.

After the lookups, XMTRX holds the reflection view. Load your own matrix again before you transform anything else.

## Settings

| Macro | Value | What it does |
|---|---|---|
| `SH4DER_PL4NAR_F0_WATER` | 0.0204 | The F0 (the reflection share seen straight on) used inside `sh4der_water_fresnel`: air to water. |
| `SH4DER_PL4NAR_F0_PAINT` | 0.06 | Clear-coated paint. |
| `SH4DER_PL4NAR_F0_GLASS` | 0.10 | Window glass seen from outside. |
| `SH4DER_PL4NAR_F0_CHROME` | 0.55 | Chromium plate. |
| `SH4DER_PL4NAR_F0_FLOOR` | 0.05 | A varnished or polished floor. |
| `SH4DER_PL4NAR_REACH` | 18.0 | World units a reflected ray is followed before the lookup (a body near the plane). |
| `SH4DER_PL4NAR_FADE_W` | 4.5 | View depth under which a body's lookup fades to the sky texel. This is a quarter of the reach. |
| `SH4DER_PL4NAR_FOV_SCALE` | 1.55 | Reflection field of view over the main one, for a body. A flat surface uses 1. |
| `SH4DER_PL4NAR_SKY_U` | 0.5 | The texel a lost ray fades to, u: the centre. |
| `SH4DER_PL4NAR_SKY_V` | 0.97 | The texel a lost ray fades to, v: the bottom row, the sky over the camera. |
| `SH4DER_PL4NAR_GROUND_KEEP` | 0.55 | Share of the layer kept where a body's reflected ray points straight down at the plane. |
| `SH4DER_PL4NAR_W_MIN` | 0.001 | View depth at or under which a point is behind the reflection camera. |
| `SH4DER_PL4NAR_SPLIT_RATIO` | 1.25 | Far corner depth over near corner depth, above which a flat triangle is cut. |
| `SH4DER_PL4NAR_HAVE_RTT` | not defined | Compile flag. Define it on a KallistiOS with `pvr_scene_begin_rtt`. |

The header's default tuning is `FOV_SCALE` 1.55 for a body, `F0_PAINT` 0.06, `F0_GLASS` 0.10, `REACH` 18.0 and `GROUND_KEEP` 0.55. The header says to start with a 256 x 128 target and go down in size before anything else. The size is not a header default.

Presets (`sh4der_pl4nar_preset`):

| Preset | f0 | gain | ground_keep | reach | Additive (1 adds, 0 blends) |
|---|---|---|---|---|---|
| `SH4DER_PL4NAR_PAINT` | `F0_PAINT` | 1 | `GROUND_KEEP` | `REACH` | 1 (adds) |
| `SH4DER_PL4NAR_GLASS` | `F0_GLASS` | 1 | `GROUND_KEEP` | `REACH` | 0 (blends) |
| `SH4DER_PL4NAR_CHROME` | `F0_CHROME` | 1 | `GROUND_KEEP` | `REACH` | 0 (blends) |
| `SH4DER_PL4NAR_WATER` | `F0_WATER` | 1 | 1 | 0 | 0 (blends) |
| `SH4DER_PL4NAR_WET_ROAD` | `F0_WATER` | 0.7 | 1 | 0 | 0 (blends) |
| `SH4DER_PL4NAR_FLOOR` | `F0_FLOOR` | 0.8 | 1 | 0 | 1 (adds) |

## Variants

- **A body or a flat surface.** A body uses `sh4der_pl4nar_shade` or `sh4der_pl4nar_shade_n`, and its reach and ground keep apply. A flat surface uses `sh4der_pl4nar_flat` or `sh4der_pl4nar_flat_n`. That is the exact planar reflection, and the reach plays no part.
- **Materials.** Use one of the six presets above. Use additive for a clear coat over paint, or for a floor that keeps its colour. Use blended for glass, water and a wet road.
- **Refresh every other frame.** `sh4der_pl4nar_due(frame, every)` returns 1 on the frames when the target is drawn. On the other frames the reflection is one frame behind.
- **An engine with no normals.** Smooth the body's normals with `tools/pl4nar_normals.py`, for the lookup alone. Keep the lighting normals as they are. When the ground has hills, put the plane under the camera. Give the mirror pass a cheap second draw of the world.

## Adding it to an engine with no normals

This section is for a game engine ported from an older console, where the meshes carry positions, texture coordinates and baked colours and nothing else. The longer version, with what must be true before each next step, is `demo/pl4nar/AGENT_WORKFLOW.md`.

### What you need to find or make

| Input | What it is |
|---|---|
| A plane | The road or floor: a unit normal pointing to the camera's side, and `d`, so that dot(n, x) = d for every point x on it. Give it in the engine's world units, after any fixed-point conversion. In a world with hills, take the plane under the camera and build it again each frame. |
| The main camera | Its eye, its look-at point and its up direction in world space, its vertical field of view in radians, and its near depth. Take them from where the engine builds its view matrix; do not rebuild them from the matrix. |
| World positions | The positions of the reflective vertices as `float[3]`, at a stride that is a multiple of 4 bytes. Convert fixed-point vertices once, at load, not every frame. |
| Normals | Bake them at load or when you build the game, for the reflective meshes only (a car body, not the whole city): `tools/pl4nar_normals.py`, or the same rule in the engine's loader. Rotate them with the object each frame. |
| Which triangles reflect | A list by material, palette entry or texture page: paint, glass, chrome. Nothing else is drawn in the layer. |
| A second, cheap draw of the world | The engine's own draw at its lowest detail, with a shorter far distance, no small props, no HUD, and the cull test reversed. |

### The order of work

Each step ends with something to look at on the screen.

1. Make the target and the mirror pass, and show the target as a quad in a corner of the screen. It must show the world upside down: the ground's horizon at the top and the sky at the bottom. If it shows the world upright, the mirror is missing: check that the plane is set and that its normal points toward the camera's side. If it shows nothing, the cull test is the wrong way round.
2. Draw the layer on one mesh with its alpha fixed at 255, and blended, not added (the table's additive setting 0). The picture must sit still on the surface as the camera turns.
3. Use `sh4der_pl4nar_argb` for the alpha, and the material's own blend.
4. Tune the material table on screen: `f0` first, then `gain`, then `ground_keep`.
5. Measure the costs with the engine's own timers, at 128 x 64, 256 x 128 and 512 x 256.

### Tuning, most important first

1. **The target's size.** The mirror pass is the largest cost, so start at 256 x 128. Measure the mirror pass at each size before you cut the size: a smaller target does not always make the pass cheaper.
2. **How much of the world the mirror pass draws.**
3. **`f0`.** Physical values look weak on flat-shaded art: 0.14 is a good start for paint.
4. **`reach`.** A shorter reach pulls the reflected picture toward the horizon; a longer one, toward what is far up the road.
5. **The field of view scale.** A wider one keeps more rays inside the picture, and costs sharpness.

### What to measure

Keep measured figures and estimates apart, and say which is which.

- The target's bytes: exactly w x h x 2.
- The lookups: their time and the number of vertices.
- The mirror pass's processor time (from list begin to list finish of your own draw alone) and its triangle count.
- The graphics chip's render time from `pvr_get_stats`, and the two waits in your program that wait for the chip to finish, kept apart, at each target size. A timer round the whole pass measures the chip's queue, not the pass.
- Frames per second with the effect off and on.
- Free video memory after loading.

### Checks before you run it on a console

Run `make test`, `make test-shz SH4ZAM=<checkout>`, `make dc SH4ZAM=<checkout>` and `python tools/pl4nar_normals.py --self-test`. On a PC, SH4ZAM's software version runs the maths, so only a console tests the matrix load and the render target.

### Do not

- Build the view with a chain of matrix calls (see Pitfalls).
- Draw the layer before the opaque surface.
- Write depth from the layer.
- Allocate the target every frame.

## Pitfalls

- **Build the view with `sh4der_pl4nar_view_build`.** It fills the view's matrix rows directly. Do not rebuild the view from a chain of matrix multiplications.
- **XMTRX is shared.** From the moment the view is loaded until the last single lookup is done, do not call any `shz_xmtrx_*` function. Do not call any SH4ZAM matrix routine that uses XMTRX as scratch, and do not call any KallistiOS `mat_*` function. Load your own matrix again afterwards.
- **Large worlds.** The SH-4's matrix instruction (FTRV) loses precision far from the origin. Build the view about the eye: pass 0 as the eye and `at - eye` (the target minus the eye) as the look-at point to `sh4der_pl4nar_view_build`, and give the lookups positions with the eye subtracted. Shift the plane the same way: pass `d` minus dot(n, eye), with the normal unchanged. Give `sh4der_pl4nar_sphere_side` the same shifted plane, and centres less the eye. The four rows the function fills hold the screen, projection, view and mirror steps multiplied together.
- **Target size.** Start at 256 x 128. If the mirror pass is too slow, try a smaller target first (128 x 64), before you cut anything else.
- **Row length (pitch).** Without `SH4DER_PL4NAR_HAVE_RTT`, the target's rows take 1024 pixels each in video memory, so a 256 x 128 target costs four times what it needs. Multiply each lookup's `u` by `target.u_scale`.
- **Target memory.** The target takes its row length times its height times 2 bytes of video memory. Make it once, and do not allocate it every frame.
- **Order.** Draw the layer after the opaque surface. Do not write depth from the layer: the layer header turns depth writing off. Do not draw the layer before its surface.
- **Ending the scene.** Close the mirror pass's scene only through `sh4der_pl4nar_target_end`. That function ends the scene through `sh4der_pvrx_scene_finish`, from the pvrx layer (a wrapper over KallistiOS's PVR driver). The scene is counted when the pvrx wait hook is on (`sh4der_pvrx_wait_hook(1)`, called after `pvr_init`).
- **One plane per target.** Two planes need two targets and two passes.
- **Nothing reflects itself.** The reflecting surface is skipped in the mirror pass. A body's lookup needs normals.
- **Direct rendering.** Do not use the store queues (the CPU's fast path for copying data to the PVR; `pvr_txr_load` and `sq_cpy` use them) between list begin and list finish.
- **A moving light.** The mirrored view draws the world with the screen's light, so a moving light changes both views. Keep the light fixed at build time where you can. See [static lights](../methods/static-lights.md).
- **Cut flat triangles.** A large triangle in the plane will slide unless it is cut with `sh4der_pl4nar_tri_split`.

## Related

- [Light pools](pool.md) and [Sparks and tracers](spark.md): halos that can be drawn in the mirror pass too.
- [Send checks](guard.md): the triangle and header checks used before a send.
- [Tile cut](tilecut.md): cutting the mirror pass down to its own tiles.
- [Static lights](../methods/static-lights.md).
- [Budgets](../limits/budgets.md).
