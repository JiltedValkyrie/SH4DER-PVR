---
title: Light pools [pool] (fading round or wedge-shaped light on a plane)
tags: [effect, pool, shadow, light]
updated: 2026-12-06
sources: [include/sh4der_pool.h, include/sh4der_ramp.h, test/pool_test.c, README.md "The pool effect", AGENTS.md "Call order: pool"]
---
# Light pools [pool]: fading round or wedge-shaped light on a plane

**What you will learn:** how to draw a lamp's pool of light, a headlight's beam, or a blob shadow under a car. Each one is a fan of triangles lying on the ground. Its alpha (how see-through it is) fades to nothing at the edge, so the rim is invisible.
**For:** a programmer lighting coarse ground under street lamps or headlights, or adding a blob shadow under a car.

> **In plain words.** A patch of light lying on the ground, like the pool under a street lamp or a headlight's beam. It is brightest in the middle and fades to nothing at the edge, so it has no hard rim. A dark version under a car is a blob shadow. Use it where the ground is made of big triangles, so there are no corners near the lamp to carry its light. The light is then its own little mesh lying on top of the ground.

## What it looks like

- **Disc:** a round pool, or an ellipse if its two axes differ. It is bright in the centre and has alpha 0 (fully see-through) at the rim. With a light colour and an additive header it is a lamp's pool. With colour 0 (black) and a blended header it is a blob shadow.
- **Wedge:** a cone of light from an apex. It is bright at the apex and 0 at the far arc. Use it for a headlight.
- **Beam:** a wedge with several arcs along its length. A headlight seen from outside then fades along the beam, and also fades with distance from the eye.
- **Fade by distance:** a lamp's pool is multiplied by a ramp. The ramp is 1 (full strength) up to the reach less the fade width, and falls to 0 at the reach. A far lamp therefore does not pop into view.

The whole effect is one header file, [sh4der_pool.h](../../include/sh4der_pool.h), with no `.c` file to build. That is what "header only" means. It writes world positions and packed colours into arrays that you own. You transform the vertices and send them yourself.

## How to add it

