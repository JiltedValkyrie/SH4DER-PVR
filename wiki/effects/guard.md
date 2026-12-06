---
title: "Send checks [guard] (real hardware checks)"
tags: [effect, guard, hardware]
updated: 2026-12-06
sources: [include/sh4der_guard.h, README.md "Real hardware notes", README.md "Guard tuning"]
---
# Send checks [guard]: checks for what an emulator forgives

**What you will learn:** two faults that break a picture on a real Dreamcast but not on an emulator, and the checks that catch them before you send your polygons.
**For:** anyone sending their own quads, fans or strips to the graphics chip (the PVR; see the [glossary](../glossary.md)). Read this before you first run on a real console.

## What it is

These are small checks to run on your own shapes just before you send them to the graphics chip.

- **Triangles with no area.** If a triangle's three corners sit on one line on screen, it has no area. A real console draws it as a short bright stray line; an emulator draws nothing, so you never notice it there. The check drops such a triangle.
- **Settings blocks that were never filled in.** Every group of polygons is preceded by a polygon header: an 8-word block of settings (texture, blend, culling) that you fill in with KallistiOS's `pvr_poly_compile`. A header that was never filled in can stop a real console. The check refuses it.
- **Hair-thin triangles in a grid.** For a grid sent as rows of triangle strips, such as water or ground, a third check finds the triangles that have become as thin as a hair on screen, and sends the strip in pieces that leave them out.

**What it looks like:** nothing, which is the point: no stray bright lines, and no list of polygons that ends early.

## The faults these checks catch

| Fault | On a real console | On an emulator |
|---|---|---|
| A triangle with no area on screen (three corners on a line, or two the same) | Short bright lines | Nothing drawn |
| A polygon header that was never compiled (its command word is 0, which the chip reads as "end of list") | The list ends there, and the console can stop | Carries on |

## The checks

| Call | What it does |
|---|---|
| `sh4der_tri_area_ok` | Drops a triangle with no screen area, given its corners in view space (relative to the camera, before projection). |
| `sh4der_tri_area_px_ok` | The same test on corners already in screen pixels. |
| `sh4der_strip_rows_keep`, `sh4der_strip_run` | Judges each triangle of a strip between two rows of a grid, in pixels, then gives the runs of good triangles to send, leaving out the slivers. |
| `sh4der_poly_hdr_ok` | Refuses a polygon header that was never compiled. |

## Try this first

1. For each polygon header: compile it with `pvr_poly_compile`, then call `sh4der_poly_hdr_ok(hdr)`. If it returns 1, send the header; if 0, do not.
2. For each triangle in view space (before projection): call `sh4der_tri_area_ok(a, b, c, near_z, SH4DER_GUARD_MIN_AREA2)`. If it returns 1, send the triangle; if 0, drop it.

Header: [include/sh4der_guard.h](../../include/sh4der_guard.h).

## How to add it

1. **Headers:** call `int sh4der_poly_hdr_ok(const uint32_t hdr[8])` on the header's eight words (a KallistiOS `pvr_poly_hdr_t`, on a 4-byte boundary) before you send it. A debug assert at the place you send it works well.
2. **Triangles in view space:** call `int sh4der_tri_area_ok(const float a[3], const float b[3], const float c[3], float near_z, float min_area2)`. In each point, x is to the right, y is up or down, and z is the depth in front of the camera (positive in front). `near_z` is the depth of your near clipping plane, above 0. A triangle with a corner nearer than `near_z` always returns 1: this check does not judge it, so clip it yourself first.
3. **Triangles in pixels:** call `int sh4der_tri_area_px_ok(ax, ay, bx, by, cx, cy, SH4DER_GUARD_MIN_AREA2_PX)`.
4. **A grid sent as row strips** (water, ground), for each pair of neighbouring rows:
   - Call `sh4der_strip_rows_keep(row0, row1, stride, cols, SH4DER_GUARD_MIN_AREA2_PX, keep)`. The rows hold each point's screen x and y, `stride` floats apart. It marks each of the strip's `2 * (cols - 1)` triangles in `keep[]` as good or not.
   - Set `t = 0`. While `len = sh4der_strip_run(keep, 2 * (cols - 1), &t, &first)` is above 0, send strip points `first` to `first + len + 1` as one strip, with the end-of-strip flag on the last point.

   Draw these strips with back-face culling off: a piece that starts on an odd-numbered triangle faces the other way.

## Settings

| Macro | Value | Meaning |
|---|---|---|
| `SH4DER_GUARD_MIN_AREA2` | 1.0e-7 | Twice the area, measured in (x / z, y / z), below which a triangle is dropped. That is about 0.01 of a square pixel at 640 x 480 with a 90 degree field of view, so only a triangle with no area at all is dropped. |
| `SH4DER_GUARD_MIN_AREA2_PX` | 0.5 | Twice the screen area, in square pixels, below which a strip triangle is dropped. Dropping it leaves a hole of under a quarter of a square pixel. |

## Pitfalls

- A triangle with a corner behind the near plane is left to your own clipping code.
- The header must sit on a 4-byte boundary for the check.
- Fans seen edge-on make triangles with no area, for example [Light pools](pool.md) on flat ground seen from low down. A mesh with a band whose inner edge is the centre point, such as the first band of the [Screen spotlight](torch.md)'s bright core, always has them. Check every triangle.
- A grid sent as row strips makes slivers wherever two rows land on the same screen line: far rows squeezed together at the horizon, or a wave crest that folds one row over the next. Each sliver can show as a line across the picture; send the grid with the strip runs.

## See also

- The checks are part of the call orders of [Sparks and tracers](spark.md), [Lightning](bolt.md), [Light pools](pool.md) and [Planar reflection](pl4nar.md).
- [Errata](../errata/README.md), [fault catcher](../methods/fault-catcher.md)
