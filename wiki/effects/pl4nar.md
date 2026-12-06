---
title: "Planar reflection [pl4nar]: the world mirrored in a floor, car paint or a wet road"
tags: [effect, pl4nar, reflection]
updated: 2026-12-06
sources: [include/sh4der_pl4nar.h, src/sh4der_pl4nar.c, README.md "The pl4nar effect", AGENTS.md "Call order: pl4nar", demo/pl4nar/AGENT_WORKFLOW.md]
---
# Planar reflection [pl4nar]: the world mirrored in a floor, car paint or a wet road

**What you will learn:** how the world is mirrored into a small render-to-texture picture and looked up per vertex, the calls in order, and the settings that matter.
**For:** a programmer adding reflections to car paint, glass, chrome, a wet road, water or a polished floor.

> **In plain words.** The world is drawn a second time, turned upside down, into a small picture in video memory (a [render to texture](../glossary.md)). Shiny things show that picture, so they look like a mirror of the street. The reflection is strongest where a surface is seen at a sharp angle. Use it when a shiny floor or car body must show its surroundings, and the frame has room for a second, small pass of the world.

## What it looks like

Car paint shows a faint reflection of the street that grows where the paint is seen at a sharp angle. Glass and chrome show stronger ones. A wet road, a polished floor or a pool shows the world upside down in its plane.

## How it works

1. **The mirror pass.** The world is mirrored about a plane (a road, a floor, water, a window) and drawn at low detail into a small target, a texture of `w x h` RGB565 pixels.
2. **The lookup.** A surface that is near the plane (a car body) reflects its view ray, follows it a set distance, and projects the point it reaches with the mirror pass's own view. A surface lying in the plane takes the texel under its own screen position, which is the exact planar reflection.
3. **The layer.** The lookup gives a texel position and a Fresnel share (Schlick: F0 + (1 - F0)(1 - n.v)^5). The share becomes the vertex alpha of one translucent layer, drawn over the opaque surface with the target as its texture.

## How to add it

Header: [sh4der_pl4nar.h](../../include/sh4der_pl4nar.h). Steps: AGENTS.md "Call order: pl4nar". The worked client is `demo/pl4nar/src/demo.c`. For an engine with no normals, see `demo/pl4nar/AGENT_WORKFLOW.md`.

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
- Build with `-DSH4DER_PL4NAR_HAVE_RTT` on a KallistiOS that has `pvr_scene_begin_rtt`. Without it the picture's rows are 1024 pixels apart in video memory.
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

- `eye`, `at` (the look-at point) and `up` are the main camera in world space. Take them from where the engine builds its view; do not rebuild them from the matrix.
- `fov` is the main vertical field of view in radians. Multiply it by `SH4DER_PL4NAR_FOV_SCALE` for a body, and use it as it is (times 1) for a flat surface.
- `fade_w` is `SH4DER_PL4NAR_FADE_W`, or a quarter of the longest reach in use.
- `sh4der_pl4nar_view_build` leaves the view in XMTRX.

**3. The mirror pass, before the screen's scene.**

```c
sh4der_pl4nar_pass(&target, &view, draw, user);
```

`draw` has the type `void draw(const sh4der_pl4nar_view_t *view, void *user)`. Inside it, the world is drawn with the mirrored view already in XMTRX:

- open the opaque list, draw the world, close the list;
- use low detail and cull the other way, because a mirrored world has its winding reversed;
- skip what lies under the plane: `sh4der_pl4nar_sphere_side(&plane, centre, radius)` returns -1 for a sphere wholly under it, which is skipped, 1 for one wholly above it, which is drawn, and 0 for one that crosses, which is drawn only where the part below is hidden;
- skip the reflecting surface itself.

`sh4der_pl4nar_pass` returns 1 when it ran, and 0 with nothing drawn when the view, the draw or the target is missing.

**4. The screen's scene.** Draw the opaque surface as always, and keep its screen vertices. The layer is a copy of them.

**5. The lookups.**

