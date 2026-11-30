---
title: "Test camera walk [campath]: the same camera moves in every stage of a test"
tags: [effect, campath, routine, test, camera, prototype]
updated: 2026-11-29
sources: [include/sh4der_campath.h, test/campath_test.c, README.md "The campath helper", demo/psm/psm_fade_sweep.h, AGENTS.md "Files"]
---
# Test camera walk [campath]: the same camera moves in every stage of a test

**What you will learn:** how a console test walks its camera the same way, at the same speed, in every stage, so the stages can be compared frame by frame.
**For:** a programmer writing a cost test where the cost depends on where the camera stands and looks.

> **In plain words.** If one test walks the camera fast and another slowly, their costs cannot be compared: different ground comes into view each frame. This gives the camera's place and direction for each frame number, so every stage of a test sees exactly the same frames.

## Try this first

1. The walk speed: `SH4DER_CAMPATH_WALK` 0.12 m a frame (3.6 m/s at 30 frames a second, the shadow demo's walk). ADVISED.
2. The turn speed: `SH4DER_CAMPATH_TURN` 0.0733 rad a frame (2.2 rad/s at 30 frames a second, its stick turn). ADVISED.
3. Held frames before a move counts: `SH4DER_CAMPATH_LEAD` 15. ADVISED.
4. Check the walk on the host first with `sh4der_campath_clear` against the walls and obstacles. ADVISED.

On a console: NOT RUN, no figures.

Header: [include/sh4der_campath.h](../../include/sh4der_campath.h).

## What it does

Three moves, each from its own start:

- **Line:** forward a distance, then back to the start, facing the same way all along.
- **Spin:** a turn on the spot, right or left.
- **Circle:** one walk round a circle, always facing the way it walks, the centre to the right or the left of the start's heading.

A move begins with a few held frames that are not counted, because the camera jumps to the move's start from wherever the last move ended. `sh4der_campath_pose` returns 0 for those.

Header only. CPU only. Version: PROTOTYPE v0.1, host tested (`test/campath_test.c`); NOT RUN on a console.

## Cost

| Item | Cost | Status |
|---|---|---|
| CPU a call | one sine and cosine pair and a few multiplies | NOT MEASURED. ESTIMATE |
| RAM | 32 B a move | as-stated |

## Tuning

| Macro | Default | Meaning | Status |
|---|---|---|---|
| `SH4DER_CAMPATH_WALK` | 0.12 | Metres a frame | ADVISED |
| `SH4DER_CAMPATH_TURN` | 0.0733 | Radians a frame | ADVISED |
| `SH4DER_CAMPATH_LEAD` | 15 | Frames held, not counted | ADVISED |

## Pitfalls

- Count frames, not seconds: a slow frame does not move the camera less. That is what makes stages comparable.
- Forward is (sin yaw, -cos yaw): a program with another convention must turn its yaw first.

## Related

- [Cost sweep [costsweep]](costsweep.md), [Shadow fade by distance [distfade]](distfade.md), [Benchmarking](../methods/benchmarking.md)
