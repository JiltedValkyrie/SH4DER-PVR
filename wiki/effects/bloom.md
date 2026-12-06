---
title: "Mesh bloom [bloom]"
tags: [effect, bloom, glow, halo]
updated: 2026-12-06
sources: [include/sh4der_bloom.h, src/sh4der_bloom.c, README.md "The bloom effect"]
---
# Mesh bloom [bloom]

**What you will learn:** how to put a soft glow round a blade, a lamp or the sun without reading the picture back from the screen.
**For:** a programmer who wants a cheap halo, sun disc or lens-flare ghost.

## What it is

Mesh bloom is a soft halo of light round one bright thing. It is built from a few flat shapes. Each vertex has a **level**: a number, usually from 0 (no light) to 1 (full light), that its colour is worked out from. The vertices are bright in the middle and have a level of 0 at the edge. The Dreamcast's graphics chip (the PVR, see the [glossary](../glossary.md#the-machine)) blends the colour smoothly between vertices, so the edge fades out. The shapes are added on top of the picture (additive blending), so they look like light.

Nothing is read back from the screen and no texture is used. The library only does the maths: where the vertices go, and how bright each one is. You choose how to draw them.

For a glow over the whole screen, use [screen bloom](glow.md) instead.

**What it looks like:** a blade that seems to light the air round it, with a bright flare at its tip when it points at you; or a lamp or a sun with a soft round halo.

## The variants

| Variant | What it makes | Calls |
|---|---|---|
| **Blade bloom** | A ribbon along the blade that always faces the camera (3 rows by 5 columns of vertices), plus a disc at the tip: 24 vertices and 24 triangles. It follows the [blade effect](blade.md): its glowing tubes, its pulse, and the bright knot where the blocker (a shape that moves along the blade and cuts its glow) passes. | `sh4der_bloom_blade`, `sh4der_bloom_argb`; the triangle index table `sh4der_bloom_tris` |
| **Disc** | One soft disc facing the eye: a centre vertex and a ring of rim vertices at level 0. | `sh4der_bloom_disc` (8 rim vertices), `sh4der_bloom_disc_n` (3 to 24) |
| **Feathered disc** | A disc with a solid middle and a soft band round its edge. | `sh4der_bloom_disc_feather`, `sh4der_bloom_disc_feather_tris` |
| **Rings** | A round glow where you set the brightness of each ring: a sun with a halo, a lamp, a lens-flare ghost. | `sh4der_bloom_rings`, `sh4der_bloom_rings_tris` |

## Try this first

For a lamp's halo:

