---
title: "Fighting and sports arena: a recipe for the fighters, the hits and the stadium lights"
tags: [guide, fighting, sports, arena, game-type, recipe, effect]
updated: 2026-12-06
sources: [include/sh4der_sss.h, include/sh4der_spark.h, include/sh4der_lens.h, include/sh4der_warp.h, include/sh4der_pool.h, include/sh4der_aobake.h, include/sh4der_look.h, include/sh4der_frame.h, include/sh4der_guard.h, include/sh4der_tilecut.h, README.md, AGENTS.md]
---
# Fighting and sports arena: a recipe for the fighters, the hits and the stadium lights

**What you will learn:** how to build one frame of a fight or a stadium match: skin under arena light, hit sparks and a flash, a shadow under each fighter, and a soft background. You will also learn what to cut first and what goes wrong.
**For:** a developer making a fighting or sports game on the Dreamcast who has never used SH4DER-PVR.

The effects here are general ones. None of them is made only for fighting. Two fighters are two skinned bodies in a fixed arena. That means the arena can be shaded once at load, and the screen can react to every hit. The [maturity page](../status/maturity.md) lists how much testing each part has had.

## What you can make

- Skin that glows where light passes through ears and fingers.
- A burst of sparks, a flash and a red wedge on the screen edge when a hit lands.
- A shockwave on a big hit.
- A shadow under each fighter, and dark corners in the stands.
- Glow round the stadium lamps, and a sharp fighter on a soft background.

## The effects, in the order to add them

1. **Sparks and tracers [spark].** A pool of 24 camera-facing quads for hit sparks. A flash can be marked so that plain quads never push it out of the pool.
   - At load, load an atlas, then call `sh4der_spark_init` and `sh4der_spark_reset`.
   - On a hit, call `sh4der_spark_burst`. For the flash, call `sh4der_spark_billboard` with `SH4DER_SPARK_KEEP`.
   - Each frame, call `sh4der_spark_update`. Then call `sh4der_spark_draw` in the translucent list, after the world.
   - Page: [sparks](../effects/spark.md).
2. **Screen overlays [lens].** A full-screen flash, hit-direction wedges, a vignette and film grain.
   - On a hit, start the flash and a wedge with `sh4der_lens_flash_hit` and `sh4der_lens_hit_add`.
   - Each frame, move them with `sh4der_lens_flash_step` and `sh4der_lens_hit_tick`.
   - Each frame, draw them with `sh4der_lens_flash_draw` and `sh4der_lens_hits_draw`, after the scene and before the HUD.
   - Defaults: `SH4DER_LENS_FLASH_PEAK` 0.35, `SH4DER_LENS_FLASH_DECAY_S` 0.25, `SH4DER_LENS_HIT_MAX` 4, `SH4DER_LENS_HIT_LIFE_S` 1.5.
   - Page: [screen overlays](../effects/lens.md).
3. **Light through thin parts [sss].** Ears and fingers glow when the light is behind the fighter. Lit from the front, the effect gives nothing. Fill one `sh4der_sss_t` for each skin material with `sh4der_sss_init`. Then put the result of `sh4der_sss_rgb` into each vertex's offset colour before you send it. Starting values for skin are in the [per-material table](../effects/sss.md#starting-values-per-material). Page: [light through thin parts](../effects/sss.md).
4. **Baked corner shading [aobake].** Darkens seats and corners once, at load. Defaults: `SH4DER_AOBAKE_RAYS` 64, `SH4DER_AOBAKE_REACH` 3.0f, `SH4DER_AOBAKE_PUSH` 0.02f. Never bake inside a frame. Page: [baked corner shading](../effects/aobake.md).
5. **A shadow under each fighter.** Use a soft blob from [light pools](../effects/pool.md). For the nearest fighters you can instead use a small shadow picture, drawn into a small target and trimmed with [tilecut](../effects/tilecut.md). For a sun or other directional light with real shadows, see the [shadows hub](../shadows/README.md). A stadium lamp is a lamp, so use pools for it.
6. **Exposure and grade [look].** Brightness follows the lights and the stands. The effect reads the finished picture, so read it before this frame's layers are drawn. Page: [exposure and grade](../effects/look.md).
7. **Glow round lamps [bloom].** Rings of glow, drawn with your own list and blend. Page: [mesh bloom](../effects/bloom.md).
8. **Shockwave [warp].** A ring that pushes the picture outward on a big hit. It needs the frame as a texture. Defaults: `SH4DER_WARP_RING_SPEED` 180.0, `SH4DER_WARP_RING_WIDTH` 14.0, `SH4DER_WARP_RING_AMP` 5.0. Page: [screen warp](../effects/warp.md).
9. **Replays.** These effects suit replay shots:
   - [Fake focus blur](../effects/focus.md) keeps the fighters sharp and softens the background.
   - [Split screen](../effects/split.md) compares two views.
   - [Smooth edges over time](../effects/taa.md) suit still replay shots.
   - [Motion blur](../effects/trail.md) suits a fast camera turn, such as a speed blur while boosting.

