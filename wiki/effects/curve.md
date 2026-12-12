---
title: "Curved World"
tags: [effect, curve, horizon, planet, ground, routine]
updated: 2026-12-08
sources: [include/sh4der_curve.h, test/curve_test.c, wiki/reference.md "The curve helper"]
---
# Curved World

**What you will learn:** how to make a flat world look like the top of a small planet, with the far ground falling away and the horizon curving down at both sides of the screen, by moving each ground vertex down before it is drawn.
**For:** a programmer with open ground seen from above or from a chase camera: a flying game, a racing game, a world map.

> **In plain words.** The world stays flat. Each ground vertex is lowered a little before it is drawn: not at all near the camera, and more and more the farther away it is. The amount grows with the square of the distance, which is how the surface of a ball drops away from you. So the ground ahead bends down out of sight, and because the bend is the same in every direction, the horizon becomes an arc. Collisions, paths and the game's rules never see the bend; only the picture does.

## What it looks like

The ground under and in front of the camera is flat as before. Farther out it slopes away, and the horizon is no longer a straight line across the screen. It is the top of a wide arc, highest in the middle and falling toward both sides, so the planet looks round and small.

## Try this first

These are the header's defaults (README "Curve tuning"):

| Setting | Value |
|---|---|
| Radius | `SH4DER_CURVE_RADIUS`: 400 m |
| Where the bend starts | `SH4DER_CURVE_START`: 20 m from the point under the eye |
| Sideways share | `SH4DER_CURVE_SIDE`: 1, a round planet |

```c
sh4der_curve_t c;

sh4der_curve_make(&c, cam_eye, cam_forward, SH4DER_CURVE_RADIUS, SH4DER_CURVE_START, SH4DER_CURVE_SIDE);
memcpy(bent, ground_xyz, n * 3 * sizeof(float));   /* bend a copy: the drop moves with the eye */
sh4der_curve_apply_n(&c, bent, n, 3);
/* project and draw `bent` as you drew the flat ground */
```

Header: [include/sh4der_curve.h](../../include/sh4der_curve.h).

## How it works

For a ground point at x, z, the helper takes two distances from the point under the camera: how far the point is ahead, along the camera's forward direction on the ground, and how far it is to the side. It joins them into one distance d = sqrt(ahead² + side × across²). Nearer than `start`, nothing moves. Beyond it, the point is lowered by (d − start)² / (2 × radius).

That is how far the surface of a ball of that radius drops away below a flat line. It is close to the ball's true drop while the distance is small next to the radius: at a quarter of the radius the two differ by under 2 percent. The drop starts from 0 at `start` and grows smoothly, so there is no visible crease where the bend begins.

## How to add it

1. **Once per frame,** after the camera is placed: `sh4der_curve_make(&c, eye, forward, radius, start, side)`. `forward` is the camera's view direction; only its part along the ground is used, and its length does not matter.
2. **Before you project the ground,** lower its world positions. `sh4der_curve_apply_n(&c, xyz, n, stride)` lowers `n` positions, each x, y, z at the start of `stride` floats: a packed array of positions has stride 3, and a vertex of eight floats with its position first has stride 8. Only each y is written. `sh4der_curve_apply(&c, p)` lowers one point, and `sh4der_curve_drop(&c, x, z)` gives the drop for a loop of your own.
3. **Lower what stands on the ground** by the drop at its base: a turret, a tree, a building. Move the whole object down by `sh4der_curve_drop` at its foot, so it stays standing on the bent ground.
4. **Stop the ground at the horizon.** `sh4der_curve_reach(&c, height)` is how far the bent ground can be seen from an eye `height` metres over it. Beyond that distance lies the far side of the planet, which the eye could not see. Draw no ground past it: end the mesh there, or pull its far vertices onto it with `sh4der_curve_hold(&c, reach, &x, &z)`, which moves a point back toward the camera along its own direction.
5. **Find the curved horizon on the screen.** `sh4der_curve_horizon_dir(&c, height, azimuth, out)` gives the direction from the eye to the horizon at `azimuth` radians to the right of the view. Project it as a direction (no position) at a row of angles across the view: that is the arc. Fill the floor from the arc down, bring the sky down to it, and stand mountains, a sun or a skyline on it.
6. **Follow a screen point down to the ground** with `sh4der_curve_ray(&c, height, dir, out)`, when you look up a world map under each pixel or pick a place with the cursor. The ray from the eye along `dir` meets the bent ground farther out than it would meet the flat ground. The call gives the flat world point whose bent place the ray meets: its x and z in `out[0]` and `out[2]`, which are where to look up the world's maps and rules, and its bent height in `out[1]`. It returns 0 when the ray passes over the horizon.
7. **Project and draw as before.**

`sh4der_curve_make` returns 0, and sets a bend that lowers nothing, when the radius is not above 0, the start is below 0, or the camera looks straight up or down (its forward direction has no part along the ground).

## Variants

| `side` | What you see |
|---|---|
| 1 | A round planet: the ground falls away the same in every direction, and the horizon is an arc. |
| between 0 and 1 | A flatter arc: the ground falls away ahead more than at the sides. |
| 0 | Only the distance ahead counts: the far ground drops away, but the horizon stays a straight line. |

## Settings

| Macro | Value | What it does |
|---|---|---|
| `SH4DER_CURVE_RADIUS` | 400 | Metres: the planet's radius as it looks. A smaller radius bends harder and brings the horizon nearer. |
| `SH4DER_CURVE_START` | 20 | Metres from the point under the eye where the ground starts to fall. Everything nearer stays flat. |
| `SH4DER_CURVE_SIDE` | 1 | How much the distance to the side counts: 1 a round planet, 0 a bend ahead only. |

## Pitfalls

- **Keep flat layers inside the start.** A shadow map's square, a decal or a puddle drawn flat on the ground floats above the bent ground beyond the start. Set the start past the farthest of them.
- **Never draw past the reach.** Ground beyond `sh4der_curve_reach` is the planet's far side. It projects below the horizon, over the near ground. With a depth test it is hidden, but anything drawn without one (lines at a fixed depth, translucent sheets) shows it on top. With an eye 6.2 m over the ground, a 400 m radius and a 20 m start, the reach is about 73 m.
- **Draw the sky lower.** The bent ground uncovers what is behind it. A sky that stops at the flat horizon, or a floor colour filled up to the flat horizon, shows in the gap. Draw the sky down to the bottom of the screen, or at least below the flat horizon.
- **Bend a copy, every frame.** The drop depends on where the eye is, so the same vertex is lowered by a different amount each frame. Do not write the bend into the mesh you keep.
- **Bend world positions, not screen positions.** Apply it before the projection.
- **A start of 0 under a low camera** makes the ground fall away right under the eye. Keep the start at least as far as the bottom edge of the screen reaches on the ground.
- **The ground needs vertices to bend.** One large flat quad has only its corners lowered, so it stays flat between them. Give the ground enough rows to show the curve, especially far away.
- **One square root per point** beyond the start, none nearer. On a large mesh, bend only the vertices you will draw.

## Related

- [Distance Ramp](ramp.md): another strength by distance from the camera.
- [Fog Table Curves](fogcurve.md): haze that hides the far edge of the bent ground.

Header: [include/sh4der_curve.h](../../include/sh4der_curve.h). Test: [test/curve_test.c](../../test/curve_test.c), which runs with `make test`.
