---
title: "First-person shooter: a recipe for the gun, the hits and the dark"
tags: [guide, shooter, game-type, recipe, effect]
updated: 2026-12-06
sources: [include/sh4der_spark.h, include/sh4der_pool.h, include/sh4der_aobake.h, include/sh4der_warp.h, include/sh4der_lens.h, include/sh4der_torch.h, include/sh4der_frame.h, include/sh4der_fault.h, include/sh4der_guard.h, demo/torchwalk_ab.c, README.md, AGENTS.md]
---
# First-person shooter: a recipe for the gun, the hits and the dark

**What you will learn:** how to build one frame of a first-person shooter: a gun's flashes and tracers, hit feedback on the screen, dark rooms and a few outdoor props. You will also learn what to cut first and what goes wrong.
**For:** a developer making a first-person shooter on the Dreamcast who has never used SH4DER-PVR.

The library gives picture parts, not game logic: it has no gun, no hit test, no ammo and no enemies. The nearest demo is `demo/torchwalk_ab.c`, a first-person walk with the torch. How far each part has been proven is on the [maturity page](../status/maturity.md).

## What you can make

- A muzzle flash, a tracer and impact sparks.
- A red hit wedge, a damage flash, a vignette and film grain.
- A flashlight in a dark corridor.
- Shaded corners in rooms, a lamp's pool, fog low in a yard, dust in a beam, footprints in snow.
- A shockwave from an explosion, and a scope as a second view.

## The effects, in the order to add them

1. **Sparks and tracers [spark].** A pool of 24 quads (`SH4DER_SPARK_MAX`) on a 64 x 64 atlas. Give `SH4DER_SPARK_KEEP` to the flash and the tracer only, so plain sparks never push them out. See "Try this first" below. Page: [sparks](../effects/spark.md).
2. **Screen overlays [lens].** Hit wedges (`SH4DER_LENS_HIT_LIFE_S` 1.5), a damage flash, a vignette (`SH4DER_LENS_VIG_SPOKES` 32) and grain (`SH4DER_LENS_GRAIN_AMP` 0.06). Pick your own flash colour for damage. Page: [screen overlays](../effects/lens.md).
3. **Screen spotlight [torch].** A flashlight: a round lit patch with a hot centre, and the rest darkened. It gates on baked light, not on the frame. Defaults in `include/sh4der_torch.h`: `SH4DER_TORCH_NEAR_WU` 7.0f and `SH4DER_TORCH_NEAR_K` 0.425f for the near light, `SH4DER_TORCH_DARK_LO` 0.30f and `SH4DER_TORCH_DARK_HI` 0.80f for when the carve applies. Page: [screen spotlight](../effects/torch.md).
4. **Baked corner shading [aobake].** Contact shadow in rooms, baked at load. `SH4DER_AOBAKE_RAYS` 64, `SH4DER_AOBAKE_REACH` 3.0f, `SH4DER_AOBAKE_PUSH` 0.02f. Page: [baked corner shading](../effects/aobake.md).
5. **Light pools [pool].** A lamp's pool, or a blob under each enemy. Lift 2 to 4 cm. `SH4DER_POOL_REACH` 60.0f and `SH4DER_POOL_FADE_W` 10.0f are street values; a shorter indoor reach is likely better. Page: [light pools](../effects/pool.md).
6. **Exposure and grade [look].** Eyes adjust when leaving a dark room. Hold the eye while a torch is lit. Gain between 0.4 and 2.0. Page: [exposure and grade](../effects/look.md).
7. **Air and ground.** [Specks](../effects/motes.md) (`max_draw` 96), [mist](../effects/mist.md) (`SH4DER_MIST_SLICES` 12), [dented ground](../effects/deform.md) (`SH4DER_DEFORM_CELL` 0.25f).
8. **Big moments.** [Screen warp](../effects/warp.md) for a shockwave (`SH4DER_WARP_RING_SPEED` 180.0f, `SH4DER_WARP_RING_AMP` 5.0f); [lightning](../effects/bolt.md) for an electric weapon; [screen filters](../effects/visor.md) for night goggles.
9. **A second view.** For a scope, draw it into a small target and trim the pass with [tilecut](../effects/tilecut.md).
10. **Development aid.** The [crash and hang screen](../effects/fault.md) shows a report when the build dies. Never define `SH4DER_FAULT_TEST` in a build for players.