1. Choose one radius and one level for each ring. The radius grows outward, and the level falls to 0 at the outer ring. The lamp demo (`demo/psm/ao/ao4_lamp.h`) works them out from its halo radius and peak brightness, with 8 rings of 16 segments.
2. Call `sh4der_bloom_rings(xyz, level, centre, eye, peak, radius, ring_level, rings, segments);`. The `xyz` and `level` arrays need 1 + rings x segments entries.
3. Once, build the triangle indices: `n = sh4der_bloom_rings_tris(rings, segments, tris);`.
4. Turn each level into a colour (the lamp's colour times the level), transform the positions with your own matrix, and draw the triangles with no texture. Use additive blending (source alpha / one), with the depth test on and depth writing off.

For a blade, use the defaults (`sh4der_bloom_params_default`) and follow "Glow round a blade" below.

Header: [include/sh4der_bloom.h](../../include/sh4der_bloom.h).

## How to add it

### Glow round a blade

1. At load: `sh4der_bloom_params_default(&bp)`, or `sh4der_bloom_params_max(&bp)` for the strong look. `sh4der_bloom_params_valid(&bp)` returns 1 when the settings will be accepted.
2. Every frame, after `sh4der_blade_prepare` (see [glowing tubes](blade.md)): `sh4der_bloom_blade(&mesh, &bp, &blade_params, &blade_frame, eye);`. `eye` is the camera's position in the blade's own space. On bad settings it returns 0 and sets every level to 0.
3. `sh4der_bloom_argb(&mesh, edge, core, a, out, out_stride);` turns the levels into packed colours on a ramp from the `edge` colour to the `core` colour. `out_stride` is the distance in bytes between one colour and the next.
4. Draw `SH4DER_BLOOM_TRIS` triangles, using the indices in `sh4der_bloom_tris`, over the positions in `mesh.xyz`. Those positions are in the blade's space, so transform them with the blade's matrix. Draw them after the blade: additive, depth tested, with no depth write.

### A disc or a ring glow

- `sh4der_bloom_disc(xyz, level, centre, radius, eye, peak)`: `xyz[0]` is the centre, at level `peak`, followed by `SH4DER_BLOOM_RIM` rim vertices at level 0. Triangle k uses vertices (0, k, k + 1).
- `sh4der_bloom_disc_n(..., peak, rim)`: the same with `rim` rim vertices. Below 3 it writes nothing; above `SH4DER_BLOOM_DISC_MAX` it is lowered to that maximum. 16 looks round.
- `sh4der_bloom_disc_feather(xyz, level, centre, radius, feather, eye, peak, rim)`: `feather` runs from 0 (a hard edge) to 1 (soft all the way from the centre). It writes 1 + 2 x rim vertices; get the triangles from `sh4der_bloom_disc_feather_tris(rim, tris)`.
- `sh4der_bloom_rings(xyz, level, centre, eye, peak, radius, ring_level, rings, seg)`: more rings than `SH4DER_BLOOM_RINGS_MAX`, or more segments than `SH4DER_BLOOM_DISC_MAX`, are lowered to those maximums. Fewer than 1 ring or fewer than 3 segments writes nothing. The rings do not have to be evenly spaced. Get the triangles from `sh4der_bloom_rings_tris(rings, seg, tris)`, which returns how many there are.

Every shape faces `eye`. Draw them all with the same settings: additive, depth tested, no depth write.

## Settings

Defaults from the header (README "Bloom tuning"):

| Macro | Value | What it does |
|---|---|---|
| `SH4DER_BLOOM_ROWS` / `_COLS` | 3 / 5 | Rows and columns of the ribbon's vertex grid |
| `SH4DER_BLOOM_RIM` | 8 | Rim vertices of the disc at the tip |
| `SH4DER_BLOOM_DISC_MAX` | 24 | Most rim vertices one disc can have |
| `SH4DER_BLOOM_RINGS_MAX` | 8 | Most rings one ring glow can have |
| `SH4DER_BLOOM_X0` | -0.065 | Where the ribbon starts along the blade |
| `SH4DER_BLOOM_X1` | 0.35 | The blade's tip (the centre of the tip disc) |
| `SH4DER_BLOOM_TAIL` | 0.10 | How far the ribbon runs past the tip |
| `SH4DER_BLOOM_HALF_WIDTH` | 0.0875 | Half the ribbon's width |
| `SH4DER_BLOOM_INNER` | 0.012 | Full level within this distance of the middle line |
| `SH4DER_BLOOM_ROOT` / `_TIP` | 0.0 / 0.90 | Ribbon level at the root and at the tip |
| `SH4DER_BLOOM_TUBE_FLOOR` | 0.5 | How much ribbon glow is left where no tube is near |
| `SH4DER_BLOOM_BOOST` / `_BOOST_REACH` | 0.4 / 0.10 | The bright knot where the blade's blocker (the shape that moves along it and cuts its glow) passes: its strength and reach |
| `SH4DER_BLOOM_DISC_RADIUS` / `_DISC_PEAK` | 0.14 / 0.90 | Tip disc size and centre level |
| `SH4DER_BLOOM_FLARE_FLOOR` / `_FLARE_COS` | 0.15 / 0.5 | The tip flare when the blade is seen side-on, and the angle at which it starts to rise (60 degrees) |

The MAX preset changes these: `SH4DER_BLOOM_MAX_TAIL` 0.14, `_MAX_HALF_WIDTH` 0.11, `_MAX_INNER` 0.015, `_MAX_TIP` 0.80, `_MAX_BOOST` 0.8, `_MAX_BOOST_REACH` 0.12, `_MAX_DISC_RADIUS` 0.24, `_MAX_DISC_PEAK` 1.8, `_MAX_FLARE_FLOOR` 0.5.

## Pitfalls

- **If `sh4der_bloom_blade` returns 0, the settings are bad.** It sets every level to 0. If every level is 0 but the call returned 1, the blade has a fade of 0 (it is cloaked); that is not an error.
- **A rim or segment count below 3 writes nothing:** no vertices and no triangles. A ring glow with no rings, or fewer than 3 segments, gives 0 triangles. A count above the maximum is lowered to it.
- **Levels can go above 1.** If you pack your own colours, clamp them (`sh4der_bloom_argb` already does).
- **The output stride is in bytes and must be a multiple of 4.**
- **Do not write depth** from the glow, or it hides what is behind it.
- The positions are in the same space as the `centre` and `eye` you gave; transform them with that space's matrix.

## See also

- [Glowing tubes](blade.md): the blade this glows round.
- [Screen bloom](glow.md): a glow over the whole frame.
- [Sparks and tracers](spark.md): a camera-facing square for a lamp's halo.
- [Send checks](guard.md).
- [Glossary](../glossary.md)
- [What do you want to make?](../start-here/what-do-you-want.md)
