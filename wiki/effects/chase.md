---
title: "Cat-and-mouse chase [chase]: a looping chase and its camera"
tags: [effect, chase, camera, routine, prototype]
updated: 2026-11-30
sources: [include/sh4der_chase.h, test/chase_test.c, demo/fur/catmouse_shots.h, README.md "The chase helper", AGENTS.md "Files"]
---
# Cat-and-mouse chase [chase]: a looping chase and its camera

**What you will learn:** how a chase can be a plain function of the time, and how a camera follows it without hitting the walls.
**For:** a programmer who wants a pet and a toy playing in a room, the same on every run.

> **In plain words.** The mouse has a few resting places. The cat creeps up on it, crouches and wiggles, springs, and lands just short; the mouse darts to the next place, straight away from the cat, and the cat sits and watches. Then it starts again. There is no state: give it a time and it tells you where both animals are, so it can run forwards or backwards and loops exactly.

## Try this first

1. `sh4der_chase_default`, give `n` and the resting places `w`, `sh4der_chase_init`, then `sh4der_chase_at(&c, t, &cat, &mouse)` each frame. A cycle is 8 s at the defaults: stalk 3.6, crouch 1.6, pounce 0.55, land 0.6, idle 1.65 (the dart takes 1.0). ADVISED, NOT RUN.
2. Camera: `sh4der_chase_cam_look` or `sh4der_chase_follow` (an eye at a set distance and height from a lagged target). Cut every room polygon with `sh4der_chase_cam_clip` when the eye may be near a wall. Keep the eye more than 0.6 m from an animal.
3. The demo's loop: 15 s of the whole room, 8 s on the cat (2 m away, 1.5 m up), 8 s on the mouse (1.3 m away, 0.5 m up), repeat (`demo/fur/catmouse_shots.h`).

**NOT RUN on a console.** Header: [sh4der_chase.h](../../include/sh4der_chase.h). Guide: [what do you want](../start-here/what-do-you-want.md). Used with [boxfur](boxfur.md).

## Tuning

| Macro | Default | Meaning |
|---|---|---|
| `SH4DER_CHASE_WAYPOINTS_MAX` | 8 | Most resting places |
| `SH4DER_CHASE_RECTS_MAX` | 16 | Most furniture rectangles avoided |
| `SH4DER_CHASE_CLIP_MAX` | 8 | Most vertices after the near cut |
