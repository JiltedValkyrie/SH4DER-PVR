---
title: "Effect world camera for the scene [fxcam]: your own ground and walls drawn from the rain's camera"
tags: [effect, fxcam, routine, camera, weather]
updated: 2026-12-06
sources: [include/sh4der_fxcam.h, test/fxcam_test.c, README.md "The fxcam helper", demo/weather/weather_scene.h]
---
# Effect world camera for the scene [fxcam]: your own ground and walls drawn from the rain's camera

**What you will learn:** how to draw a scene's own ground and walls with the same camera the rain, splashes and puddles use, and how to drive that camera from a test walk.
**For:** a programmer putting the weather effects into a scene that draws its own quads.

## What it is

The rain is drawn from the [effect world's](fxbase.md) camera. If your street is drawn from a different camera, even one that is nearly the same, drops land in the wrong place or show through a wall. This helper hands your street the effect world's camera, and cuts a quad that runs past your feet instead of dropping it, so the ground under you does not vanish.

**What it looks like:** nothing of its own. Rain lands exactly on your ground and stops exactly at your walls.

## The parts

| Call | What it does |
|---|---|
| `sh4der_fxcam_yaw` | Turns a test walk's yaw (0 looks along -z) into the effect world's (0 looks along +z): pi minus the yaw, the same both ways. |
| `sh4der_fxcam_pose` | Puts the effect world's camera where a [campath](campath.md) walk stands. |
| `sh4der_fxcam_quad` | Cuts one of your quads at a near depth and writes it as one strip of 3 to 5 records, the last one ended, with the same screen place and depth key the rain gets. Corners behind the near depth are moved onto it, their texture place and colour carried along. A quad wholly behind gives nothing. |
| `sh4der_fxcam_chase` | The same camera as a [chase](chase.md) kit camera, so its point and matrix agree with the effects. |

It sends nothing, allocates nothing and leaves XMTRX alone.

## Try this first

1. Once a frame: `sh4der_fxcam_pose(&world, &pose, eye_height, pitch, fov_y, 640, 480)` from your walk's pose, or set the camera yourself with `sh4der_fx_camera`.
2. Each of your quads: `n = sh4der_fxcam_quad(&world, corners, uv, colours, 0.1f, records)`, then your own header and the `n` records. A near of 0.1 m is the puddles' `SH4DER_PUDDLE_NEAR`.

Header: [include/sh4der_fxcam.h](../../include/sh4der_fxcam.h).

## How to add it

1. Set up the [effect world](fxbase.md) as usual.
2. Each frame, give it a camera: `sh4der_fxcam_pose(sh4der_fxworld_t *world, const sh4der_campath_pose_t *pose, float eye_y, float pitch, float fov_y, int w, int h)` (returns what `sh4der_fx_camera` returns), or call `sh4der_fx_camera` yourself.
3. For each quad: `unsigned sh4der_fxcam_quad(const sh4der_fxworld_t *world, const float p[4][3], const float uv[4][2], const uint32_t argb[4], float near, sh4der_emit_rec_t out[5])`. The corners go in order round the quad. Send your polygon header, then `out[0]` to `out[n - 1]`. A return of 0 means send nothing.
4. If you use the chase kit: `sh4der_fxcam_chase(&world, &cam)` after the camera is set.

## Settings

No tuning macros. The near depth is your argument; the puddles use `SH4DER_PUDDLE_NEAR` 0.1 (README "Puddle tuning").

## Pitfalls

- Corners in order round the quad. A crossed order gives a bow-tie strip.
- The chase kit's screen centre is fixed at 320, 240: `sh4der_fxcam_chase` is for a 640 x 480 screen only.
- A near of 0 or less sends nothing: pass the depth you want cut at, above 0.
- Give `out` room for 5 records (32 bytes each).

## See also

- [Effect world [fxbase]](fxbase.md), [Puddles [puddle]](puddle.md), [Test camera walk [campath]](campath.md), [Chase helper [chase]](chase.md), [Cost sweep [costsweep]](costsweep.md)