1. **At load, compile two polygon headers (the small block of settings the PVR (the Dreamcast's graphics chip) reads before a polygon's vertices).** Both are untextured (plain colour, no picture), and both go in the translucent list (the list drawn after the solid things, which blends with what is already there). Both turn the depth test on (a pool hides behind things in front of it), turn depth writing off, and turn culling off (draw both faces of each triangle).
   - One is additive (source alpha, then one) for light.
   - One is blended (source alpha, then one minus source alpha) for shadow.
2. **Make the fade once a frame, not once per lamp.** Call `sh4der_pool_reach_make(&reach, SH4DER_POOL_REACH, SH4DER_POOL_FADE_W)`. It returns 0 for a reach that is not above 0. A 0 means the reach fades every pool out, so skip the lamps.
3. **For each lamp near the camera, get its fade.** Call `k = sh4der_pool_reach_fade(&reach, distance)`, or `sh4der_pool_reach_fade2(&reach, distance_squared)` if you already have the squared distance. Skip the lamp when `k` is 0. Otherwise multiply the pool's alpha by `k`. Multiply the halo's alpha by `k` too, if the lamp has a halo.
4. **Build the fan into your own array.** The array is `sh4der_pool_vtx_t`, and it needs `SH4DER_POOL_MAX_N + 2` entries for a disc or a wedge, and up to `SH4DER_POOL_BEAM_VTX_MAX` for a beam (1 + rows x (n + 1)). Each entry holds one vertex: its position `x`, `y`, `z` and its colour `argb` (alpha, red, green, blue).
   - **Disc:** call `sh4der_pool_disc(centre, u, v, n, rgb, alpha, out)`. `centre` is the point on the ground under the lamp, lifted 2 to 4 cm along the plane's normal. The lift stops the depth test from fighting the ground. `u` and `v` are two direction vectors lying in the ground plane. The length of each one is the pool's radius along it, so equal lengths make a circle and unequal lengths make an ellipse. `n` is 3 to `SH4DER_POOL_MAX_N`. The call returns `n + 1` vertices, or 0 for bad arguments.
   - **Wedge:** call `sh4der_pool_wedge(apex, dir, side, length, half_angle, n, rgb, alpha, out)`. `dir` and `side` are two unit-length vectors lying in the ground plane: `dir` points the way the light travels away from the apex, and `side` points across the beam. `half_angle` is in radians, above 0 and under 1.5. `n` is 1 to `SH4DER_POOL_MAX_N`. The call returns `n + 2` vertices, or 0.
   - **Beam (another car's headlight):** call `sh4der_pool_beam(apex, dir, side, length, half_angle, n, rows, rgb, alpha, &reach, eye, out)`. Then call `sh4der_pool_beam_tris(n, rows, idx)` to get the triangle indices. `rows` is how many arcs (curved lines of vertices across the beam) the beam has along its length, from 1 to `SH4DER_POOL_BEAM_ROWS_MAX`. The array then holds `1 + rows * (n + 1)` vertices, at most `SH4DER_POOL_BEAM_VTX_MAX`. The call returns 0 when the reach leaves nothing with any alpha, because the whole beam is past the reach, or its alpha fades to 0 everywhere. Then send nothing. Pass NULL for the reach to skip the distance fade. The player's own headlights stay a plain wedge, because they are always close to the camera.
   - For a long fan, where the far end can be past the reach while the near end is still inside it, fade each vertex by its own distance from the eye. Call `sh4der_pool_reach_verts(&reach, eye, verts, count)`. It scales each vertex's alpha by that vertex's own distance. It returns how many vertices still have alpha. If the answer is 0, do not send the fan.
5. **Send the fan in the translucent list, after the ground.** Send the polygon header, transform the vertices with your own matrix, and then send the triangles.
   - A disc has `n` triangles, numbered `k` = 0 to `n - 1`. Triangle `k` uses vertices `0, k + 1, (k + 1) % n + 1`. The `%` (remainder) makes the last triangle join back to the first rim vertex, so the rim closes on itself.
   - A wedge has `n` triangles, also numbered `k` = 0 to `n - 1`. Triangle `k` uses vertices `0, k + 1, k + 2`.
   - Test each triangle with `sh4der_tri_area_ok` (see [Send checks](guard.md)). A fan seen edge-on has no area, so it is skipped.
6. **Blob shadow.** Use a disc with `rgb` 0 and alpha 0.50 by day, going down to 0.25 at night. Send it through the blended header. Its two axes are the car's length and width. `n` = 8 triangles is enough for a smooth outline.

## Settings

| Macro | Value | What it does |
|---|---|---|
| `SH4DER_POOL_MAX_N` | 16 | The most triangles in one fan |
| `SH4DER_POOL_REACH` | 60 | Metres within which a lamp's pool is drawn |
| `SH4DER_POOL_FADE_W` | 10 | Metres at the end of the reach over which a pool fades to nothing |
| `SH4DER_POOL_BEAM_ROWS` | 3 | Arcs along a beam |
| `SH4DER_POOL_BEAM_ROWS_MAX` | 4 | Most arcs along a beam |
| `SH4DER_POOL_BEAM_VTX_MAX` | 69 | Most vertices of a beam |

Starting values to try first:

| Thing | Starting value |
|---|---|
| Lamp disc | 10 triangles |
| Blob shadow | 8 triangles |
| Wedge | 2 to 4 triangles |
| Lift off the ground | 2 to 4 cm |
| Reach and fade width | 60 m and 10 m (`SH4DER_POOL_REACH` and `SH4DER_POOL_FADE_W`) |

The full table is in the repository's README, under "Pool tuning".

## Pitfalls

- Lift the fan 2 to 4 cm off the ground. Otherwise it flickers against the ground in the depth test.
- Call `sh4der_pool_reach_make` once a frame, not once per lamp.
- Do not put a reach on the player's own headlights. Use a wedge for those.
- Draw the pools after the ground, in the translucent list. Never write depth from a pool.
- Limit the number of lamps by distance. The cost of a pool is its fill (the number of screen pixels it covers). Spread translucent triangles out and do not stack them in one place on screen.
- For a halo (the glow drawn around the lamp itself), use a camera-facing quad (a flat square that always turns to face the camera; see [Sparks and tracers](spark.md)). For its reflection on a body, draw that quad in the [Planar reflection](pl4nar.md) mirror pass.
- Pools next to walls end in a hard line where a wall stands on them. [Soft edges for light](softfade.md) lowers the alpha of the vertices that lie close to a wall, so the pool fades out before it reaches the wall.
- A light that moves only moves its own fan, so nothing that was worked out in advance (baked lighting, stored in the vertex colours) has to be redone. A light that also casts a shadow map (the depth picture that a light makes of the scene) costs much more to move, because the shadow map's saved work has to be done again every time the light moves. Fix such a light's direction when you build the scene. See [static lights](../methods/static-lights.md).

## Related

- [Soft edges for light](softfade.md), [Send checks](guard.md), [Sparks and tracers](spark.md), [Planar reflection](pl4nar.md), [Soft character shadows](sh4dow.md)