- **A body near the plane** (paint, glass): `sh4der_pl4nar_shade_n(&view, pos, pos_stride, nrm, nrm_stride, &mat, out, count)`. `pos` and `nrm` are arrays of `float[3]` at strides that are multiples of 4 bytes, and the normals are unit world normals. The call loads the view itself. A single vertex: `sh4der_pl4nar_begin(&view)`, then `sh4der_pl4nar_shade(&view, pos, n, &mat, &sample)`.
- **A surface lying in the plane** (water, a wet road, a floor): `sh4der_pl4nar_flat_n(&view, pos, pos_stride, &mat, out, w, count)`. `w` receives the view depth of each vertex, or may be NULL. A single vertex: `sh4der_pl4nar_flat`.
- **Cut the large flat triangles.** The texture is looked up by screen position, so a big triangle in the plane swims. `sh4der_pl4nar_tri_split(w3, SH4DER_PL4NAR_SPLIT_RATIO)` takes the three view depths of a triangle and returns the edge to cut (edge k joins corner k and corner k + 1), or -1 for none. Cut that edge at its middle in world space, shade the new point, and ask again for both halves. Stop at a depth of your own.
- **Layer vertices.** Copy the opaque vertex (same x, y and z). Set its `u` to `sample.u * target.u_scale`, its `v` to `sample.v`, and its colour to `sh4der_pl4nar_argb(&sample, &mat)`.

**6. The layer, in the translucent list.** Send the layer header, then the triangles. Test each triangle with `sh4der_tri_area_ok(a, b, c, near_z, min_area2)` from `sh4der_guard.h`, or with your own signed-area test.

**7. At a size change or at exit:** `sh4der_pl4nar_target_free(&target)`. It waits for the PVR to finish with the target, then frees it.

After the lookups, XMTRX holds the reflection view. Load your own matrix again before you transform anything else.

## Settings

| Macro | Value | What it does |
|---|---|---|
| `SH4DER_PL4NAR_F0_WATER` | 0.0204 | The F0 inside `sh4der_water_fresnel`: air to water. |
| `SH4DER_PL4NAR_F0_PAINT` | 0.06 | Clear-coated paint. |
| `SH4DER_PL4NAR_F0_GLASS` | 0.10 | Window glass seen from outside. |
| `SH4DER_PL4NAR_F0_CHROME` | 0.55 | Chromium plate. |
| `SH4DER_PL4NAR_F0_FLOOR` | 0.05 | A varnished or polished floor. |
| `SH4DER_PL4NAR_REACH` | 18.0 | World units a reflected ray is followed before the lookup (a body near the plane). |
| `SH4DER_PL4NAR_FADE_W` | 4.5 | View depth under which a body's lookup fades to the sky texel: a quarter of the reach. |
| `SH4DER_PL4NAR_FOV_SCALE` | 1.55 | Reflection field of view over the main one, for a body. A flat surface uses 1. |
| `SH4DER_PL4NAR_SKY_U` | 0.5 | The texel a lost ray fades to, u: the centre. |
| `SH4DER_PL4NAR_SKY_V` | 0.97 | The texel a lost ray fades to, v: the bottom row, the sky over the camera. |
| `SH4DER_PL4NAR_GROUND_KEEP` | 0.55 | Share of the layer kept where a body's reflected ray points straight down at the plane. |
| `SH4DER_PL4NAR_W_MIN` | 0.001 | View depth at or under which a point is behind the reflection camera. |
| `SH4DER_PL4NAR_SPLIT_RATIO` | 1.25 | Far corner depth over near corner depth, above which a flat triangle is cut. |
| `SH4DER_PL4NAR_HAVE_RTT` | not defined | Compile flag. Define it on a KallistiOS with `pvr_scene_begin_rtt`. |

The header's default tuning: `FOV_SCALE` 1.55 for a body, `F0_PAINT` 0.06, `F0_GLASS` 0.10, `REACH` 18.0, and `GROUND_KEEP` 0.55. The 256 x 128 target is the starting size the README's effect table gives, not a header default.

Presets (`sh4der_pl4nar_preset`):

