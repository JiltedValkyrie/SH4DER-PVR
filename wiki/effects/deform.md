---
title: "Dented ground [deform]: ground that keeps a dent"
tags: [effect, deform, ground, snow, mud]
updated: 2026-12-06
sources: [include/sh4der_deform.h, test/deform_test.c, README.md "The deform effect (ground that keeps a dent)"]
---
# Dented ground [deform]: ground that keeps a dent

![footprints left in the snow](../images/deform.png)

**What you will learn:** how to let feet and wheels press lasting dents into a ground mesh you already draw, and how to add sharp footprint pictures on top.
**For:** a programmer adding footprints or tyre tracks in snow, mud, sand or ash.

## What it is

The library keeps a grid that records how far each small square of ground has been pressed down, one byte per square. Every frame, your own ground-drawing code asks the grid "how high is the ground here?" for each point of the ground mesh, and moves the point to that height. When a foot or a wheel touches the ground, it presses a bowl-shaped dent into the grid, and a small raised lip (the rim) stands up round the dent. In snow a dent stays for ever; in mud it slowly fills back in.

**What it looks like:** a trail of footprints behind a walker. Each one is a soft hollow with a little ridge round it. If you shade the hollows darker, a low sun seems to fill them with shadow.

## How it works, piece by piece

| Piece | What it does |
|---|---|
| **Pressing a dent (the stamp)** | A foot, the bottom of a capsule-shaped body, or a wheel presses a bowl into the grid. A stamp only ever presses down, so when a foot lifts, its dent stays. |
| **Keeping or closing dents** | With a refill rate of 0, every dent stays (snow). With a refill rate above 0, dents slowly rise and rims sink back (mud). |
| **The window round the camera** | The grid covers only a square of ground round the camera. As the camera moves, the window follows it one whole cell at a time. It wraps round in memory, so nothing is copied when it moves. |
| **Reading the ground** | For each ground vertex you can read its height, a depth from 0 to 1 (use it to darken the vertex), and the slope (use it to build the vertex's normal). |
| **Footprint pictures (prints)** | A list of the last 32 footprints, each drawn as a flat textured rectangle laid on the ground (a decal). This gives sharp prints even on a coarse mesh. The list also works without the grid. |

## Try this first

1. Make the window 160 x 160 cells (`SH4DER_DEFORM_GRID_W`, `SH4DER_DEFORM_GRID_H`), each cell `SH4DER_DEFORM_CELL` 0.25 m wide. That covers 40 m across and needs 25,600 bytes, which you allocate.
2. For snow, leave `refill` at 0, the default.
3. Leave the rim at its defaults: its height is `SH4DER_DEFORM_RIM` 0.25 of the dent's depth, and it ends `SH4DER_DEFORM_RIM_REACH` 1.6 times the stamp's radius from the centre.
4. Leave the footprint list at `SH4DER_DEFORM_PRINTS` 32.

The code is all in one header, [include/sh4der_deform.h](../../include/sh4der_deform.h), with no `.c` file to build. It draws nothing itself: you draw the ground and the prints.

## How to add it

1. At load, allocate `w x h` bytes (any alignment will do) and call `sh4der_deform_init(&d, cells, w, h, cell, floor_y, ceil_y)`. `ceil_y` is the height of the untouched surface, and `floor_y` is the hard bottom that nothing can press below. It returns 0 if an argument is bad. The grid stores each cell's depth as a whole number of steps, where one step is (ceil_y - floor_y) / 128 world units. For mud, set `d.refill` (how many steps per second a dent fills back up) after the call. To change the rim, set `d.rim`.
2. If you want footprint pictures, zero a `sh4der_deform_prints_t` and call `sh4der_deform_prints_reset(&p)`.
3. Every frame, for each thing that presses the ground, call `sh4der_deform_stamp(&d, x, z, bottom_y, radius, amount)`. `bottom_y` is the thing's lowest point, `radius` is how wide it is on the ground, and `amount` (0 to 1) is how fast it sinks in. An `amount` of 1 sinks in at once; 0.25 per frame sinks a foot in about half a second at 30 frames a second.
4. When a foot lands, call `sh4der_deform_prints_add(&p, x, z, dir_x, dir_z)`, where the direction is the way the toe points.
5. Every frame, call `sh4der_deform_recentre(&d, cam_x, cam_z)` so the window follows the camera. For mud, also call `sh4der_deform_refill(&d, dt)`. If you use prints, call `sh4der_deform_prints_tick(&p, dt, life)`.
6. For each ground vertex, set its height with `y = sh4der_deform_height(&d, x, z)`. If you want, call `sh4der_deform_depth(&d, x, z)` (0 to 1) to darken the vertex, and `sh4der_deform_slope(&d, x, z, &sx, &sz)` to get the normal `(-sx, 1, -sz)`.
7. To draw the prints, open the translucent list (the blended polygons, see [display list](../glossary.md)) after the ground. For each print slot, call `sh4der_deform_prints_quad(&p, i, y, half_w, half_l, life, fade, corners)`. If it returns 4, draw the four corners as one triangle strip, in the order heel-left, heel-right, toe-left, toe-right, with your footprint texture and blending on. Lift `y` 1 to 2 cm above the ground, as for a light pool ([pool](pool.md)), so the print does not flicker against the ground in the depth test. Check each triangle with `sh4der_tri_area_ok` ([send checks](guard.md)).

## Settings

| Macro | Value | What it does |
|---|---|---|
| `SH4DER_DEFORM_GRID_W` | 160 | Default window width, in cells |
| `SH4DER_DEFORM_GRID_H` | 160 | Default window depth, in cells |
| `SH4DER_DEFORM_CELL` | 0.25 | Default cell size, in metres |
| `SH4DER_DEFORM_RIM` | 0.25 | Rim height as a share of the dent's depth (0 means no rim) |
| `SH4DER_DEFORM_RIM_REACH` | 1.6 | The rim ends this many stamp radii from the centre |
| `SH4DER_DEFORM_PRINTS` | 32 | How many prints the list keeps; a new one replaces the oldest |
| `SH4DER_DEFORM_LEVEL` | 128 | The byte value of an untouched cell (fixed) |

Mud has no set refill rate. Start at a few steps per second (a step is 1/128 of the height between `floor_y` and `ceil_y`) and tune it by eye.

## Pitfalls

- A dent can be no sharper than the mesh that shows it. On a coarse mesh, draw the footprint pictures as well.
- A dent that leaves the window is lost. Make the window larger than the area the player looks back at.
- Read the height for every ground vertex every frame, after the stamps. Otherwise the mesh shows last frame's dents.
- Something above the surface, or outside the window, presses nothing.

## See also

- [Mist bank [mist]](mist.md) and [rising lights [rise]](rise.md), used with it in the Match Light film (a short demo film of a snowy street at night, `demo/matchlight`)
- [Light pools [pool]](pool.md) (the same rule of lifting a flat picture off the ground)
- [Recommended limits](../limits/recommended-limits.md)
