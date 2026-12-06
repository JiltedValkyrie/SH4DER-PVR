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

A bolt is made of thin, jagged lines of light (strands) that start at a point (the root) and split off into side branches (forks). A few times a second each strand is given a new random shape, but its first half stays where it was. So the bolt shifts and flickers instead of vanishing and reappearing.

Each line keeps the same width on screen at any distance, so a far strand is still a visible line and a near one does not turn into a thick rope. A wider, fainter glow (the halo) runs along the main strands.

**What it looks like:** a bright, white-pink crackle of branching lines with a soft red-pink glow round them, jumping into a new shape about seven times a second.

## The variants

| Variant | What it does |
|---|---|
| **Library draw** (`sh4der_bolt_draw`) | The library draws the bolt for you through KallistiOS (the Dreamcast library this project builds on): one drawing setup with no texture and additive blending, then the halos, then every core segment as a four-cornered strip. |
| **Your own vertices** (`sh4der_bolt_quad`) | Gives you the four corners of each segment, in the camera's space, so a program with its own way of sending vertices can draw them. |
| **Fewer or more strands and forks** | Set through the params: from one clean arc (1 strand, 0 forks) to a storm (8 strands, 3 forks each). |

## Try this first

1. At load:
   - `sh4der_bolt_params_default(&p);`
   - Fill one `sh4der_bolt_anchor_t` per strand: where it starts, which way it points (a unit vector) and how long it is, all in world space.
   - `sh4der_bolt_init(&bolt, &p, anchors, seed);`
   - `sh4der_bolt_init_draw();`
