---
title: "Your first game scene: three effects together"
tags: [start, learning]
updated: 2026-12-06
sources: [include/sh4der_pool.h, include/sh4der_blade.h, include/sh4der_spark.h, include/sh4der_guard.h, README.md, AGENTS.md, wiki/effects/pool.md, wiki/effects/blade.md, wiki/effects/spark.md, wiki/effects/guard.md, wiki/guides/racing-game.md]
---
# Your first game scene: three effects together

**What you will learn:** how to put three effects in one scene: a light pool, a glowing cable and sparks. You will see the calls, their order, what the scene looks like, and what to check when it does not.
**For:** a developer who has run the tests (see [Your first hour](first-hour.md)) and now wants more than one effect on screen.

The code blocks show calls by name, not a whole program. Your scene needs your own models, camera and game code.

## The scene

A dark road at night, with three things on it:

1. A street lamp throws a round pool of warm light on the road. This is [Light pools [pool]](../effects/pool.md).
2. A power cable runs over the road and glows with moving light. This is [Glowing tubes [blade]](../effects/blade.md).
3. Where the cable touches a post, sparks fly out and fall. This is [Sparks and tracers [spark]](../effects/spark.md).

All three draw in the translucent list: the part of the frame drawn after the solid world, blended with what is already there. The [glossary](../glossary.md) explains the list.

The headers are [sh4der_pool.h](../../include/sh4der_pool.h), [sh4der_blade.h](../../include/sh4der_blade.h) and [sh4der_spark.h](../../include/sh4der_spark.h). The spark draw is in `src/sh4der_spark.c`, which builds for the Dreamcast. Every triangle you send goes through the send checks in [sh4der_guard.h](../../include/sh4der_guard.h) ([Send checks](../effects/guard.md)).

## Start values

| Setting | Start value | Where |
|---|---|---|
| Triangles in the lamp's disc | 10 | `sh4der_pool.h`, RECOMMENDED block |
| Lamp centre lifted off the road | 2 to 4 cm | `sh4der_pool.h`, RECOMMENDED block |
| Most triangles in one fan | `SH4DER_POOL_MAX_N` 16 | `sh4der_pool.h` |
| Blade period | `SH4DER_BLADE_PERIOD` 192 ticks (a tick is 1/30 s) | `sh4der_blade.h` |
| Blade pulses in a period | `SH4DER_BLADE_PULSES` 2 | `sh4der_blade.h` |
| Spark pool | `SH4DER_SPARK_MAX` 24 quads | `sh4der_spark.h` |
| Least streak width on screen | `SH4DER_SPARK_MIN_PX` 0.8 pixels | `sh4der_spark.h` |
| Spark atlas | 64 by 64, RGB565 with VQ, no alpha | `sh4der_spark.h` |

No header gives a start value for a spark burst. The burst takes its values from your code. Pick them and tune them by eye.

## How to use it

### Once, at load

Load your spark atlas into video memory first. The spark header compiles its polygon header for that atlas.

```c
sh4der_spark_reset(&sparks);                                  /* empties the pool */
sh4der_spark_init(atlas, 64, 64,                              /* KallistiOS drawing */
                  PVR_TXRFMT_RGB565 | PVR_TXRFMT_VQ_ENABLE);
sh4der_blade_params_default(&blade);
if (!sh4der_blade_params_valid(&blade)) { /* stop: bad settings */ }
/* One untextured translucent header, compiled with KallistiOS: depth test on,
   depth write off, no culling, additive (source alpha / one).
   The lamp and the cable use it. */
```

### Each frame, in order

1. **Clock.** Advance `dt` (seconds) and `tick`, a 30 Hz counter.
2. **Cable state.** Call `sh4der_blade_prepare(&cable, &blade, tick + phase, 1.0f)`. The fade is 1 minus the camouflage level (a cloak that hides the cable). A fade of 1 means no camouflage, so the cable is fully visible, and a lower fade makes it less visible. A return of 0 means the frame is dark.
3. **Sparks.** Call `sh4der_spark_update(&sparks, dt, NULL)`. NULL means no gravity.
4. **Events.** When the cable touches the post, your game code calls `sh4der_spark_burst(...)`, or a billboard for a flash.
5. **Opaque world.** Draw the road, the post and the cable's solid parts with your own code.
6. **Translucent list, after the world:**
   - **Lamp pool.** Call `sh4der_pool_disc(...)` with 10 triangles. Transform the vertices with your own matrix. Send each triangle after `sh4der_tri_area_ok` passes.
   - **Glowing cable.** Call `sh4der_blade_argb(&cable, ...)`, then draw the cable's triangles with the additive header.
   - **Sparks.** Fill a view with the camera's right, up and forward axes and its eye, the near plane, the focal length in pixels, the least width (the thinnest a streak may be on screen, in pixels), the inset (a thin margin at each cell's edge that the picture is not read from, so it does not bleed in from the next cell) and the atlas's cells (the equal squares the one texture is cut into). Make the screen with `sh4der_spark_screen_make(cx, cy, focal_y_px)`. Call `sh4der_spark_draw(&sparks, &view, &screen)`.
7. **HUD and the rest,** last, with your own code.

```c
sh4der_blade_prepare(&cable, &blade, tick + cable_phase, 1.0f);   /* 1.0: no cloak */
sh4der_spark_update(&sparks, dt, NULL);                           /* NULL: no gravity */

/* opaque: road, post, solid cable parts (your code) */

/* translucent list, after the world */
n = sh4der_pool_disc(lamp_centre, lamp_u, lamp_v, 10u, lamp_rgb, lamp_alpha, pool);
/* transform pool[0 .. n-1]; send triangle k as 0, k+1, (k+1) % 10 + 1,
   each through sh4der_tri_area_ok */

sh4der_blade_argb(&cable, cable_rgb, cable_a, cable_xyz, cable_stride, cable_argb, out_stride, cable_count);
/* send the cable's triangles with the additive header */

sh4der_spark_draw(&sparks, &view, &screen);
/* HUD (your code) */
```

The full call orders are in [`AGENTS.md`](../../AGENTS.md): "Call order: pool", "Call order: blade" and "Call order: spark".

## What you should see

- A round, warm pool on the road under the lamp, brightest at its centre and fading to nothing at its rim.
- A cable with bright streaks that circle it and a dark knot that travels along it, over one period.
- Sparks from the contact point that fly out and fall, each dying at the end of its life.

## Pitfalls

The full list is in [When it looks wrong](looks-wrong.md).

- **No lamp pool, or it sits in the wrong place.** Check the lift (2 to 4 cm) and that the pool is drawn after the road.
- **The cable is dark.** `sh4der_blade_prepare` returned 0, which means bad settings.
- **Sparks are missing.** The pool may be full of quads (small squares that face the camera) marked `SH4DER_SPARK_KEEP`, which must never be pushed out, so a new plain quad (one without the KEEP mark) is dropped.
- **Sparks sit far behind the road.** The depth fields in the screen record do not match your world.
- **A bright line in the pool.** A fan of triangles seen edge-on has no area on screen. Skip it with `sh4der_tri_area_ok`.

## Related

- [Licence and credit](license-and-credit.md): a game that uses any of this library must credit it.
- [Call orders](call-orders.md)
- [Racing game recipe](../guides/racing-game.md)
- [Maturity page](../status/maturity.md): the state of each part.
