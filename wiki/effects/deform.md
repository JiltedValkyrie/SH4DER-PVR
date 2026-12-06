---
title: "Dented ground [deform]: ground that keeps a dent"
tags: [effect, deform, ground, snow, mud]
updated: 2026-12-06
sources: [include/sh4der_deform.h, test/deform_test.c, README.md "The deform effect (ground that keeps a dent)"]
---
# Dented ground [deform]: ground that keeps a dent

**What you will learn:** how feet and wheels press lasting dents into a ground mesh you already draw.
**For:** a programmer adding footprints or tyre tracks in snow, mud, sand or ash.

## What it is

A grid stores how deep each small square of ground is pressed, one byte a square. Your ground mesh asks the grid "how high is the ground here?" for each of its points every frame. Feet and wheels press bowls into the grid, and a small raised lip (the rim) stands up round each one. Snow keeps a dent for ever; mud slowly closes it.

**What it looks like:** a trail of footprints behind a walker, each a soft hollow with a little ridge round it. Shade the hollows darker and a low sun fills them with shadow.

## The parts

| Part | What it does |
|---|---|
| **Stamp** | A foot, a capsule's bottom or a wheel presses a bowl. It only presses down, so a lifted foot leaves its dent. |
| **Keep or close** | Refill 0 keeps every dent (snow). A refill rate above 0 lets dents rise and rims sink back (mud). |
| **Window** | The grid covers a square round the camera and follows it in whole cells, wrapping round with no copy. |
| **Read** | Height for each ground vertex, depth 0 to 1 to darken it, and slope for its normal. |
| **Prints** | A list of the last 32 footprints as decal quads, for sharp prints on a coarse mesh. It also works without the grid. |

## Try this first

1. Window: 160 x 160 cells (`SH4DER_DEFORM_GRID_W`, `SH4DER_DEFORM_GRID_H`) at `SH4DER_DEFORM_CELL` 0.25 m: 40 m across, 25,600 bytes for you to allocate.
2. Snow: leave `refill` at 0, the default.
3. Rim: `SH4DER_DEFORM_RIM` 0.25 of the dent's depth, out to `SH4DER_DEFORM_RIM_REACH` 1.6 stamp radii.
4. Prints: the list keeps `SH4DER_DEFORM_PRINTS` 32.

Header: [include/sh4der_deform.h](../../include/sh4der_deform.h). Header only; it draws nothing itself.

## How to add it

1. At load: allocate `w x h` bytes (any alignment) and call `sh4der_deform_init(&d, cells, w, h, cell, floor_y, ceil_y)`. `ceil_y` is the untouched surface, `floor_y` the hard bottom nothing presses below. It returns 0 for a bad argument. For mud, set `d.refill` (steps a second) after it; to change the rim, set `d.rim`.
2. For prints: zero a `sh4der_deform_prints_t` and call `sh4der_deform_prints_reset(&p)`.
3. Once a frame, for each thing that presses: `sh4der_deform_stamp(&d, x, z, bottom_y, radius, amount)`. `bottom_y` is its lowest point, `radius` its size on the ground, `amount` 0 to 1 how fast it sinks in (1 at once; 0.25 a frame sinks a foot in about half a second at 30 frames a second).
4. When a foot lands: `sh4der_deform_prints_add(&p, x, z, dir_x, dir_z)`, the direction the toe points.
5. Once a frame: `sh4der_deform_recentre(&d, cam_x, cam_z)`; for mud, `sh4der_deform_refill(&d, dt)`; for prints, `sh4der_deform_prints_tick(&p, dt, life)`.
6. For each ground vertex: `y = sh4der_deform_height(&d, x, z)`. Optional: `sh4der_deform_depth(&d, x, z)` (0 to 1) to darken it, `sh4der_deform_slope(&d, x, z, &sx, &sz)` for the normal `(-sx, 1, -sz)`.
7. In the translucent list after the ground, for each print slot: `sh4der_deform_prints_quad(&p, i, y, half_w, half_l, life, fade, corners)`. A 4 means draw the four corners as a strip (heel-left, heel-right, toe-left, toe-right) with your footprint texture, blended; lift `y` 1 to 2 cm off the ground. Test each triangle with `sh4der_tri_area_ok` ([send checks](guard.md)).

## Settings

| Macro | Value | What it does |
|---|---|---|
| `SH4DER_DEFORM_GRID_W` | 160 | Default window width, cells |
| `SH4DER_DEFORM_GRID_H` | 160 | Default window depth, cells |
| `SH4DER_DEFORM_CELL` | 0.25 | Default cell size, metres |
| `SH4DER_DEFORM_RIM` | 0.25 | Rim height as a share of the dent's depth (0 = no rim) |
| `SH4DER_DEFORM_RIM_REACH` | 1.6 | The rim ends this many stamp radii from the centre |
| `SH4DER_DEFORM_PRINTS` | 32 | Prints the decal list keeps; the oldest is replaced |
| `SH4DER_DEFORM_LEVEL` | 128 | Cell value of the untouched surface (fixed) |

Mud has no set refill rate: start at a few steps a second and tune by eye.

## Pitfalls

- A dent is no sharper than the mesh that shows it. On a coarse mesh, draw the print decals.
- A dent that leaves the window is gone. Make the window larger than what the player looks back at.
- Read the height for every ground vertex every frame, after the stamps, or the mesh lags a frame.
- A source above the surface, or outside the window, presses nothing.

## See also

- [Mist bank [mist]](mist.md) and [rising lights [rise]](rise.md), used with it in the Match Light film
- [Light pools [pool]](pool.md) (the same lift-off-the-ground rule for decals)
- [Recommended limits](../limits/recommended-limits.md)
