---
title: "Baked Ambient Occlusion: Triangle Mesh"
tags: [effect, ao, bake, mesh, load]
updated: 2026-12-06
sources: [include/sh4der_aomesh.h, test/aomesh_test.c, demo/psm/psm_ao.h, wiki/reference.md "The aomesh effect"]
---
# Baked Ambient Occlusion: Triangle Mesh

**What you will learn:** how to work out one shading byte for each vertex of scenery made of triangles, plus a grid of bytes for the ground, once while the level loads on the console.
**For:** a programmer with scenery made of triangles that does not move (a walled street, a room), who wants soft contact shadows in the vertex colours.

## What it is

Corners, and the ground next to walls, are darker in real life because less light reaches them. This is called ambient occlusion. This helper (`include/sh4der_aomesh.h`) works it out once at load, which is called baking.

For each vertex, the bake sends 12 rays out over the half of the sky above the surface. Each ray is tested against the nearby triangles of your mesh. To find those quickly, the bake first sorts the triangles into a grid of 2 m squares. A hit close to the vertex takes away more light than a far one. Each vertex ends up with one byte: 255 means fully open, 0 means fully closed in. A flat floor at height y = 0 also blocks rays for the vertices.

Some games draw the ground as a mesh that moves with the camera, so the ground has no fixed vertices to store bytes in. For that case the bake can also fill a grid of bytes laid over the ground, one byte for each 0.5 m square, which you look up by world x and z.

**What it looks like:** the foot of every wall darkens, inside corners look deeper, and the ground darkens next to walls and props.

## What the bake gives you

| Output | What it is | How to read it |
|---|---|---|
| **Vertex bytes** | One byte for each vertex of the mesh. | `vert_out[i]` |
| **Ground grid** (optional) | One byte for each square of ground, over a rectangle you choose plus a margin, for ground that faces straight up. | `sh4der_aomesh_ground(&grid, x, z)` (it returns 255 outside the grid) |

## Try this first

1. Fill in a `sh4der_aomesh_tris_t` with your mesh, leaving out anything that moves.
2. Call `sh4der_aomesh_need(&mesh, &rect, &need)` and allocate the memory it asks for.
3. Call `sh4der_aomesh_bake(...)` at load, with a tick function that keeps your watchdog timer quiet.
4. Every frame, multiply the ambient light (the soft, shadowless light from all around) by `vert_out[i] / 255` for each vertex, and by `sh4der_aomesh_ground(&grid, x, z) / 255` for the ground.

Leave every `SH4DER_AOMESH_*` macro at its default.

Header: [include/sh4der_aomesh.h](../../include/sh4der_aomesh.h).

## How to add it

1. At load, describe the mesh: `sh4der_aomesh_tris_t mesh = { pos, stride, idx, ntri };`
   - `pos`: the vertex positions. Vertex v's x, y and z are at `pos + v * stride`. `stride` counts floats and must be at least 3 (3 when the positions are packed tightly, 4 when each has a padding float).
   - `idx`: the triangles, as a `uint16_t [ntri][3]` array of vertex numbers. `ntri` can be at most 65,536.
   - Give it only the parts that never move.
2. If you want a ground grid, give the ground rectangle in world x and z: `sh4der_aomesh_rect_t rect = { x0, z0, x1, z1 };`. Pass NULL instead if you only want vertex bytes.
3. Call `sh4der_aomesh_need(&mesh, &rect_or_NULL, &need)`. It fills a `sh4der_aomesh_need_t` with how many entries each buffer needs, and returns 0 if the mesh cannot be used. Then allocate:
   - `need.box` entries of `float[6]` (24 bytes for each triangle),
   - `need.cell` entries of `uint32_t`,
   - `need.list` entries of `uint16_t`,
   - `need.grid` bytes (0 when there is no grid).
   Put the four pointers in a `sh4der_aomesh_work_t work = { box, cell, list, grid };`.
