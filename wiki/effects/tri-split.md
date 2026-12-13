---
title: "Large triangle split"
tags: [effect, tri-split, pvr, ta, triangles, tools]
updated: 2026-12-13
sources: [include/sh4der_tri_split.h, test/tri_split_test.c, demo/meshbench/meshbench_spike.c]
---
# Large triangle split

**What you will learn:** how to cut one triangle that covers much of the screen into smaller triangles that cover exactly the same area, and how to send the pieces.
**For:** a programmer who draws large flat shapes (a floor, a wall, a sky) as a few big triangles and wants to try them as many small ones.

> **In plain words.** The PVR sorts every triangle into the screen's 32 by 32 pixel tiles before it draws. A big triangle lands in a great many tiles at once. Cutting it into pieces gives the PVR more triangles to handle, each in fewer tiles. Which is cheaper depends on the scene, so the routine makes the pieces and your program measures both.

## What it does

Nothing shows on the screen. `sh4der_tri_split_xyz()` takes the three corners of a triangle and a number n, and writes n times n smaller triangles. The pieces' corners lie on a regular grid between the original corners, so they share edges exactly: no gap and no overlap appears between pieces, and their areas add up to the original's.

| n | Pieces | Vertices to send |
|---|---|---|
| 1 | 1 | 3 |
| 2 | 4 | 12 |
| 4 | 16 | 48 |

## How to add it

1. Include `sh4der_tri_split.h`. It needs SH4ZAM and nothing else, so a host test can use it too.
2. Hold the triangle's corners as nine floats: screen x, screen y and 1/w (the depth value you send) for the first corner, then the second, then the third.
3. Call `sh4der_tri_split_xyz(out, abc, n)`. `out` takes `sh4der_tri_split_count(n)` triangles of nine floats each. The call returns the number of pieces, or 0 when n is 0 or above `SH4DER_TRI_SPLIT_MAX`.
4. Send each piece as its own three-vertex strip, with the same header you would use for the whole triangle. Every piece keeps the original's winding, so culling treats it the same.
5. For texture coordinates, pack each corner as (u/w, v/w, 1/w): u and v times that corner's 1/w, in the x, y and z slots. Call `sh4der_tri_split_xyz` on the packed corners with the same n, then `sh4der_tri_split_unpack(uv, packed, count)` gives six floats per piece, u and v for each corner. A lit colour goes the same way, two channels per call: (r/w, g/w, 1/w), then (b/w, a/w, 1/w).

## Settings

| Setting | Value | Meaning |
|---|---|---|
| `SH4DER_TRI_SPLIT_MAX` | 16 | The largest n the routine accepts |
| `SH4DER_TRI_SPLIT_VALUES` | 9 | Floats in one triangle |

## Pitfalls

- Screen x, screen y and 1/w split exactly for any triangle, tilted or not: the PVR interpolates 1/w linearly across the screen, and so does the split. Texture coordinates and colours are not linear across the screen on a triangle seen in perspective. Splitting them with plain linear weights moves the texture and the shading at every new corner; split them through the packing in step 5.
- Splitting adds vertices: n times n pieces send n times n times 3 vertices. Measure the send time and the render time before and after on your own scene.
- Corners far outside the screen are fine for the PVR, but a piece that lies wholly off screen is wasted work. Drop pieces that cannot reach the screen before sending.