A sun shadow map suits a yard poorly; a blob under each enemy is the simpler choice (see [light pools](../effects/pool.md)). For real sun shadows see the [shadows hub](../shadows/README.md).

## The order of one frame

1. At load: bake the room, load the spark atlas, make the mist noise and the speck mask, set up the dent window and the look's bins. `sh4der_spark_init` returns 0 when it is given no atlas: draw no sparks then. Each other setup says on its own effect page how it reports a failure; check that before you draw the effect.
2. Update before any draw: start the shot's sparks, stamp dent presses, step the torch, call `sh4der_spark_update`.
3. Read the last picture for the look, and take the gain off it.
4. If you use warp, draw the world into a render target and wait for it before the screen uses it.
5. Opaque list: the world with baked corner bytes multiplied into ambient light, the gun, the dented ground.
6. Punch-through list: specks, after the world.
7. Translucent list, after the world: pools, mist, sparks and tracers, lightning, dent prints.
8. Overlays: the torch carve, then the lens vignette, grain, wedges and flash.
9. The look's grade under the HUD, then the HUD. If the vertex buffer can fill, send the HUD before the scene instead, which changes this order (see [frame budget](../limits/frame-budget.md)).
10. At every send: `sh4der_poly_hdr_ok` on each header and `sh4der_tri_area_ok` on each triangle.

## What to cut first

1. Second views, trimmed to their tiles.
2. Specks and far pools.
3. Grain, then the vignette.
4. Mist: fewer sheets.
5. Exposure: a neutral grade draws no layer.
6. Warp: use the coarse grid (`SH4DER_WARP_GRID_X` 20 by `SH4DER_WARP_GRID_Y` 15), then drop it.
7. Lightning, then the torch last, because its carve darkens the whole screen.

## Common mistakes

- **Every spark marked KEEP.** A full pool then refuses plain quads and counts them.
- **Zero-area triangles.** They draw bright lines on a real console; an emulator draws nothing.
- **A polygon header that was never compiled.** On a real console it ends the list.
- **Baking in a frame.** Bake at load.
- **Reading video memory the slow way.** Do not read it a pixel at a time through the uncached address in a loop. The frame read already makes about 4,800 uncached 16-bit reads a frame, so do not add reads of that kind. For bulk copies see [recommended limits](../limits/recommended-limits.md) (PVR-DMA, or the cached address after `dcache_inval_range`).
- **Scaling x twice under the 2X anti-aliasing mode.** The torch spot becomes an oval.

## Try this first

1. Include `sh4der_spark.h` in the file that owns the gun, and link SH4ZAM as KallistiOS says. Credit the library.
2. At load, load a 64 x 64 atlas with no alpha, then `sh4der_spark_init(texture, 64, 64, format)` and `sh4der_spark_reset(&pool)`.
3. On a shot: a KEEP billboard at the muzzle to last two frames, a KEEP streak to the hit to last four frames, and a billboard plus `sh4der_spark_burst` at the hit. Life is in seconds, so pass the frame time multiplied by the frame count, not the count itself.
4. Each frame, `sh4der_spark_update(&pool, dt, gravity)`. In the translucent list after the world, fill a view and a screen (`sh4der_spark_screen_make`), then `sh4der_spark_draw`.
5. You should see a muzzle flash for two frames and a streak that shrinks at its muzzle end. With the pool full of burst sparks, the flash and tracer stay.

## Related

- [Racing game recipe](./racing-game.md)
- [What do you want to make?](../start-here/what-do-you-want.md)
- Genre guides: [light and glow](../start-here/genre-light-and-glow.md), [shadows](../start-here/genre-shadows.md), [camera and screen](../start-here/genre-camera-and-screen.md), [tools and safety](../start-here/genre-tools-and-safety.md).
- [Frame budget](../limits/frame-budget.md), [recommended limits](../limits/recommended-limits.md)
- [Glossary](../glossary.md), [effect names](../effects/names.md), [licence and credit](../start-here/license-and-credit.md)
