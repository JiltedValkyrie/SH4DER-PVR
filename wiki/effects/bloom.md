---
title: "Mesh bloom [bloom]"
tags: [effect, bloom, glow, halo]
updated: 2026-12-06
sources: [include/sh4der_bloom.h, src/sh4der_bloom.c, README.md "The bloom effect"]
---
# Mesh bloom [bloom]

**What you will learn:** how to put a soft glow round a blade, a lamp or the sun without reading the picture back.
**For:** a programmer who wants a cheap halo, sun disc or lens-flare ghost.

## What it is

A soft halo of light round one bright thing. It is a few flat shapes whose vertices are bright in the middle and 0 at the edge; the PVR blends the colour between the vertices, so the edge fades out. They are added over the picture, so they look like light. Nothing is read back from the screen and no texture is used. The library only does the maths (positions and a brightness a vertex); you pick the list and the blend and draw them.

For a glow over the whole screen, use [screen bloom](glow.md) instead.

**What it looks like:** a blade that seems to light the air round it, with a bright flare at its tip when it points at you; a lamp or a sun with a soft round halo.

## The variants

| Variant | What it makes | Calls |
|---|---|---|
| **Blade bloom** | A ribbon along the blade that faces the camera (3 rows x 5 columns) plus a disc at the tip: 24 vertices, 24 triangles. Takes the blade's tubes, pulse and blocker knot. | `sh4der_bloom_blade`, `sh4der_bloom_argb`; the index table `sh4der_bloom_tris` |
| **Disc** | One soft disc facing the eye: a centre and a rim at 0. | `sh4der_bloom_disc` (8 rim vertices), `sh4der_bloom_disc_n` (3 to 24) |
| **Feathered disc** | A disc with a solid middle and a soft band at its edge. | `sh4der_bloom_disc_feather`, `sh4der_bloom_disc_feather_tris` |
| **Rings** | A round glow with your own brightness on each ring: a sun with a halo, a lamp, a lens-flare ghost. | `sh4der_bloom_rings`, `sh4der_bloom_rings_tris` |

## Try this first

For a lamp's halo:

1. Set one radius and one level for each ring: the radius grows outward and the level falls to 0 at the outer ring. The lamp demo (`demo/psm/ao/ao4_lamp.h`) computes them from its halo radius and peak, with 8 rings of 16 segments.
2. `sh4der_bloom_rings(xyz, level, centre, eye, peak, radius, ring_level, rings, segments);` (xyz and level need 1 + rings x segments entries).
3. `n = sh4der_bloom_rings_tris(rings, segments, tris);` once.
4. Turn each level into a colour (lamp colour times level), transform the positions with your matrix, and draw the triangles untextured, additive (source alpha / one), depth test on, depth write off.

For a blade: use the defaults (`sh4der_bloom_params_default`) and the steps under "Blade bloom" below.

Header: [include/sh4der_bloom.h](../../include/sh4der_bloom.h).

## How to add it

### Blade bloom

1. At load: `sh4der_bloom_params_default(&bp)` (or `sh4der_bloom_params_max(&bp)` for the strong look). `sh4der_bloom_params_valid(&bp)` returns 1 when they will be accepted.
2. Each frame, after `sh4der_blade_prepare` (see [blade](blade.md)): `sh4der_bloom_blade(&mesh, &bp, &blade_params, &blade_frame, eye);` with `eye` the camera in the blade's space. It returns 0 and leaves every level 0 on bad params.
3. `sh4der_bloom_argb(&mesh, edge, core, a, out, out_stride);` packs the levels on a colour ramp from `edge` to `core` (`out_stride` in bytes).
4. Draw `SH4DER_BLOOM_TRIS` triangles from `sh4der_bloom_tris` over `mesh.xyz` (in the blade's space: transform them with the blade's matrix), additive, depth tested, no depth write, after the blade.

### A disc or a ring glow

