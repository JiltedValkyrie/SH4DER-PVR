---
title: "Effect world camera for the scene [fxcam]: your own ground and walls drawn from the rain's camera"
tags: [effect, fxcam, routine, camera, weather, prototype]
updated: 2026-12-04
sources: [include/sh4der_fxcam.h, test/fxcam_test.c, README.md "The fxcam helper", demo/weather/weather_scene.h, AGENTS.md "Files"]
---
# Effect world camera for the scene [fxcam]: your own ground and walls drawn from the rain's camera

**What you will learn:** how to draw a scene's own ground and walls with the same camera the rain, splashes and puddles use, and how to drive that camera from a test walk.
**For:** a programmer putting the weather effects into a scene that draws its own quads.

> **In plain words.** The rain is drawn from the effect world's camera. If your street is drawn from a different camera, even one that is nearly the same, drops land in the wrong place or show through a wall. This hands your street the effect world's camera, and cuts a quad that runs past your feet instead of dropping it, so the ground under you does not vanish.

## Try this first

1. Once a frame: `sh4der_fxcam_pose(&world, &pose, eye_height, pitch, fov_y, 640, 480)` from your walk's pose (`sh4der_campath.h`), or set the camera yourself with `sh4der_fx_camera`. ADVISED.
2. Each of your quads: `sh4der_fxcam_quad(&world, corners, uv, colours, 0.1f, records)`, then your own header and the records it gives (3 to 5, or none). A near depth of 0.1 m is the puddles' `SH4DER_PUDDLE_NEAR` (README "Puddle tuning"). ADVISED.
3. A camera for `sh4der_chase.h`'s kit (a 640 x 480 screen): `sh4der_fxcam_chase(&world, &cam)`. ADVISED.

No tuning macros. On a console: NOT RUN, no figures.

Header: [include/sh4der_fxcam.h](../../include/sh4der_fxcam.h).

## What it does

- **Two ways to say "which way am I facing".** The effect world's camera has yaw 0 looking along +z. A test walk has yaw 0 looking along -z. `sh4der_fxcam_yaw` turns one into the other (pi minus the yaw, the same both ways), and `sh4der_fxcam_pose` puts the effect world's camera where the walk stands.
- **The quad cut.** Your quad's four corners go into the camera's view. Corners behind the near depth are moved forward onto it, with their texture place and colour carried along. What is left (3, 4 or 5 corners) is written as one strip, the last one ended, with the same screen place and depth key the rain gets. A quad wholly behind gives nothing.
- **The chase kit.** The same camera as a `sh4der_chase_cam_t`, so the kit's point and matrix agree with the effects.

Header only. CPU only. It sends nothing, allocates nothing and leaves XMTRX alone. Host tested (`test/fxcam_test.c`); NOT RUN on a console.

The puddles' quads go through it, and the weather cost run (`demo/weather/`) draws its street and house with it.

## Cost

| Item | Cost | Status |
|---|---|---|
| CPU a quad | four view transforms (three dots each), up to two cut points, one reciprocal a record | NOT MEASURED. ESTIMATE |
| RAM | 32 B a record, 5 records at most | exact |

## Pitfalls

- The corners go in order round the quad. A crossed order gives a bow-tie strip.
- The chase kit's screen centre is fixed at 320, 240: `sh4der_fxcam_chase` is for a 640 x 480 screen only.
- A near of 0 or less sends nothing: pass the depth you want cut at, above 0.

## Related

- [Effect world [fxbase]](fxbase.md), [Puddles [puddle]](puddle.md), [Test camera walk [campath]](campath.md), [Chase helper [chase]](chase.md), [Cost sweep [costsweep]](costsweep.md)
