---
title: "Lightning (bolt)"
tags: [effect, bolt, particles, lightning]
updated: 2026-12-06
sources: [include/sh4der_bolt.h, src/sh4der_bolt.c, include/sh4der_spark.h, README.md "The bolt effect"]
---
# Lightning (bolt)

**What you will learn:** how to draw lightning or an electric arc that flickers a few times a second.
**For:** a programmer adding lightning, an arc between two posts, a spark gap or cracks of light.

## What it is

Thin, jagged lines of light (strands) that start at a root and branch off (forks). A few times a second each strand is drawn again with a new shape, but its first half stays put, so the bolt shifts and flickers instead of vanishing and reappearing. Each line keeps the same width on the screen at any distance, so a far strand stays a line and a near one is not a rope. A wider, fainter halo runs along the main strands.

**What it looks like:** a bright, white-pink crackle of branching lines with a soft red-pink glow round them, jumping into a new shape about seven times a second.

## The variants

| Variant | What it does |
|---|---|
| **Library draw** (`sh4der_bolt_draw`) | KallistiOS drawing: one untextured additive header, the halos, then every core quad. |
| **Your own vertices** (`sh4der_bolt_quad`) | Gives you each quad's four corners in view space, for a client with its own sender. |
| **Fewer or more strands / forks** | Through the params: from one clean arc (1 strand, 0 forks) to a storm (8 strands, 3 forks each). |

## Try this first

1. At load: `sh4der_bolt_params_default(&p);` fill one `sh4der_bolt_anchor_t` per strand (root, unit direction, length, in world space); `sh4der_bolt_init(&bolt, &p, anchors, seed);` `sh4der_bolt_init_draw();`
2. Each frame: `sh4der_bolt_update(&bolt, &p, anchors, dt);`
3. Inside the translucent list, after the world: `sh4der_bolt_draw(&bolt, &p, anchors, &view, &screen);`

The defaults give 4 strands of 6 segments, each with 1 fork of 3 segments, re-drawn every 0.1333 s.

Header: [include/sh4der_bolt.h](../../include/sh4der_bolt.h).

## How to add it

1. **Params.** `sh4der_bolt_params_default(&p)`, then change fields. `sh4der_bolt_params_valid(&p)` returns 1 when they are in range.
2. **Anchors.** One `sh4der_bolt_anchor_t` per strand: `root[3]`, `dir[3]` (unit), `length` (above 0). Moving an anchor moves its whole strand without a re-draw, so a bolt can follow a moving ship.
3. **State.** `sh4der_bolt_t bolt;` is yours (about 3.3 KB). `sh4der_bolt_init(&bolt, &p, anchors, seed)` clears it and draws every strand; it returns 0 on bad params or anchors (a non-finite value, a zero direction, a length not above 0).
4. **Header.** `sh4der_bolt_init_draw()` once at load (and again if the list setup changed): translucent, untextured, one / one, depth test on, no depth write, no culling. It returns 0 if the header did not compile, and the draw then sends nothing.
5. **Each frame.** `sh4der_bolt_update(&bolt, &p, anchors, dt)` with `dt` in seconds. At most one re-draw a call, so a long pause is one flicker, not a burst.
6. **Draw.** Fill a `sh4der_spark_view_t` (camera `right`, `up`, `fwd`, `eye` in world space; `near_z`; `focal_px`; `min_px`; `inset`; `cols` and `rows` at least 1) and a `sh4der_spark_screen_t` (`cx`, `cy`, `focal_y_px`, `z_base`, `z_scale`), exactly as for [sparks](spark.md). Then, inside the open translucent list, `sh4der_bolt_draw(&bolt, &p, anchors, &view, &screen)`. It returns the quads sent.
7. **Own sender instead:** `sh4der_bolt_segments(&p)` gives the segment count; `sh4der_bolt_quad(&bolt, &p, anchors, k, halo, &view, out)` gives segment k's quad as four `sh4der_spark_vtx_t` in view space (strip order 0 1 2 3; `halo` 1 for the halo ribbon, main segments only). Test both triangles with `sh4der_tri_area_ok`.

## Settings

From the header:

| Macro | Value | What it does |
|---|---|---|
| `SH4DER_BOLT_STRANDS` | 4 | Strands (limit `SH4DER_BOLT_STRANDS_MAX` 8) |
| `SH4DER_BOLT_SEGS` | 6 | Segments of a main strand (3 to `SH4DER_BOLT_SEGS_MAX` 12) |
| `SH4DER_BOLT_FORKS` | 1 | Forks a strand (0 to `SH4DER_BOLT_FORKS_MAX` 3) |
| `SH4DER_BOLT_FORK_SEGS` | 3 | Segments of a fork (1 to `SH4DER_BOLT_FORK_SEGS_MAX` 6) |
| `SH4DER_BOLT_KEEP_SEGS` | 3 | Segments a re-draw keeps (half a strand) |
| `SH4DER_BOLT_WANDER` | 0.45 | Sideways step, as a share of the segment length |
| `SH4DER_BOLT_SEG_JITTER` | 0.25 | Segment length varies by plus or minus this share |
| `SH4DER_BOLT_FORK_LEN` | 0.35 | Fork length as a share of the strand |
| `SH4DER_BOLT_FORK_LO` / `_FORK_HI` | 0.50 / 0.90 | Fork angle range, radians (about 29 to 52 degrees) |
| `SH4DER_BOLT_WIDTH_PX` | 2.0 | Core width on screen, pixels |
| `SH4DER_BOLT_HALO_SCALE` | 3.0 | Halo width, times the core |
| `SH4DER_BOLT_HALO_GAIN` | 0.35 | Halo brightness, share of the core |
| `SH4DER_BOLT_FORK_GAIN` | 0.70 | Fork brightness, share of the main strand |
| `SH4DER_BOLT_REROLL_S` | 0.1333 | Seconds between re-draws |
| `SH4DER_BOLT_GAIN_JITTER` | 0.25 | Each re-draw's brightness is 1 plus or minus this |
| `SH4DER_BOLT_CORE_ARGB` | 0xFFFFEBF0 | Core colour (255, 235, 240) |
| `SH4DER_BOLT_HALO_ARGB` | 0xFFFF968C | Halo colour (255, 150, 140) |

## Pitfalls

- **Draw inside the translucent list, after the world.** The draw never opens or closes a list.
- **Nothing drawn:** check the return of `sh4der_bolt_init` and `sh4der_bolt_init_draw`, and that the view's `cols` and `rows` are at least 1 and `near_z` and `focal_px` above 0.
- **Sprites behind near walls:** set `screen.z_base` and `z_scale` to the same depth scale your world uses.
- **Keep the anchors' arrays alive** and pass the same ones to update and draw.
- A `dt` that is not finite or not above 0 changes nothing.

## See also

- [Sparks and tracers](spark.md): the view and screen records and the quad maths the bolt uses.
- [Send checks](guard.md).
- [What do you want to make?](../start-here/what-do-you-want.md)
