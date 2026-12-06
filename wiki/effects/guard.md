---
title: "Send checks [guard] (real hardware checks)"
tags: [effect, guard, hardware]
updated: 2026-12-06
sources: [include/sh4der_guard.h, README.md "Real hardware notes", README.md "Guard tuning"]
---
# Send checks [guard]: checks for what an emulator forgives

**What you will learn:** the checks every hand-made polygon should pass, and the faults that stop a real console but not an emulator, and the checks for them.
**For:** anyone sending their own quads, fans or strips to the PVR. Read this before your first console run.

## What it is

Checks to run before you send your own shapes to the console. One drops a triangle that has no area (its three points sit in a line), because a real console draws it as a bright stray line while an emulator draws nothing. One refuses a shape's settings block (its polygon header) that was never set up, which can stop a real console. A third is for grids sent as strips, such as water or ground: it finds the triangles that have gone as thin as a hair on screen and sends the strip in pieces around them.

**What it looks like:** nothing, which is the point: no stray bright lines, no list that ends early.

## The faults these checks catch

| Fault | On a real console | On an emulator |
|---|---|---|
| A triangle with no screen area (three points on a line, or two the same) | short bright lines | nothing drawn |
| A polygon header never compiled (its command word is 0, which means "end of list") | the list ends; the console can stop | carries on |

## The checks

| Call | What it does |
|---|---|
| `sh4der_tri_area_ok` | Drops a triangle with no screen area, from view-space points. |
| `sh4der_tri_area_px_ok` | The same test on points already in screen pixels. |
| `sh4der_strip_rows_keep`, `sh4der_strip_run` | A strip between two rows of a grid, judged triangle by triangle in pixels and sent as runs that leave out the slivers. |
| `sh4der_poly_hdr_ok` | Refuses a polygon header that was never compiled. |

## Try this first

1. Each polygon header: compile it (`pvr_poly_compile`), then `sh4der_poly_hdr_ok(hdr)`: 1 send it, 0 refuse it.
2. Each projected triangle: `sh4der_tri_area_ok(a, b, c, near_z, SH4DER_GUARD_MIN_AREA2)`: 1 send it, 0 drop it.

Header: [include/sh4der_guard.h](../../include/sh4der_guard.h).

## How to add it

1. **Headers:** `int sh4der_poly_hdr_ok(const uint32_t hdr[8])` on the header's eight words (a KallistiOS `pvr_poly_hdr_t`, 4-byte aligned), before it is sent. Best as a debug assert where you send it.
2. **Triangles in view space:** `int sh4der_tri_area_ok(const float a[3], const float b[3], const float c[3], float near_z, float min_area2)`. Points are x right, y up or down, z the depth along the view (positive in front). `near_z` is your near plane's depth, above 0. A triangle with a point nearer than `near_z` returns 1: it is not judged here, so clip it first.
3. **Triangles in pixels:** `int sh4der_tri_area_px_ok(ax, ay, bx, by, cx, cy, SH4DER_GUARD_MIN_AREA2_PX)`.
4. **A grid sent as row strips** (water, ground): for each pair of rows,
   - `sh4der_strip_rows_keep(row0, row1, stride, cols, SH4DER_GUARD_MIN_AREA2_PX, keep)` marks each of the strip's `2 * (cols - 1)` triangles in `keep[]` (screen x, y of each point, `stride` floats apart);
   - then `t = 0` and, while `len = sh4der_strip_run(keep, 2 * (cols - 1), &t, &first)` is above 0, send strip points `first` to `first + len + 1` as one strip, end of strip on the last.
   Draw with culling off: a piece that starts on an odd triangle faces the other way.

## Settings

| Macro | Value | Meaning |
|---|---|---|
| `SH4DER_GUARD_MIN_AREA2` | 1.0e-7 | Twice the area in (x / z, y / z) below which a triangle is dropped: about 0.01 square pixel at 640 x 480 with a 90 degree field, so only a triangle with no area at all |
| `SH4DER_GUARD_MIN_AREA2_PX` | 0.5 | Twice the screen area in square pixels below which a strip triangle is dropped: a hole of under a quarter of a pixel |

## Pitfalls

- A triangle with a point behind the near plane is left to your clipper.
- The header must be 4-byte aligned for the check.
- Fans seen edge-on, such as [Light pools](pool.md) on flat ground, make zero-area triangles. A mesh with a centre band at radius 0, such as the [Screen spotlight](torch.md) boost's first band, has them always. Test every one.
- A grid sent as row strips makes slivers where two rows land on the same screen line: far rows packed at the horizon, and a wave crest that folds a row over the next. Each can be a line across the picture; use the strip runs.

## See also

- The checks sit inside the call orders of [Sparks and tracers](spark.md), [Lightning](bolt.md), [Light pools](pool.md) and [Planar reflection](pl4nar.md).
- [Errata](../errata/README.md), [fault catcher](../methods/fault-catcher.md)
