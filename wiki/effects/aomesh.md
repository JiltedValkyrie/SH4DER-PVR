---
title: "Baked occlusion over a triangle mesh [aomesh]"
tags: [effect, ao, bake, mesh, load]
updated: 2026-12-06
sources: [include/sh4der_aomesh.h, test/aomesh_test.c, demo/psm/psm_ao.h, README.md "The aomesh effect"]
---
# Baked occlusion over a triangle mesh [aomesh]

**What you will learn:** how to bake one shading byte a vertex for scenery made of triangles, plus a byte grid for the ground, once at load on the console.
**For:** a programmer with static triangle scenery (a walled street, a room) who wants contact shadows in the vertex colour.

## What it is

For each vertex the bake casts 12 rays over the half-sphere above it. Each ray is tested against the nearby triangles of your mesh (found quickly through a grid of 2 m cells). A close hit takes away more light than a far one. The vertex gets one byte: 255 open, 0 closed. A flat floor at y = 0 also counts as an occluder for the vertices.

A ground that moves with the camera has no fixed vertices, so the bake can also fill a grid of bytes over the ground (one byte a 0.5 m cell), which you read by world x and z.

**What it looks like:** the foot of every wall darkens, inside corners deepen, and the ground darkens next to walls and props.

## The two outputs

| Output | What it gives | Read it with |
|---|---|---|
| **Vertex bytes** | One byte a vertex of the mesh. | `vert_out[i]` |
| **Ground grid** (optional) | One byte a ground cell over a rectangle plus a margin, normal up. | `sh4der_aomesh_ground(&grid, x, z)` (255 outside the grid) |

## Try this first

1. Fill a `sh4der_aomesh_tris_t` with your static mesh.
2. `sh4der_aomesh_need(&mesh, &rect, &need)`, allocate what it asks for.
3. `sh4der_aomesh_bake(...)` at load with a tick for your watchdog.
4. Each frame: ambient x `vert_out[i] / 255`, and ambient x `sh4der_aomesh_ground(&grid, x, z) / 255` for the ground.

Leave every `SH4DER_AOMESH_*` macro at its default.

Header: [include/sh4der_aomesh.h](../../include/sh4der_aomesh.h).

## How to add it

1. At load, fill the mesh: `sh4der_aomesh_tris_t mesh = { pos, stride, idx, ntri };`
   - `pos`: vertex positions; vertex v is at `pos + v * stride` (x, y, z). `stride` in floats, at least 3 (3 packed, 4 padded).
   - `idx`: `uint16_t [ntri][3]`; `ntri` at most 65,536.
   - Only the static part: leave movers out.
2. The ground rectangle, if you want a grid: `sh4der_aomesh_rect_t rect = { x0, z0, x1, z1 };` (world x and z). Pass NULL for vertex bytes only.
3. `sh4der_aomesh_need(&mesh, &rect_or_NULL, &need)` fills a `sh4der_aomesh_need_t` with entry counts. Returns 0 if the mesh is unusable. Allocate:
   - `need.box` entries of `float[6]` (24 bytes a triangle),
   - `need.cell` `uint32_t`,
   - `need.list` `uint16_t`,
   - `need.grid` bytes (0 when there is no grid).
   Put the pointers in a `sh4der_aomesh_work_t work = { box, cell, list, grid };`.
4. `sh4der_aomesh_bake(&mesh, nrm, nstride, nvert, &rect_or_NULL, &need, &work, vert_out, &grid, &stats, tick)`:
   - `nrm`: unit normals, `nstride` floats apart (at least 3); `nvert` vertices.
   - `&need`: what you allocated (the same struct `sh4der_aomesh_need` filled).
   - `vert_out`: `nvert` bytes you own.
   - `grid`: a `sh4der_aomesh_grid_t` the bake fills (origin, size, and `g` pointing at your grid bytes).
   - `stats`: a `sh4der_aomesh_stats_t` for counts, or NULL.
   - `tick`: called every 256 vertices and every 8 ground rows, or NULL.
   - Returns 1 when baked. Returns 0 and changes nothing when a buffer is too small, a pointer is NULL or the mesh is unusable.
5. Free `box`, `cell` and `list` after the bake. Keep `vert_out` and the grid bytes.
6. Each frame, multiply the ambient light by the byte (through a table, so [Corner darkening look [aolook]](aolook.md) can bend it).

## Settings

From `include/sh4der_aomesh.h` and README "Aomesh tuning" (start values):

| Macro | Value | What it does |
|---|---|---|
| `SH4DER_AOMESH_RAYS` | 12 | Rays a vertex, a golden-ratio spiral, cosine weighted |
| `SH4DER_AOMESH_REACH` | 1.6 | Metres a ray looks for an occluder |
| `SH4DER_AOMESH_PUSH` | 0.03 | Metres a ray starts off its surface |
| `SH4DER_AOMESH_CELL` | 2.0 | Metres: the triangles' grid; must not be under the reach |
| `SH4DER_AOMESH_GCELL` | 0.5 | Metres: the ground grid's cell |
| `SH4DER_AOMESH_MARGIN` | 8.0 | Metres the ground grid goes past the rectangle |
| `SH4DER_AOMESH_GMAX` | 65536 (256 x 256) | The most cells of the ground grid |

## Pitfalls

- **Bake once at load, never a frame.** Pass only the static mesh; movers stay open (255).
- **Keep `SH4DER_AOMESH_CELL` at least `SH4DER_AOMESH_REACH`.** The header refuses to compile otherwise where it can, and the bake returns 0.
- **The floor is y = 0.** It darkens the vertices but never the ground grid. A floor at another height must be in the mesh.
- **A zero normal is open (255), not an error.** If nothing darkens, check that your normals were made.
- **No grid without a good rectangle.** NULL, `x1 <= x0`, `z1 <= z0` or more than `SH4DER_AOMESH_GMAX` cells gives no grid, and `sh4der_aomesh_ground` returns 255 everywhere.
- **Indices and positions are not checked.** An index past the vertex count reads past your array.
- **The two host maths paths can differ on a few bytes** (SH4ZAM's software back end and plain C).- **It is a multiply on ambient light, not physical light.**

## See also

- [Baked corner shading [aobake]](aobake.md): the bake against exact boxes, spheres and a floor, and the host bake tool.
- [Corner darkening [ao]](ao.md): crease darkening and a screen cavity cue, no rays.
- [Corner darkening look [aolook]](aolook.md): make the bytes read more strongly.
- [A ray against a triangle [raytri]](raytri.md): the ray test inside the bake.
- [Static lights](../methods/static-lights.md).