## The order of one frame

1. At load, do the following:
   - Set up sparks and the lens overlays.
   - Call the look's load calls.
   - Call `sh4der_sss_init` for each skin material.
   - Bake the arena.

   Some of these calls report problems in different ways. `sh4der_spark_init` returns 0 when it is given no atlas, so draw no sparks in that case. `sh4der_lens_init` returns 1 even when video memory is short, so check `sh4der_lens_ready` before you expect grain. `sh4der_sss_init` returns nothing.
2. Read the screen for the look, before this frame's layers are drawn.
3. Step the sparks, the flash and the hit wedges. Put the skin light (the colour that `sh4der_sss_rgb` gives, from the light through thin parts step above) into each skin vertex.
4. Draw any shadow target early, and wait for it to finish before the screen uses it.
5. Opaque list: the arena and both fighters.
6. Translucent list, after the world: pools, shadow layers, lamp glow, then sparks. Test each triangle with `sh4der_tri_area_ok`.
7. Screen layers, drawn under the HUD: the look's grade, focus, and the lens overlays.
8. HUD, then the frame stamp last. The frame read is the program reading the finished picture back from the screen. The frame stamp is a small marked block that tells the frame read which frame it found.

## What to cut first

Cut in this order:

1. The shockwave.
2. The look's read grid (`SH4DER_LOOK_GRID_X` and `SH4DER_LOOK_GRID_Y`): the sample points across and down the frame where the exposure reads the picture.
3. Grade layers. A neutral grade draws none.
4. Light pools: use a shorter `SH4DER_POOL_REACH` (the distance from the camera at which a lamp's pool has faded out), or a disc in place of a wedge (the fan-shaped pool of a headlight, `sh4der_pool_wedge`).
5. Skin glow on the far fighter.
6. Sparks: use a smaller `SH4DER_SPARK_MAX`.
7. The shadow picture, in favour of a blob.

Every full-screen layer is real fill work, so count them before you add another.

## Common mistakes

- **Front light on skin.** The glow needs a light behind or beside the fighter.
- **No visibility term.** Without one, light passes through skin that is in shadow. Pass a shadow term.
- **Thin ears on big triangles.** The glow smears across the triangle. Give ears their own vertices.
- **Quads sent without the area test.** Quads with zero area draw bright lines on a real console. See [send checks](../effects/guard.md).
- **Making the pool reach separately for each lamp.** Call `sh4der_pool_reach_make` once per frame, not once for each lamp.
- **A full vertex buffer.** A full buffer drops the end of the list. The HUD is sent last, so the HUD can be among what is lost. Keep the scene lighter, or give the tile accelerator (the TA) a larger buffer. Sending the HUD first is one way to keep it whole (see [frame budget](../limits/frame-budget.md)). It changes the order in step 8 above.
- **Look gain outside 0.4 to 2.0.** The picture shows bands.

## Related

- [Racing game recipe](./racing-game.md)
- [What do you want to make?](../start-here/what-do-you-want.md)
- Genre guides: [camera and screen](../start-here/genre-camera-and-screen.md), [light and glow](../start-here/genre-light-and-glow.md), [surfaces and materials](../start-here/genre-surfaces-and-materials.md).
- [Frame budget](../limits/frame-budget.md), [recommended limits](../limits/recommended-limits.md), [call orders](../start-here/call-orders.md)
- [Licence and credit](../start-here/license-and-credit.md): required when you ship any of this.
