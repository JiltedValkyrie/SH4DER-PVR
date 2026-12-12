---
title: "Ambient Occlusion: Crease and Screen-Space"
tags: [effect, ao, crease, screen]
updated: 2026-12-06
sources: [include/sh4der_ao.h, wiki/reference.md "The ao effect"]
---
# Ambient Occlusion: Crease and Screen-Space

![A room in clay shading, without occlusion on the left and with baked corner darkening on the right](../images/ao.png)

**What you will learn:** two cheap ways to darken creases and the spots where objects touch, so shapes look solid.
**For:** a programmer whose models look flat, with no dark line where a wall meets a floor.

## What it is

In real life, corners, creases and the spot where an object meets the floor are a little darker than open surfaces, because less of the room's light can reach them. Graphics programmers call this ambient occlusion (AO).

On a modern PC this is often worked out each frame from the depth and the surface directions of every pixel. The Dreamcast's graphics chip (the PVR, see the [glossary](../glossary.md)) cannot hand those back to the program, so that method is not possible. This header (`include/sh4der_ao.h`) gives two cheap stand-ins instead. Neither of them casts rays.

**What it looks like:** the line where a wall stands on a floor goes darker, inside corners look deeper, and objects look like they sit on the ground instead of floating.

## The two ways

| Way | What it does | When it runs |
|---|---|---|
| **Crease darkening** (start here) | Darkens each vertex by how sharply the faces around it fold inward, as at a wall standing on a floor or an inside corner. You multiply the result into the vertex colour. | Once, when you bake or load the model. It costs nothing while the game runs. |
| **Screen cavity** | Takes a small grid of brightness values (luma) from the picture on screen. A grid square that is brighter than the squares above it is darkened. The result is a small texture you draw over the whole picture, multiplying it. | Every frame, using the previous frame's picture. It is only a hint, not true AO: it cannot tell a real crease from a dark line painted in a texture. |

## Try this first

1. For each vertex, add up `sh4der_ao_edge_concave(...)` over the edges that meet at it, counting each edge once.
2. Multiply the vertex colour by `sh4der_ao_crease_factor(sum)`.
3. Leave `SH4DER_AO_CREASE_K` at 0.5. A vertex in a full crease then keeps half its colour.

Header: [include/sh4der_ao.h](../../include/sh4der_ao.h).

## How to add it

### Crease darkening

1. For each edge that meets at a vertex, call `sh4der_ao_edge_concave(n1, p, e, o)`. Its arguments:
   - `n1`: the unit normal of face 1. A normal is the direction a face points; face 1 is the face the other one rises from, such as the floor under a wall.
   - `p`: any point on the shared edge.
   - `e`: the edge's direction, as a unit vector.
   - `o`: a corner of face 2 that is not on the edge.
   - It returns 0 when the two faces are flat or fold outward, and up to 1 for a wall at a right angle to a floor.
2. Add up those amounts for each vertex. `sh4der_ao_crease_factor(concave_sum)` then gives `1 - K x sat(sum / FULL)`, where `sat` clamps a value to the range 0 to 1, `K` is `SH4DER_AO_CREASE_K` and `FULL` is `SH4DER_AO_CREASE_FULL`.
3. Multiply that factor into the vertex colour you store with the model. Do this once, when you bake the model.

### Screen cavity

1. Each frame, read the picture on screen with the [frame read](frame.md) (`sh4der_frame_read`, which gives RGB565 colours, that is 5 bits of red, 6 of green and 5 of blue). Read it into a grid of `SH4DER_AO_SCR_GRID_X` by `SH4DER_AO_SCR_GRID_Y` points, the same grid the [exposure and grade](look.md) effect reads, with row 0 at the top. Turn each colour into a brightness byte from 0 to 250 with `(77 x red + 150 x green + 29 x blue) >> 8`. Here red is the 5-bit value times 8, green the 6-bit value times 4 and blue the 5-bit value times 8, so the largest result is 250. Do not use `sh4der_look_luma565` for this: it is the same sum shifted by 10 instead of 8, which gives a bin number from 0 to 62, not a byte. (A bin is one slot of the brightness histogram the exposure effect counts: each slot covers a range of brightness.)
2. Call `sh4der_ao_grid(luma, w, h, out)`. It writes one multiply value from 0 to 1 for each grid square into `out`, an array of w x h floats. The top row and the left and right columns always stay at 1.
3. Turn each value into a texture pixel with `sh4der_ao_texel565(m)` (an RGB565 value; 0xffff means no change). Upload this small texture and draw it over the whole screen as a layer that multiplies the picture under it.
4. To work out one grid square by hand, call `sh4der_ao_screen(centre, above)`. Here `above` is the average of the three squares above it (up-left, straight up and up-right), with the middle one counted twice, which is what `sh4der_ao_grid` does.

## Settings

These are the values in `include/sh4der_ao.h` and in the README's "Ao tuning" table.

| Macro | Value | What it does |
|---|---|---|
| `SH4DER_AO_CREASE_K` | 0.5 | At a full inward crease, the vertex colour is multiplied by 1 minus this |
| `SH4DER_AO_CREASE_FULL` | 2.0 | The total of the inward-fold amounts that counts as a full crease (two right-angle edges) |
| `SH4DER_AO_SCR_GRID_X` | 80 | Grid points across the screen |
| `SH4DER_AO_SCR_GRID_Y` | 60 | Grid points down the screen |
| `SH4DER_AO_SCR_K` | 0.5 | At a full cavity, the picture is multiplied by 1 minus this |
| `SH4DER_AO_SCR_ENGAGE` | 0.2 | How much brighter than the squares above a square must be before anything is darkened |
| `SH4DER_AO_SCR_FULL` | 0.6 | The ratio (centre - above) / centre at which the darkening is full |
| `SH4DER_AO_SCR_FLOOR` | 4.0 | A small brightness added to both sides before the ratio is taken, so pure black does not cause a divide by zero |

## Pitfalls

- **The screen cavity is one frame late.** It is made from the previous frame, so a fast camera turn smears it for one frame.
- **Black needs the floor value.** Without `SH4DER_AO_SCR_FLOOR`, a black grid square would divide by zero in the screen ratio. The floor keeps the result defined.
- **The screen cavity cannot tell a texture from a shape.** A bright stripe painted under a dark one gets darkened too.
- **Bake the crease darkening; do not run it every frame.** It is meant to be stored in the vertex colour.

## See also

- [Baked Ambient Occlusion: Boxes, Spheres and Ground](aobake.md): real occlusion found by casting rays against boxes, spheres and a floor, at load.
- [Baked Ambient Occlusion: Triangle Mesh](aomesh.md): occlusion found by casting rays against your triangle mesh, at load.
- [Frame read](frame.md), [Exposure and grade](look.md).
