---
title: "Effect world camera for the scene [fxcam]: your own ground and walls drawn from the rain's camera"
tags: [effect, fxcam, routine, camera, weather]
updated: 2026-12-06
sources: [include/sh4der_fxcam.h, test/fxcam_test.c, README.md "The fxcam helper", demo/weather/weather_scene.h]
---
# Effect world camera for the scene [fxcam]: your own ground and walls drawn from the rain's camera

**What you will learn:** how to draw your scene's own ground and walls with the same camera that the rain, splashes and puddles use, and how to drive that camera from a test camera walk.
**For:** a programmer putting the weather effects into a scene that draws its own quads (four-cornered polygons).

## What it is

The weather effects (rain, splashes, puddles) keep one shared record of the scene, the effect world: its wet and dry boxes, its wind, its clock and its camera ([fx base](fxbase.md)). The rain is drawn from the camera stored in that effect world. If your street is drawn from a different camera, even one that is nearly the same, drops land in the wrong place or show through a wall. This helper (fxcam, `sh4der_fxcam.h`) lets your street use the effect world's camera.

It also handles a quad that runs past your feet. Instead of dropping the whole quad when part of it is behind the camera, it cuts the quad at a near distance, so the ground under you does not vanish.

**What it looks like:** nothing of its own. Rain lands exactly on your ground and stops exactly at your walls.

## The parts

| Call | What it does |
|---|---|
| `sh4der_fxcam_yaw` | Turns a test walk's yaw (where 0 looks along -z) into the effect world's yaw (where 0 looks along +z). The rule is pi minus the yaw, and it works the same in both directions. |
| `sh4der_fxcam_pose` | Puts the effect world's camera where a [campath](campath.md) test walk stands. |
| `sh4der_fxcam_quad` | Cuts one of your quads at a near depth and writes it out as one triangle strip of 3 to 5 vertex records, with the last one marked as the end of the strip. Each vertex gets the same screen position and depth value the rain gets. Corners behind the near depth are moved onto it, and their texture coordinates and colour move with them. A quad wholly behind the near depth gives nothing. |
| `sh4der_fxcam_chase` | Turns the same camera into the camera of the chase kit (the camera helpers in [chase](chase.md) that look at a point, project points and build a view matrix), so the points it projects and the matrix it builds agree with the effects. |

The helper sends nothing to the graphics chip and allocates no memory. It also leaves XMTRX alone (XMTRX is the SH-4 processor's matrix register, which other code may be using).

## Try this first

1. Once per frame, from your walk's pose: `sh4der_fxcam_pose(&world, &pose, eye_height, pitch, fov_y, 640, 480)`. Or set the effect world's camera yourself from an eye position, a yaw, a pitch and a field of view with `sh4der_fx_camera`.
2. For each of your quads: `n = sh4der_fxcam_quad(&world, corners, uv, colours, 0.1f, records)`. Then send your own polygon header (the block that tells the graphics chip how to draw the polygons after it; How to add it explains it) followed by the `n` records. A near depth of 0.1 m is the same as the puddles use (`SH4DER_PUDDLE_NEAR`).

Header: [include/sh4der_fxcam.h](../../include/sh4der_fxcam.h).

## How to add it

1. Set up the [effect world](fxbase.md) as usual.
2. Every frame, give it a camera: `sh4der_fxcam_pose(sh4der_fxworld_t *world, const sh4der_campath_pose_t *pose, float eye_y, float pitch, float fov_y, int w, int h)`. It returns what `sh4der_fx_camera` returns. Or call `sh4der_fx_camera` yourself.
3. For each quad: `unsigned sh4der_fxcam_quad(const sh4der_fxworld_t *world, const float p[4][3], const float uv[4][2], const uint32_t argb[4], float near, sh4der_emit_rec_t out[5])`. Give the corners in order round the quad. Send your polygon header (the block that tells the graphics chip how to draw the polygons after it), then `out[0]` to `out[n - 1]`. A return of 0 means send nothing.
4. If you use the chase kit, call `sh4der_fxcam_chase(&world, &cam)` after the camera is set.

## Settings

There are no tuning macros. The near depth is an argument you pass. The puddles use `SH4DER_PUDDLE_NEAR`, which is 0.1 (see the README section "Puddle tuning").

## Pitfalls

- Give the corners in order round the quad. If the order crosses over, you get a bow-tie shaped strip.
- The chase kit's screen centre is fixed at 320, 240, so `sh4der_fxcam_chase` works for a 640 x 480 screen only.
- A near depth of 0 or less sends nothing. Pass the depth you want the quad cut at, above 0.
- Give `out` room for 5 records (32 bytes each).

## See also

- [Effect world [fxbase]](fxbase.md), [Puddles [puddle]](puddle.md), [Test camera walk [campath]](campath.md), [Chase helper [chase]](chase.md), [Cost sweep [costsweep]](costsweep.md)