4. Call `sh4der_aomesh_bake(&mesh, nrm, nstride, nvert, &rect_or_NULL, &need, &work, vert_out, &grid, &stats, tick)`. Its arguments:
   - `nrm`: the unit normals (the direction each surface faces), `nstride` floats apart (at least 3), for `nvert` vertices.
   - `&need`: the same struct that `sh4der_aomesh_need` filled, so the bake knows what you allocated.
   - `vert_out`: an array of `nvert` bytes that you own; the bake writes the vertex bytes here.
   - `grid`: a `sh4der_aomesh_grid_t` that the bake fills in: the grid's corner, its size, and `g`, which points at your grid bytes.
   - `stats`: a `sh4der_aomesh_stats_t` that receives counts of the work done, or NULL.
   - `tick`: a function the bake calls every 256 vertices and every 8 rows of ground, or NULL.
   - It returns 1 when the bake is done. It returns 0, and changes nothing, when a buffer is too small, a pointer is NULL or the mesh cannot be used.
5. After the bake, free `box`, `cell` and `list`. Keep `vert_out` and the grid bytes.
6. Every frame, multiply the ambient light by the byte. Do this through a table, so that [Ambient Occlusion Contrast Curve](aolook.md) can bend the values.

## Settings

These are the starting values in `include/sh4der_aomesh.h` and in the README's "Aomesh tuning" table.

| Macro | Value | What it does |
|---|---|---|
| `SH4DER_AOMESH_RAYS` | 12 | Rays for each vertex, spread on a golden-ratio spiral and weighted toward straight up (cosine weighted) |
| `SH4DER_AOMESH_REACH` | 1.6 | How far, in metres, a ray looks for something that blocks it |
| `SH4DER_AOMESH_PUSH` | 0.03 | How far off its surface, in metres, a ray starts, so it does not hit its own surface |
| `SH4DER_AOMESH_CELL` | 2.0 | The size, in metres, of the squares the triangles are sorted into; it must not be smaller than the reach |
| `SH4DER_AOMESH_GCELL` | 0.5 | The size, in metres, of one square of the ground grid |
| `SH4DER_AOMESH_MARGIN` | 8.0 | How far, in metres, the ground grid reaches past your rectangle |
| `SH4DER_AOMESH_GMAX` | 65536 (256 x 256) | The largest number of squares the ground grid can have |

## Pitfalls

- **Bake once at load, never every frame.** Give the bake only the parts that never move; moving objects stay fully open (255).
- **Keep `SH4DER_AOMESH_CELL` at least as large as `SH4DER_AOMESH_REACH`.** Where it can, the header refuses to compile otherwise, and the bake returns 0.
- **The floor is at y = 0.** It darkens the vertices but never the ground grid. A floor at any other height must be part of the mesh.
- **A zero normal counts as open (255), not as an error.** If nothing darkens, check that your normals were actually made.
- **No grid without a good rectangle.** If the rectangle is NULL, if `x1 <= x0` or `z1 <= z0`, or if it would need more than `SH4DER_AOMESH_GMAX` squares, there is no grid, and `sh4der_aomesh_ground` returns 255 everywhere.
- **Vertex numbers and positions are not checked.** A vertex number past the end of your array makes the bake read past it.
- **The two ways of running the maths on a PC can differ in a few bytes.** One way uses the software version of SH4ZAM (the maths library every effect calls, which also runs on a PC), and the other uses plain C.
- **It is a multiply on the ambient light, not a physical model of light.**

## See also

- [Baked Ambient Occlusion: Boxes, Spheres and Ground](aobake.md): the bake against simple boxes, spheres and a floor, and the bake tool that runs on your PC.
- [Ambient Occlusion: Crease and Screen-Space](ao.md): crease darkening and a screen cavity hint, with no rays.
- [Ambient Occlusion Contrast Curve](aolook.md): make the bytes easier to see.
- [A ray against a triangle [raytri]](raytri.md): the ray test inside the bake.
- [Static lights](../methods/static-lights.md): why a bake like this one is made once and kept, as long as the light does not move.
