---
title: Light pools [pool] (fading round or wedge-shaped light on a plane)
tags: [effect, pool, shadow, light]
updated: 2026-12-06
sources: [include/sh4der_pool.h, include/sh4der_ramp.h, test/pool_test.c, README.md "The pool effect", AGENTS.md "Call order: pool"]
---
# Light pools [pool]: fading round or wedge-shaped light on a plane

**What you will learn:** how to draw a lamp's pool of light, a headlight's beam, or a blob shadow under a car as a fading fan of triangles lying on the ground.
**For:** a programmer lighting coarse ground under street lamps or headlights, or adding a blob shadow under a car.

> **In plain words.** A patch of light lying on the ground, like the pool under a street lamp or a headlight's beam. It is brightest in the middle and fades to nothing at the edge, so it has no hard rim. A dark version under a car is a blob shadow. Use it where the ground is too coarse to light corner by corner: the light is its own little mesh lying on top of the ground.

## What it looks like

- **Disc:** a round pool, or an ellipse if the two axes differ. Bright in the centre, alpha 0 at the rim. With a light colour and an additive header it is a lamp's pool; with colour 0 (black) and a blended header it is a blob shadow.
- **Wedge:** a cone of light from an apex, bright at the apex and 0 at the far arc, for a headlight.
- **Beam:** a wedge with several arcs along its length, so a headlight seen from outside fades along the beam and by distance from the eye.
- **Fade by distance:** a lamp's pool is scaled by a ramp that is 1 inside a reach less a width and 0 at the reach, so a far lamp does not pop in.

Header only: [sh4der_pool.h](../../include/sh4der_pool.h). It writes world positions and packed colours into arrays you own. You transform and send the vertices.

## How to add it

1. At load, compile two untextured translucent polygon headers, depth test on, depth write off, no culling:
   - one additive (source alpha, one) for light;
   - one blended (source alpha, one minus source alpha) for shadow.
2. Make the fade once a frame (not once per lamp): `sh4der_pool_reach_make(&reach, SH4DER_POOL_REACH, SH4DER_POOL_FADE_W)`. It returns 0 for a reach that is not above 0.
3. For each lamp near the camera, get its fade `k = sh4der_pool_reach_fade(&reach, distance)` (or `sh4der_pool_reach_fade2(&reach, distance_squared)`). Skip the lamp when `k` is 0. Otherwise multiply the pool's alpha by `k`, and the halo's too if the lamp has one.
4. Build the fan into your own `sh4der_pool_vtx_t` array (it needs `SH4DER_POOL_MAX_N + 2` entries; each has `x, y, z, argb`):
   - **Disc:** `sh4der_pool_disc(centre, u, v, n, rgb, alpha, out)`. `centre` is the point on the ground under the lamp, lifted 2 to 4 cm along the plane's normal so the depth test does not fight the ground. `u` and `v` are the two axes in the plane; their lengths are the radii. `n` is 3 to `SH4DER_POOL_MAX_N`. It returns `n + 1` vertices, or 0 for bad arguments.
   - **Wedge:** `sh4der_pool_wedge(apex, dir, side, length, half_angle, n, rgb, alpha, out)`. `dir` and `side` are unit axes in the plane along and across the light. `half_angle` is in radians, above 0 and under 1.5. `n` is 1 to `SH4DER_POOL_MAX_N`. It returns `n + 2` vertices, or 0.
   - **Beam (another car's headlight):** `sh4der_pool_beam(apex, dir, side, length, half_angle, n, rows, rgb, alpha, &reach, eye, out)`, then `sh4der_pool_beam_tris(n, rows, idx)` for the triangle indices. `rows` is 1 to `SH4DER_POOL_BEAM_ROWS_MAX`. The array holds `1 + rows * (n + 1)` vertices (at most `SH4DER_POOL_BEAM_VTX_MAX`). It returns 0 when the reach leaves nothing with alpha: send nothing. Pass NULL for the reach to skip the distance fade. The player's own headlights stay a plain wedge, because they are always near.
   - For a long fan whose far side can pass the reach before its near side, `sh4der_pool_reach_verts(&reach, eye, verts, count)` scales each vertex's alpha by its own distance and returns how many still have alpha (0: do not send the fan).
5. In the translucent list, after the ground: send the polygon header, transform the vertices with your own matrix, and send the triangles. A disc's triangle k is vertices `0, k + 1, (k + 1) % n + 1` (the rim closes on itself). A wedge's triangle k is `0, k + 1, k + 2`. Test each triangle with `sh4der_tri_area_ok` (see [Send checks](guard.md)); a fan seen edge-on has no area.
6. **Blob shadow:** a disc with `rgb` 0 and alpha 0.50 by day, 0.25 at night, through the blended header. The two axes are the car's length and width (n = 8 is plenty).

## Settings

| Macro | Value | What it does |
|---|---|---|
| `SH4DER_POOL_MAX_N` | 16 | Most triangles in one fan |
| `SH4DER_POOL_REACH` | 60 | Metres within which a lamp's pool is drawn |
| `SH4DER_POOL_FADE_W` | 10 | Metres: a pool fades to nothing over the last this of the reach |
| `SH4DER_POOL_BEAM_ROWS` | 3 | Arcs along a beam |
| `SH4DER_POOL_BEAM_ROWS_MAX` | 4 | Most arcs along a beam |
| `SH4DER_POOL_BEAM_VTX_MAX` | 69 | Most vertices of a beam |

Try these first: a lamp disc of 10 triangles, a blob shadow of 8, a wedge of 2 to 4, a lift of 2 to 4 cm, and the reach and width above. Full table: README "Pool tuning".

## Pitfalls

- Lift the fan 2 to 4 cm off the ground, or it flickers against the ground in the depth test.
- Call `sh4der_pool_reach_make` once a frame, not once per lamp.
- Do not put a reach on the player's own headlights. Use a wedge for those.
- Draw the pools after the ground, in the translucent list, and never write depth from a pool.
- Limit lamps by distance. A pool is fill, and translucent fill is what a busy frame pays for. Spread pools out rather than stacking many in one place on screen.
- For a lamp's halo use a camera-facing quad ([Sparks and tracers](spark.md)). For its reflection on a body, draw that quad in the [Planar reflection](pl4nar.md) mirror pass.
- Pools next to walls end in a hard line where a wall stands on them; [Soft edges for light](softfade.md) takes the light off those vertices.
- A light that moves only moves its own fan: nothing baked has to be redone. See [static lights](../methods/static-lights.md) for lights that also cast shadow maps.

## Related

- [Soft edges for light](softfade.md), [Send checks](guard.md), [Sparks and tracers](spark.md), [Planar reflection](pl4nar.md), [Soft character shadows](sh4dow.md)
