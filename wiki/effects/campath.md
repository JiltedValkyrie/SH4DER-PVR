---
title: "Test camera walk (campath)"
tags: [effect, campath, routine, test, camera]
updated: 2026-12-06
sources: [include/sh4der_campath.h, test/campath_test.c, wiki/reference.md "The campath helper"]
---
# Test camera walk (campath)

**What you will learn:** how to walk a test camera the same way, at the same speed, in every stage of a test.
**For:** a programmer writing a cost test where the cost depends on where the camera stands and looks.

## What it is

A cost test often runs the same scene several times, once for each setting it compares (each run is a "stage"). If one stage walks the camera fast and another walks it slowly, their results cannot be compared, because different ground comes into view each frame. The test camera walk (campath) solves this: you give it a frame number and it tells you where the camera stands and which way it faces. Every stage then sees exactly the same frames.

**What it looks like:** a camera that walks forward and back, spins on the spot, or walks round a circle, always at the same steady pace.

## The three moves

| Move | What it does | `len` means | `side` means |
|---|---|---|---|
| `SH4DER_CAMPATH_LINE` | Forward a distance, then back to the start, facing the same way all along. | metres out | not used |
| `SH4DER_CAMPATH_SPIN` | A turn on the spot. | radians to turn | +1 right, -1 left |
| `SH4DER_CAMPATH_CIRCLE` | One walk round a circle, facing the way it walks. | the radius in metres | the centre +1 right, -1 left of the start |

Every move starts with a few frames (`lead` of them) where the camera stands still at the move's start. These frames are not counted in the results: the camera has just jumped there from wherever the last move ended, so they are not typical.

## Try this first

```c
sh4der_campath_move_t m = { SH4DER_CAMPATH_LINE, x, z, yaw, 20.0f,
                            SH4DER_CAMPATH_WALK, 0, SH4DER_CAMPATH_LEAD };
unsigned n = sh4der_campath_frames(&m);
for (unsigned f = 0; f < n; f++) {
    sh4der_campath_pose_t p;
    int counted = sh4der_campath_pose(&m, f, &p);
    /* place the camera at p.x, p.z facing p.yaw; time the frame only when counted is 1 */
}
```

Header: [include/sh4der_campath.h](../../include/sh4der_campath.h).

## How to add it

1. Fill one `sh4der_campath_move_t` for each move: `kind`, the start pose `x0`, `z0`, `yaw0`, then `len`, `speed` (metres per frame for LINE and CIRCLE, radians per frame for SPIN; it must be above 0), `side` and `lead`.
2. On your PC (the host build), before you run on a Dreamcast, check the move stays on clear ground: `sh4der_campath_clear(&m, x0, x1, z0, z1, circles, n)` returns how many frames fall outside the rectangle or inside one of the `n` circles (each x, z, radius). 0 means clear.
3. `sh4der_campath_frames(&m)` is the move's whole length (lead plus counted frames); `sh4der_campath_body(&m)` is the counted frames alone. Both are 0 for a move that is not well formed.
4. Each frame, call `sh4der_campath_pose(&m, f, &p)`. It returns 1 on a counted frame. It returns 0 on a lead frame, or once you are past the end; past the end, the camera stays at the last pose.

The yaw is the camera's turn about the up axis. A camera at yaw `yaw` walks forward along (sin yaw, -cos yaw) in x and z.

## Settings

| Macro | Value | Meaning |
|---|---|---|
| `SH4DER_CAMPATH_WALK` | 0.12 | Walking speed, metres per frame |
| `SH4DER_CAMPATH_TURN` | 0.0733 | Turning speed, radians per frame |
| `SH4DER_CAMPATH_LEAD` | 15 | Frames held at a move's start, not counted |

## Pitfalls

- **Count frames, not seconds.** The camera moves the same distance every frame, however long the frame took. That is what makes the stages comparable.
- **Leave out the lead frames** when you add up results: the camera has just jumped.
- **Your engine measures yaw differently?** Convert your yaw first: forward here is (sin yaw, -cos yaw).
- **Check the walk on the host** with `sh4der_campath_clear` before a console run, or the camera may walk through a wall.

## See also

- [costsweep](costsweep.md): runs settings over these moves and writes the result pages.
- [distfade](distfade.md): the ground layer that fades by distance. The shadow demo (the town shadow program in `demo/psm`) has a test that fades the shadow by distance and walks the camera along these paths. It uses [route A](../glossary.md), the way of making shadows where the graphics chip draws the shadow map. It is described in the README, section "The shadow demo's shadow fade test (route A)".
- [fxcam](fxcam.md): turns a campath pose into the camera used by the particle effects (rain, snow, sparks).
