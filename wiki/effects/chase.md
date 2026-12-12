---
title: "Cat-and-mouse chase (chase)"
tags: [effect, chase, camera, routine]
updated: 2026-12-06
sources: [include/sh4der_chase.h, include/sh4der_critter.h, test/chase_test.c, demo/fur/catmouse_shots.h, wiki/reference.md "The chase helper"]
---
# Cat-and-mouse chase (chase)

**What you will learn:** how to make a looping chase that is worked out from the time alone, and how a camera follows it without going through the walls.
**For:** a programmer who wants a pet and a toy playing in a room, the same on every run.

## What it is

The mouse has a few resting places. The cat creeps up on it, crouches and wiggles, springs, and lands just short; the mouse darts to the next place, straight away from the cat, and the cat sits and watches. Then it starts again. Nothing is stored between frames: give it a time and it tells you where both animals are and how they are posed, so it loops exactly and can even run backwards.

**What it looks like:** a cat stalking low with its tail swaying, a pounce with a little hop, and a mouse scurrying off.

## The parts

| Part | What it does |
|---|---|
| **The chase** (`sh4der_chase_at`) | Both animals' place, facing and pose at a time t. The cat's `mode` is `SH4DER_CHASE_STALK`, `_CROUCH`, `_POUNCE`, `_LAND` or `_IDLE`. |
| **The camera kit** | A camera that looks from an eye position at a point (`sh4der_chase_cam_look`); a close-up camera placed at an angle and distance round a target (`sh4der_chase_follow`); a call that turns a 3D point into a screen position (`sh4der_chase_cam_point`); the same projection as a matrix (`sh4der_chase_cam_matrix`); and a call that cuts off the parts of a polygon too close to the camera (`sh4der_chase_cam_clip`). |
| **Free floor** (`sh4der_chase_free`) | Tells you whether a point on the floor is at least a set distance (the margin) away from every piece of furniture (given as rectangles) and from the room's walls. Use it to check resting places and camera spots. |

## Try this first

```c
sh4der_chase_t c;
sh4der_chase_default(&c);
c.n = 4;                                  /* the resting places, x and z */
c.w[0][0] = -1.5f; c.w[0][1] = -1.0f;     /* ... and w[1] to w[3] */
if (!sh4der_chase_init(&c)) { /* bad waypoints or timings */ }

/* each frame */
sh4der_chase_cat_t cat;
sh4der_chase_mouse_t mouse;
sh4der_chase_at(&c, t, &cat, &mouse);
```

One loop lasts stalk + crouch + pounce + land + idle: 8 s at the defaults. The demo plays three camera shots in turn, and this timing works well: 15 s of the whole room, 8 s on the cat (2 m away, 1.5 m up), 8 s on the mouse (1.3 m away, 0.5 m up) (`demo/fur/catmouse_shots.h`).

Header: [include/sh4der_chase.h](../../include/sh4der_chase.h).

## How to add it

1. `sh4der_chase_default(&c)` fills in the timings and distances. Then set `c.n`, the number of resting places (waypoints, 2 to `SH4DER_CHASE_WAYPOINTS_MAX`), and each place's floor position `c.w[k]` (x, z). Change any timing you like.
2. `sh4der_chase_init(&c)` works out the routes between the places. It returns 0 for fewer than 2 waypoints, two waypoints within 0.1 m of each other, a timing at or under 0, or `land_off` not under `stand_off` (`stand_off` is how far from the mouse the cat stops to crouch, and `land_off` is how far short of the mouse the cat lands after its pounce).
3. Each frame: `sh4der_chase_at(&c, t, &cat, &mouse)`, t in seconds. Pose your models from the fields: the cat's `x, y, z, yaw, pitch, crouch, wiggle, head_yaw, head_pitch, gait, stride, tail_up, tail_phase, mode`; the mouse's `x, z, yaw, gait, run, nibble`. If you use the furry cat and mouse built from boxes ([boxfur](boxfur.md)), `sh4der_critter_cat_pose(&cat, pose)` and `sh4der_critter_mouse_pose(&mouse, pose)` turn these fields into one matrix for each body part (the position and turn of the head, each leg, the tail and so on).
4. The camera: `sh4der_chase_cam_look(&cam, eye, target, focal)` or `sh4der_chase_follow(&cam, target, az, dist, height, focal)` (az in radians from +x toward +z, height above the floor). `focal` is in pixels on a 640 x 480 screen (640 is about 53 degrees across).
5. Draw: `sh4der_chase_cam_matrix(&cam, &m)` gives the camera matrix; load it into XMTRX (the SH-4 processor's built-in matrix register, which transforms your vertices; see the [glossary](../glossary.md) for the SH-4), or `sh4der_chase_cam_point(&cam, p, s)` for a single point (s gets x, y and 1 / depth; the return is the depth in metres, negative behind the eye).
6. When the eye can be near a wall, part of a room polygon can end up behind the camera, which draws badly. Cut each room polygon at a near distance first: `n2 = sh4der_chase_cam_clip(&cam, near, in, n, out)`. Each corner is a `sh4der_chase_vert_t` (position, texture u and v, colour). A polygon may have at most `SH4DER_CHASE_CLIP_MAX` - 1 corners going in.

## Settings

| Macro | Value | Meaning |
|---|---|---|
| `SH4DER_CHASE_WAYPOINTS_MAX` | 8 | Most resting places |
| `SH4DER_CHASE_RECTS_MAX` | 16 | Most furniture rectangles |
| `SH4DER_CHASE_CLIP_MAX` | 8 | Most corners after the near cut |

The defaults `sh4der_chase_default` sets (seconds and metres): `stalk` 3.6, `crouch` 1.6, `pounce` 0.55, `land` 0.6, `idle` 1.65, `dart` 1.0; `stand_off` 1.2, `land_off` 0.62, `hop` 0.30 (how high the pounce goes), `stride` 0.34 (the length of the cat's step), `mouse_stride` 0.11 (the length of the mouse's step).

## Pitfalls

- **Call `sh4der_chase_init` again after every change** to `n`, `w` or a timing.
- **Keep the camera more than 0.6 m from an animal**, or the animal fills the screen.
- **The camera must not look straight up or down** with `sh4der_chase_cam_look`.
- **Put the resting places on free floor** (check with `sh4der_chase_free`): the animals run straight lines between them.

## See also

- [boxfur](boxfur.md): the furry block cat and mouse this was made for.
- [fur](fur.md): shell fur.
- [What do you want to make?](../start-here/what-do-you-want.md)