| Preset | f0 | gain | ground_keep | reach | additive |
|---|---|---|---|---|---|
| `SH4DER_PL4NAR_PAINT` | `F0_PAINT` | 1 | `GROUND_KEEP` | `REACH` | 1 (adds) |
| `SH4DER_PL4NAR_GLASS` | `F0_GLASS` | 1 | `GROUND_KEEP` | `REACH` | 0 (blends) |
| `SH4DER_PL4NAR_CHROME` | `F0_CHROME` | 1 | `GROUND_KEEP` | `REACH` | 0 (blends) |
| `SH4DER_PL4NAR_WATER` | `F0_WATER` | 1 | 1 | 0 | 0 (blends) |
| `SH4DER_PL4NAR_WET_ROAD` | `F0_WATER` | 0.7 | 1 | 0 | 0 (blends) |
| `SH4DER_PL4NAR_FLOOR` | `F0_FLOOR` | 0.8 | 1 | 0 | 1 (adds) |

## Variants

- **A body or a flat surface.** A body uses `sh4der_pl4nar_shade` or `_shade_n`, and its reach and ground keep apply. A flat surface uses `sh4der_pl4nar_flat` or `_flat_n`, which is the exact planar reflection; the reach plays no part.
- **Materials.** The six presets above. Additive for a clear coat over paint, or a floor that keeps its colour; blended for glass, water and a wet road.
- **Refresh every other frame.** `sh4der_pl4nar_due(frame, every)` returns 1 on the frames the target is drawn. The reflection is then one frame late on the others.
- **An engine with no normals.** Smooth the body's normals with `tools/pl4nar_normals.py` for the lookup alone, and keep the lighting normals as they are. Put the plane under the camera when the ground has hills. Give the mirror pass a cheap second draw of the world.

## Pitfalls

- **Build the view with `sh4der_pl4nar_view_build`.** It uses the row form. Do not rebuild the view with a chain of matrix calls.
- **XMTRX is shared.** From the view's load to the last single lookup, make no `shz_xmtrx_*` call, no SH4ZAM matrix routine that uses XMTRX as scratch, and no KallistiOS `mat_*` call. Load your own matrix again afterwards.
- **Large worlds.** FTRV loses precision far from the origin. Build the rows about the eye: pass `eye - eye` (0) and `at - eye` as the look-at point, and give the lookups positions less the eye.
- **Target size.** Start at 256 x 128. If the mirror pass is too slow, go to a smaller target first (128 x 64), before you cut anything else.
- **Pitch.** Without `SH4DER_PL4NAR_HAVE_RTT` the target takes a 1024-pixel pitch in video memory, so 256 x 128 costs four times what it needs. Multiply each lookup's `u` by `target.u_scale`.
- **Target memory.** The target is pitch x height x 2 bytes of video memory. Take it once; do not allocate it every frame.
- **Order.** Draw the layer after the opaque surface. Do not write depth from the layer: the layer header turns depth writes off. Do not draw the layer before its surface.
- **Scene ends.** Close the mirror pass's scene only through `sh4der_pl4nar_target_end`. It ends the scene through `sh4der_pvrx_scene_finish`, which counts the scene when the pvrx hook is on.
- **One plane per target.** Two planes need two targets and two passes.
- **Nothing reflects itself.** The reflecting surface is skipped in the mirror pass. A body's lookup needs normals.
- **Direct render.** Make no store-queue use (`pvr_txr_load`, `sq_cpy`) between list begin and list finish.
- **A moving light.** The mirrored view draws the world with the screen's light, so a moving light changes both views. Keep the light fixed at build time where you can; see [static lights](../methods/static-lights.md).
- **Cut flat triangles.** A large triangle in the plane swims unless it is cut with `sh4der_pl4nar_tri_split`.

## Related

- [Light pools](pool.md) and [Sparks and tracers](spark.md): halos that can be drawn in the mirror pass too.
- [Send checks](guard.md): the triangle and header checks used before a send.
- [Tile cut](tilecut.md): cutting the mirror pass to its own tiles.
- [Static lights](../methods/static-lights.md).
- [Budgets](../limits/budgets.md).
