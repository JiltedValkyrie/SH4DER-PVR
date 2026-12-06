---
title: "Fighting and sports arena: a recipe for the fighters, the hits and the stadium lights"
tags: [guide, fighting, sports, arena, game-type, recipe, effect]
updated: 2026-12-06
sources: [include/sh4der_sss.h, include/sh4der_spark.h, include/sh4der_lens.h, include/sh4der_warp.h, include/sh4der_pool.h, include/sh4der_aobake.h, include/sh4der_look.h, include/sh4der_guard.h, include/sh4der_tilecut.h, README.md, AGENTS.md]
---
# Fighting and sports arena: a recipe for the fighters, the hits and the stadium lights

**What you will learn:** how to build one frame of a fight or a stadium match: skin under arena light, hit sparks and a flash, a shadow under each fighter, and a soft background. You will also learn what to cut first and what goes wrong.
**For:** a developer making a fighting or sports game on the Dreamcast who has never used SH4DER-PVR.

The effects here are general ones; none of them is made only for fighting. Two fighters are two skinned bodies in a fixed arena, so the arena can be shaded once at load and the screen can react to every hit. How far each part has been proven is on the [maturity page](../status/maturity.md).

## What you can make

- Skin that glows where light passes through ears and fingers.
- A burst of sparks, a flash and a red wedge on the screen edge when a hit lands.
- A shockwave on a big hit.
- A shadow under each fighter, and dark corners in the stands.
- Glow round the stadium lamps, and a sharp fighter on a soft background.

## The effects, in the order to add them

1. **Sparks and tracers [spark].** A pool of 24 camera-facing quads for hit sparks and a flash that is never pushed out by plain quads. Load an atlas, call `sh4der_spark_init` and `sh4der_spark_reset` at load. On a hit call `sh4der_spark_burst`, and `sh4der_spark_billboard` with `SH4DER_SPARK_KEEP` for the flash. Each frame call `sh4der_spark_update`, then `sh4der_spark_draw` in the translucent list after the world. Page: [sparks](../effects/spark.md).
2. **Screen overlays [lens].** A full-screen flash, hit-direction wedges, a vignette and film grain. `sh4der_lens_flash_hit` and `sh4der_lens_hit_add` start them on a hit; `sh4der_lens_flash_step` and `sh4der_lens_hit_tick` move them each frame; `sh4der_lens_flash_draw` and `sh4der_lens_hits_draw` draw them after the scene and before the HUD. Defaults: `SH4DER_LENS_FLASH_PEAK` 0.35, `SH4DER_LENS_FLASH_DECAY_S` 0.25, `SH4DER_LENS_HIT_MAX` 4, `SH4DER_LENS_HIT_LIFE_S` 1.5. Page: [screen overlays](../effects/lens.md).
3. **Light through thin parts [sss].** Ears and fingers glow when the light is behind the fighter; lit from the front it gives nothing. Fill one `sh4der_sss_t` for each skin material with `sh4der_sss_init`, then put `sh4der_sss_rgb` in each vertex's offset colour before the send. Starting values for skin are in the [per-material table](../effects/sss.md#starting-values-per-material). Page: [light through thin parts](../effects/sss.md).
4. **Baked corner shading [aobake].** Darkens seats and corners once at load. `SH4DER_AOBAKE_RAYS` 64, `SH4DER_AOBAKE_REACH` 3.0f, `SH4DER_AOBAKE_PUSH` 0.02f. Never bake inside a frame. Page: [baked corner shading](../effects/aobake.md).
5. **A shadow under each fighter.** A soft blob from [light pools](../effects/pool.md), or a small shadow picture for the nearest fighters, drawn into a small target and trimmed with [tilecut](../effects/tilecut.md). For a sun or other directional light with real shadows, see the [shadows hub](../shadows/README.md). A stadium lamp is a lamp, so use pools.
6. **Exposure and grade [look].** Brightness follows the lights and the stands. It reads the finished picture, so read before this frame's layers. Page: [exposure and grade](../effects/look.md).
7. **Glow round lamps [bloom].** Rings of glow drawn with your own list and blend. Page: [mesh bloom](../effects/bloom.md).
8. **Shockwave [warp].** A ring that pushes the picture outward on a big hit. It needs the frame as a texture. Defaults: `SH4DER_WARP_RING_SPEED` 180.0, `SH4DER_WARP_RING_WIDTH` 14.0, `SH4DER_WARP_RING_AMP` 5.0. Page: [screen warp](../effects/warp.md).
9. **Replays.** [Fake focus blur](../effects/focus.md) keeps the fighters sharp and softens the background. [Split screen](../effects/split.md) compares two views. [Smooth edges over time](../effects/taa.md) suit still replay shots; [motion blur](../effects/trail.md) suits a fast camera turn, such as a speed blur while boosting.

## The order of one frame

1. At load: spark and lens setup, the look's load calls, `sh4der_sss_init` for each skin material, and the arena bake. `sh4der_spark_init` returns 0 when it is given no atlas, so draw nothing then. `sh4der_lens_init` returns 1 even when video memory is short, so check `sh4der_lens_ready` before you expect grain. `sh4der_sss_init` returns nothing.
2. Read the screen for the look, before this frame's layers.
3. Step the sparks, the flash and the wedges. Put the skin light into each skin vertex.
4. Draw any shadow target early, and wait for it before the screen uses it.
5. Opaque list: the arena and both fighters.
6. Translucent list, after the world: pools, shadow layers, lamp glow, sparks. Test each triangle with `sh4der_tri_area_ok`.
7. Screen layers under the HUD: the look's grade, focus, lens overlays.
8. HUD, then the frame read's stamp last.

## What to cut first

1. The shockwave.
2. The look's read grid (`SH4DER_LOOK_GRID_X` and `SH4DER_LOOK_GRID_Y`).
3. Grade layers: a neutral grade draws none.
4. Light pools: a shorter `SH4DER_POOL_REACH`, or a disc in place of a wedge.
5. Skin glow on the far fighter.
6. Sparks: a smaller `SH4DER_SPARK_MAX`.
7. The shadow picture, in favour of a blob.

Every full-screen layer is real fill work, so count them before you add another.

## Common mistakes

- **Front light on skin.** The glow needs a light behind or beside the fighter.
- **No visibility term.** Light then passes through skin that is in shadow. Pass a shadow term.
- **Thin ears on big triangles.** The glow smears. Give them vertices of their own.
- **Quads sent without the area test.** Zero-area quads draw bright lines on a real console. See [send checks](../effects/guard.md).
- **Reach made once for each lamp.** Call `sh4der_pool_reach_make` once a frame.
- **A full vertex buffer.** It drops the end of the list, and the HUD is sent last, so the HUD can be among what is lost. Keep the scene lighter, or give the TA a larger buffer. Sending the HUD first is one way to keep it whole (see [frame budget](../limits/frame-budget.md)); it changes the order in step 8.
- **Look gain outside 0.4 to 2.0.** The picture bands.

## Related

- [Racing game recipe](./racing-game.md)
- [What do you want to make?](../start-here/what-do-you-want.md)
- Genre guides: [camera and screen](../start-here/genre-camera-and-screen.md), [light and glow](../start-here/genre-light-and-glow.md), [surfaces and materials](../start-here/genre-surfaces-and-materials.md).
- [Frame budget](../limits/frame-budget.md), [recommended limits](../limits/recommended-limits.md), [call orders](../start-here/call-orders.md)
- [Licence and credit](../start-here/license-and-credit.md): required when you ship any of this.
