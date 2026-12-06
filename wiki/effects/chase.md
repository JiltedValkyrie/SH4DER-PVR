---
title: "Cat-and-mouse chase (chase)"
tags: [effect, chase, camera, routine]
updated: 2026-12-06
sources: [include/sh4der_chase.h, include/sh4der_critter.h, test/chase_test.c, demo/fur/catmouse_shots.h, README.md "The chase helper"]
---
# Cat-and-mouse chase (chase)

**What you will learn:** how a looping chase can be a plain function of the time, and how a camera follows it without going through the walls.
**For:** a programmer who wants a pet and a toy playing in a room, the same on every run.

## What it is

The mouse has a few resting places. The cat creeps up on it, crouches and wiggles, springs, and lands just short; the mouse darts to the next place, straight away from the cat, and the cat sits and watches. Then it starts again. Nothing is stored between frames: give it a time and it tells you where both animals are and how they are posed, so it loops exactly and can even run backwards.

**What it looks like:** a cat stalking low with its tail swaying, a pounce with a little hop, and a mouse scurrying off.

## The parts

| Part | What it does |
|---|---|
| **The chase** (`sh4der_chase_at`) | Both animals' place, facing and pose at a time t. The cat's `mode` is `SH4DER_CHASE_STALK`, `_CROUCH`, `_POUNCE`, `_LAND` or `_IDLE`. |
| **The camera kit** | An eye looking at a point (`sh4der_chase_cam_look`), a close-up eye placed round a target (`sh4der_chase_follow`), a point onto the screen (`sh4der_chase_cam_point`), the same as a matrix (`sh4der_chase_cam_matrix`), and a near-plane cut for polygons (`sh4der_chase_cam_clip`). |
| **Free floor** (`sh4der_chase_free`) | Whether a point is a margin clear of the furniture rectangles and the room's walls: use it to check resting places and camera spots. |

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

One loop lasts stalk + crouch + pounce + land + idle: 8 s at the defaults. A camera loop that works: 15 s of the whole room, 8 s on the cat (2 m away, 1.5 m up), 8 s on the mouse (1.3 m away, 0.5 m up) (`demo/fur/catmouse_shots.h`).

Header: [include/sh4der_chase.h](../../include/sh4der_chase.h).

## How to add it

1. `sh4der_chase_default(&c)` fills the timings and distances. Set `c.n` (2 to `SH4DER_CHASE_WAYPOINTS_MAX`) and each `c.w[k]` (x, z). Change any timing you like.
2. `sh4der_chase_init(&c)` works out the routes. It returns 0 for fewer than 2 waypoints, two waypoints within 0.1 m of each other, a timing at or under 0, or `land_off` not under `stand_off`.
3. Each frame: `sh4der_chase_at(&c, t, &cat, &mouse)`, t in seconds. Pose your models from the fields: the cat's `x, y, z, yaw, pitch, crouch, wiggle, head_yaw, head_pitch, gait, stride, tail_up, tail_phase, mode`; the mouse's `x, z, yaw, gait, run, nibble`. For the block animals, `sh4der_critter_cat_pose(&cat, pose)` and `sh4der_critter_mouse_pose(&mouse, pose)` ([boxfur](boxfur.md)) turn these into part matrices.
4. The camera: `sh4der_chase_cam_look(&cam, eye, target, focal)` or `sh4der_chase_follow(&cam, target, az, dist, height, focal)` (az in radians from +x toward +z, height above the floor). `focal` is in pixels on a 640 x 480 screen (640 is about 53 degrees across).
5. Draw: `sh4der_chase_cam_matrix(&cam, &m)` and load it into XMTRX, or `sh4der_chase_cam_point(&cam, p, s)` a point (s gets x, y and 1 / depth; the return is the depth in metres, negative behind the eye).
6. When the eye can be near a wall, cut each room polygon first: `n2 = sh4der_chase_cam_clip(&cam, near, in, n, out)`. A `sh4der_chase_vert_t` holds the place, u, v and colour; at most `SH4DER_CHASE_CLIP_MAX` - 1 corners go in.

## Settings

| Macro | Value | Meaning |
|---|---|---|
| `SH4DER_CHASE_WAYPOINTS_MAX` | 8 | Most resting places |
| `SH4DER_CHASE_RECTS_MAX` | 16 | Most furniture rectangles |
| `SH4DER_CHASE_CLIP_MAX` | 8 | Most corners after the near cut |

The defaults `sh4der_chase_default` sets (seconds and metres): `stalk` 3.6, `crouch` 1.6, `pounce` 0.55, `land` 0.6, `idle` 1.65, `dart` 1.0; `stand_off` 1.2, `land_off` 0.62, `hop` 0.30, `stride` 0.34, `mouse_stride` 0.11.

## Pitfalls

- **Call `sh4der_chase_init` again after every change** to `n`, `w` or a timing.
- **Keep the eye more than 0.6 m from an animal**, or it fills the screen.
- **The camera must not look straight up or down** with `sh4der_chase_cam_look`.
- **Put the resting places on free floor** (check with `sh4der_chase_free`): the animals run straight lines between them.

## See also

- [boxfur](boxfur.md): the furry block cat and mouse this was made for.
- [fur](fur.md): shell fur.
- [What do you want to make?](../start-here/what-do-you-want.md)