- `sh4der_bloom_disc(xyz, level, centre, radius, eye, peak)`: `xyz[0]` is the centre at `peak`, then `SH4DER_BLOOM_RIM` rim vertices at 0. Triangles (0, k, k + 1).
- `sh4der_bloom_disc_n(..., peak, rim)`: the same with `rim` rim vertices (below 3 writes nothing; above `SH4DER_BLOOM_DISC_MAX` it is clamped down to it). 16 looks round.
- `sh4der_bloom_disc_feather(xyz, level, centre, radius, feather, eye, peak, rim)`: `feather` 0 (hard edge) to 1 (soft from the centre). 1 + 2 x rim vertices; triangles from `sh4der_bloom_disc_feather_tris(rim, tris)`.
- `sh4der_bloom_rings(xyz, level, centre, eye, peak, radius, ring_level, rings, seg)`: rings above `SH4DER_BLOOM_RINGS_MAX` and seg above `SH4DER_BLOOM_DISC_MAX` are clamped down to them; rings below 1 or seg below 3 writes nothing; the rings need not be evenly spaced. Triangles from `sh4der_bloom_rings_tris(rings, seg, tris)`, which returns the count.

Every shape faces `eye`. Draw them all with the same additive, depth-tested, no-depth-write header.

## Settings

Defaults from the header (README "Bloom tuning"):

| Macro | Value | What it does |
|---|---|---|
| `SH4DER_BLOOM_ROWS` / `_COLS` | 3 / 5 | Ribbon grid |
| `SH4DER_BLOOM_RIM` | 8 | Tip disc rim vertices |
| `SH4DER_BLOOM_DISC_MAX` | 24 | Most rim vertices a disc takes |
| `SH4DER_BLOOM_RINGS_MAX` | 8 | Most rings a ring glow takes |
| `SH4DER_BLOOM_X0` | -0.065 | Ribbon root along the blade |
| `SH4DER_BLOOM_X1` | 0.35 | The blade tip (the disc's centre) |
| `SH4DER_BLOOM_TAIL` | 0.10 | Ribbon tail past the tip |
| `SH4DER_BLOOM_HALF_WIDTH` | 0.0875 | Ribbon half width |
| `SH4DER_BLOOM_INNER` | 0.012 | Full level within this distance of the middle line |
| `SH4DER_BLOOM_ROOT` / `_TIP` | 0.0 / 0.90 | Ribbon level at the root and the tip |
| `SH4DER_BLOOM_TUBE_FLOOR` | 0.5 | Ribbon share with no tube near |
| `SH4DER_BLOOM_BOOST` / `_BOOST_REACH` | 0.4 / 0.10 | The bright knot where the blocker passes |
| `SH4DER_BLOOM_DISC_RADIUS` / `_DISC_PEAK` | 0.14 / 0.90 | Tip disc size and centre level |
| `SH4DER_BLOOM_FLARE_FLOOR` / `_FLARE_COS` | 0.15 / 0.5 | Tip flare side-on, and the angle it rises from (60 degrees) |

The MAX preset changes: `SH4DER_BLOOM_MAX_TAIL` 0.14, `_MAX_HALF_WIDTH` 0.11, `_MAX_INNER` 0.015, `_MAX_TIP` 0.80, `_MAX_BOOST` 0.8, `_MAX_BOOST_REACH` 0.12, `_MAX_DISC_RADIUS` 0.24, `_MAX_DISC_PEAK` 1.8, `_MAX_FLARE_FLOOR` 0.5.

## Pitfalls

- **`sh4der_bloom_blade` returned 0 means bad params.** It zeroes every level. All levels 0 with a return of 1 is a blade at fade 0 (cloaked), not an error.
- **A rim or segment count below 3 writes nothing** (no vertices and no triangles); a ring glow with no ring or under 3 segments gives 0 triangles. Above the maximum the count is clamped down.
- **Levels can pass 1.** Clamp when you pack your own colours (`sh4der_bloom_argb` does).
- **Output stride is in bytes and a multiple of 4.**
- **Do not write depth** from the glow, or it hides what is behind it.
- The positions are in the space you give `centre` and `eye` in; transform them with that space's matrix.

## See also

- [Glowing tubes](blade.md): the blade this glows round.
- [Screen bloom](glow.md): a glow over the whole frame.
- [Sparks and tracers](spark.md): a camera-facing quad for a lamp's halo.
- [Send checks](guard.md).
- [What do you want to make?](../start-here/what-do-you-want.md)