2. Every frame: `sh4der_bolt_update(&bolt, &p, anchors, dt);`
3. After you have drawn the world, while the translucent (blended) display list is open: `sh4der_bolt_draw(&bolt, &p, anchors, &view, &screen);`. The [glossary](../glossary.md#drawing) explains display lists.

The defaults give 4 strands of 6 segments, each with 1 fork of 3 segments, given a new shape every 0.1333 s.

Header: [include/sh4der_bolt.h](../../include/sh4der_bolt.h).

## How to add it

1. **Settings.** Call `sh4der_bolt_params_default(&p)`, then change any fields. `sh4der_bolt_params_valid(&p)` returns 1 when they are in range.
2. **Anchors.** One `sh4der_bolt_anchor_t` per strand: `root[3]` (the start), `dir[3]` (a unit direction) and `length` (above 0). Moving an anchor moves its whole strand without giving it a new shape, so a bolt can follow a moving ship.
3. **State.** You own the `sh4der_bolt_t bolt;` (about 3.3 KB). `sh4der_bolt_init(&bolt, &p, anchors, seed)` clears it and gives every strand its first shape. It returns 0 on bad settings or bad anchors (a value that is not a finite number, a zero direction, or a length that is not above 0).
4. **Drawing setup.** Call `sh4der_bolt_init_draw()` once at load, and again if you change how the display lists are set up. It prepares the polygon header (the block that tells the graphics chip how to draw what follows): translucent, no texture, blend one / one (pure add), depth test on, no depth write, no back-face culling. It returns 0 if the header could not be built, and the draw then sends nothing.
5. **Every frame,** call `sh4der_bolt_update(&bolt, &p, anchors, dt)` with `dt` the time since the last call, in seconds. It gives the bolt a new shape at most once per call, so after a long pause you get one flicker, not a burst.
6. **Draw.** Fill in two records, exactly as for [sparks](spark.md):
   - a `sh4der_spark_view_t` describing the camera: its `right`, `up` and `fwd` axes and its `eye` position in world space; `near_z`, the near plane's depth (above 0; nearer parts are cut there); `focal_px`, how many screen pixels one unit of x / z covers (half the screen width divided by the tangent of half the horizontal field of view); `min_px`, the thinnest a strand may be drawn, in pixels (`SH4DER_SPARK_MIN_PX`); `inset`, how far in from a texture cell's edge the read stays, in texture units (`SH4DER_SPARK_INSET`); and `cols` and `rows`, the number of cells across and down the texture atlas, each at least 1;
   - a `sh4der_spark_screen_t` describing the screen: `cx`, `cy`, `focal_y_px`, `z_base`, `z_scale`.

   Then, with the translucent list open, call `sh4der_bolt_draw(&bolt, &p, anchors, &view, &screen)`. It returns how many quads it sent. Each segment can send two (a halo quad and a core quad), so this is not the number of segments.
7. **Or send the vertices yourself.** `sh4der_bolt_segments(&p)` gives the number of segments. `sh4der_bolt_quad(&bolt, &p, anchors, k, halo, &view, out)` gives segment k as four `sh4der_spark_vtx_t` corners in the camera's space, in strip order 0 1 2 3. Set `halo` to 1 for the halo ribbon (main strands only). Check both triangles of each segment with `sh4der_tri_area_ok` before you send them.

## Settings

From the header:

| Macro | Value | What it does |
|---|---|---|
| `SH4DER_BOLT_STRANDS` | 4 | Number of strands (limit `SH4DER_BOLT_STRANDS_MAX` 8) |
| `SH4DER_BOLT_SEGS` | 6 | Segments in a main strand (3 to `SH4DER_BOLT_SEGS_MAX` 12) |
| `SH4DER_BOLT_FORKS` | 1 | Forks per strand (0 to `SH4DER_BOLT_FORKS_MAX` 3) |
| `SH4DER_BOLT_FORK_SEGS` | 3 | Segments in a fork (1 to `SH4DER_BOLT_FORK_SEGS_MAX` 6) |
| `SH4DER_BOLT_KEEP_SEGS` | 3 | Segments kept when a strand gets a new shape (half a strand) |
| `SH4DER_BOLT_WANDER` | 0.45 | Sideways step, as a share of the segment length |
| `SH4DER_BOLT_SEG_JITTER` | 0.25 | Segment length varies by plus or minus this share |
| `SH4DER_BOLT_FORK_LEN` | 0.35 | Fork length, as a share of the strand |
| `SH4DER_BOLT_FORK_LO` / `_FORK_HI` | 0.50 / 0.90 | Range of fork angles, in radians (about 29 to 52 degrees) |
| `SH4DER_BOLT_WIDTH_PX` | 2.0 | Width of the bright core on screen, in pixels |
| `SH4DER_BOLT_HALO_SCALE` | 3.0 | Halo width, as a multiple of the core width |
| `SH4DER_BOLT_HALO_GAIN` | 0.35 | Halo brightness, as a share of the core |
| `SH4DER_BOLT_FORK_GAIN` | 0.70 | Fork brightness, as a share of the main strand |
| `SH4DER_BOLT_REROLL_S` | 0.1333 | Seconds between new shapes |
| `SH4DER_BOLT_GAIN_JITTER` | 0.25 | Each new shape's brightness is 1 plus or minus this |
| `SH4DER_BOLT_CORE_ARGB` | 0xFFFFEBF0 | Core colour (255, 235, 240) |
| `SH4DER_BOLT_HALO_ARGB` | 0xFFFF968C | Halo colour (255, 150, 140) |

## Pitfalls

- **Draw while the translucent list is open, after the world.** The draw never opens or closes a list itself.
- **Nothing drawn?** Check the return values of `sh4der_bolt_init` and `sh4der_bolt_init_draw`. Check that the view's `cols` and `rows` are at least 1, and that `near_z` and `focal_px` are above 0.
- **The bolt shows through walls that are in front of it, or hides behind them wrongly:** set `screen.z_base` and `z_scale` to the same depth scale your world uses.
- **Keep the anchor array alive,** and pass the same one to the update and the draw.
- A `dt` that is not a finite number, or not above 0, changes nothing.

## See also

- [Sparks and tracers](spark.md): the view and screen records and the corner maths the bolt uses.
- [Send checks](guard.md).
- [Glossary](../glossary.md)
- [What do you want to make?](../start-here/what-do-you-want.md)
