---
title: "Corner darkening [ao] (small-scale occlusion)"
tags: [effect, ao, crease, screen]
updated: 2026-12-06
sources: [include/sh4der_ao.h, README.md "The ao effect"]
---
# Corner darkening [ao]: small-scale occlusion

**What you will learn:** two cheap ways to darken creases and contact spots so shapes look solid.
**For:** a programmer whose models look flat, with no dark line where a wall meets a floor.

## What it is

Ambient occlusion is the soft darkening in corners, creases and where an object meets the floor: less of the room's light reaches those spots. The PVR cannot read back depth or normals, so there is no screen-space AO. This header gives two stand-ins with no rays at all.

**What it looks like:** the line where a wall stands on a floor goes darker, inside corners look deeper, and objects look like they sit on the ground instead of floating.

## The two variants

| Variant | What it does | When it runs |
|---|---|---|
| **Crease** (start here) | Darkens a vertex by how sharply its faces fold inward (a wall on a floor, an inside corner). The factor is multiplied into the vertex colour. | At bake or load time. Nothing at run time. |
| **Screen cavity** | Reads a small grey (luma) grid of the frame on screen. A texel brighter than the texels above it is darkened. The result is a multiply map drawn over the frame. | Every frame, one frame behind. A cue, not true AO: it cannot tell a crease from an edge painted in the texture. |

## Try this first

1. For each vertex, add up `sh4der_ao_edge_concave(...)` over its edges (each edge once).
2. Multiply the vertex colour by `sh4der_ao_crease_factor(sum)`.
3. Leave `SH4DER_AO_CREASE_K` at 0.5: a vertex in a full crease keeps half its colour.

Header: [include/sh4der_ao.h](../../include/sh4der_ao.h).

## How to add it

### Crease

1. For each edge of a vertex: `sh4der_ao_edge_concave(n1, p, e, o)`.
   - `n1`: the unit normal of face 1 (the face the other one rises from).
   - `p`: a point on the edge; `e`: the edge's unit direction.
   - `o`: a vertex of face 2 that is not on the edge.
   - Returns 0 for flat or convex, up to 1 for a right-angle wall on a floor.
2. Sum those amounts per vertex, then `sh4der_ao_crease_factor(concave_sum)` gives `1 - K x sat(sum / FULL)`.
3. Multiply it into the baked vertex colour. Do this once at bake time.

### Screen cavity

1. Each frame, read the frame on screen through the [frame read](frame.md) (`sh4der_frame_read`, RGB565) into a `SH4DER_AO_SCR_GRID_X` x `SH4DER_AO_SCR_GRID_Y` grid (the grid the [look](look.md) reads), row 0 at the top. Make each sample a luma byte 0..255: `(77 x red + 150 x green + 29 x blue) >> 8`, where red is the 5-bit value x 8, green the 6-bit value x 4 and blue the 5-bit value x 8. Do not use `sh4der_look_luma565` for this: it is the same sum `>> 10`, a bin 0..62.
2. `sh4der_ao_grid(luma, w, h, out)` writes one multiply (0..1) a texel into `out` (w x h floats). The top row and the side columns stay 1.
3. Turn each into a texel with `sh4der_ao_texel565(m)` (RGB565; 0xffff means no change), upload the small texture and draw it full screen as a multiply layer.
4. For one texel by hand: `sh4der_ao_screen(centre, above)`, where `above` is the mean of the three texels above it (up-left, up, up-right), the middle one counted twice, as `sh4der_ao_grid` does.

## Settings

From `include/sh4der_ao.h` and README "Ao tuning":

| Macro | Value | What it does |
|---|---|---|
| `SH4DER_AO_CREASE_K` | 0.5 | Vertex factor at a full concave crease is 1 - this |
| `SH4DER_AO_CREASE_FULL` | 2.0 | Sum of concave amounts that counts as full (two right-angle edges) |
| `SH4DER_AO_SCR_GRID_X` | 80 | Screen grid across |
| `SH4DER_AO_SCR_GRID_Y` | 60 | Screen grid down |
| `SH4DER_AO_SCR_K` | 0.5 | Multiply at full cavity is 1 - this |
| `SH4DER_AO_SCR_ENGAGE` | 0.2 | Brighter-than-above ratio below which nothing is darkened |
| `SH4DER_AO_SCR_FULL` | 0.6 | Ratio (centre - above) / centre at full cavity |
| `SH4DER_AO_SCR_FLOOR` | 4.0 | Luma added to both sides before the ratio, so black is safe |

## Pitfalls

- **The screen term is one frame behind.** A fast camera turn smears it for a frame.
- **Black needs the floor.** Without `SH4DER_AO_SCR_FLOOR` a black texel divides by zero in the screen ratio; the floor keeps it defined.
- **The screen cue cannot tell texture from shape.** A bright stripe painted under a dark one gets darkened too.
- **Bake the crease, do not run it a frame.** It is meant to live in the vertex colour.

## See also

- [Baked corner shading [aobake]](aobake.md): real ray-cast occlusion against boxes, spheres and a floor, at load.
- [Baked occlusion over a triangle mesh [aomesh]](aomesh.md): ray-cast occlusion over a triangle mesh, at load.
- [Frame read](frame.md), [Exposure and grade](look.md).
