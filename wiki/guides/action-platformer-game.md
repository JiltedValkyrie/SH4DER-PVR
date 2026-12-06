---
title: "Third-person action and platformer: a recipe for the hero, the world and the glow"
tags: [guide, action, platformer, game-type, recipe, effect]
updated: 2026-12-06
sources: [include/sh4der_pool.h, include/sh4der_guard.h, include/sh4der_frame.h, include/sh4der_glow.h, include/sh4der_shafts.h, include/sh4der_look.h, include/sh4der_aobake.h, include/sh4der_spark.h, include/sh4der_psm.h, include/sh4der_bloom.h, include/sh4der_blade.h, include/sh4der_holo.h, include/sh4der_motes.h, include/sh4der_rise.h, include/sh4der_uvwarp.h, include/sh4der_sss.h, include/sh4der_trail.h, include/sh4der_taa.h, README.md, AGENTS.md]
---
# Third-person action and platformer: a recipe for the hero, the world and the glow

**What you will learn:** how to build one frame of a third-person action or platformer game: a hero with a shadow, glowing items, and rooms with corner shading. You will also learn what to cut first and what goes wrong.
**For:** a developer making a game like this on the Dreamcast who has never used SH4DER-PVR.

Your hero is a skinned body: a mesh that bends over bones. He is opaque and needs a shadow. Glowing items, animals, plants and water sit beside him. The camera follows him, so the picture changes every frame. Rooms and ruins stay still, so their corner shading can be baked at load. How far each part has been proven is on the [maturity page](../status/maturity.md).

## What you can make

- A soft shadow under the hero, or a real sun shadow with his shape.
- A glowing sword or power rod, with a glow round its tip.
- A crystal or spirit with a breathing light inside.
- Flags and force fields that ripple, leaves and ears that glow with the sun behind.
- Pollen, dust, lanterns that lift off and settle as stars, sun shapes through trees.

## The effects, in the order to add them

1. **A shadow under the hero [pool].** The simplest is a blob: a disc of 8 triangles from [light pools](../effects/pool.md), colour 0, alpha 0.50 by day and 0.25 at night, centre lifted 2 to 4 cm. At load make one untextured translucent header (source alpha blending, depth test on, depth write off, no culling). Each frame, after the ground, call `sh4der_pool_disc` with the centre under his feet, transform the fan with your own matrix, test each triangle with `sh4der_tri_area_ok`, and send it.
2. **Baked corner shading [aobake].** Contact shadow in rooms, baked at load. `SH4DER_AOBAKE_RAYS` 64, `SH4DER_AOBAKE_REACH` 3.0f, `SH4DER_AOBAKE_PUSH` 0.02f. Page: [baked corner shading](../effects/aobake.md).
3. **Glowing items.** [Glowing tubes](../effects/blade.md) for a sword or rod (`SH4DER_BLADE_PERIOD` 192, `SH4DER_BLADE_PULSES` 2; give each blade its own phase). [Mesh bloom](../effects/bloom.md) puts a glow round its tip with no frame read (`SH4DER_BLOOM_TIP` 0.90f, `SH4DER_BLOOM_DISC_RADIUS` 0.14f). [Inner light](../effects/holo.md) is a breathing glow inside a crystal or spirit (`SH4DER_HOLO_BASE` 0.60f, `SH4DER_HOLO_AMP` 0.40f, `SH4DER_HOLO_BODY` 0.62f).
4. **Surfaces that move or glow.** [Texture ripple](../effects/uvwarp.md) for a flag or force field; fade its weight to 0 at both ends. [Light through thin parts](../effects/sss.md) makes leaves and ears glow with the sun behind; pass a shadow term so it does not glow in shade. Leaf starting values are in the table at [light through thin parts](../effects/sss.md#starting-values-per-material).
5. **Air.** [Specks](../effects/motes.md) (`max_draw` 96, at most `SH4DER_MOTES_DRAW_MAX` 128, drawn in the punch-through list after the world), [rising lights](../effects/rise.md) (`SH4DER_RISE_TWINKLE_IN` 1.0f seconds), [sparks](../effects/spark.md) for hit sparks and halos (`SH4DER_SPARK_MAX` 24).
6. **A real sun shadow.** For a hero's own shape on the ground use the sun shadow map and choose a route from the [shadows hub](../shadows/README.md). `SH4DER_PSM_BIAS_A` 0.02f and `SH4DER_PSM_BIAS_B` 1.5f are the bias settings. Route A has no self-shadowing. Page: [sun shadow map](../effects/psm.md).
7. **Screen looks.** [Exposure and grade](../effects/look.md) (`SH4DER_LOOK_GAIN_HI` 1.5f, `SH4DER_LOOK_LIGHT_S` 2.0f, `SH4DER_LOOK_DARK_S` 6.0f; gain kept between 0.4 and 2.0). [Screen bloom](../effects/glow.md) (`SH4DER_GLOW_THRESHOLD` 0.62f, `SH4DER_GLOW_POWER` 2, `SH4DER_GLOW_STRENGTH` 0.45f; never draw the darken without the bloom). [Dark shafts](../effects/shafts.md) for sun shapes through trees (`SH4DER_SHAFTS_NEAR` 0.25f, `SH4DER_SHAFTS_FAR` 0.9f).

[Motion blur](../effects/trail.md) and [smooth edges over time](../effects/taa.md) blend whole-screen history layers, so use them only where the frame has room for the extra full-screen layers (see [frame budget](../limits/frame-budget.md)).

## The order of one frame

1. Read last frame's picture for the look, the glow and the shafts.
2. Per-frame maths: blade and holo `prepare`, the sss light direction, and the pool, spark, motes and rise calls.
3. Draw any shadow target and finish it before the screen scene.
4. Opaque ground, props, then the hero. His skin runs on the processor before the send.
5. Motes, if masked, in the punch-through list.
6. Translucent list, after the world: blob shadow, light pools, the glowing tubes and their mesh bloom, sparks, rising lights.
7. Dark shafts, look layers, then glow, under the HUD.
8. The HUD. Anything that must not glow sits under the glow threshold or is drawn after the glow.
9. `sh4der_frame_stamp_draw` last, then `sh4der_frame_read`. Take the gain and the glow off the read with `sh4der_frame_degain` and `sh4der_glow_unfeed`.

## What to cut first

1. Glow's ray copies (`SH4DER_GLOW_RAYS`).
2. Fewer specks: lower `max_draw`.
3. Shafts off.
4. The hero's detail overlay, if you have one.
5. Shadow target down to blobs.
6. Grade layers off.
7. Screen bloom off.
8. A shorter pool reach.

## Common mistakes

- **Drawing a pool before the ground, or writing depth from it.**
- **Making the pool reach once for each lamp.** Make it once a frame.
- **Piling translucent quads into one tile.** Spread them out.
- **An unaligned 4-byte write.** It stops a console. A triangle with no screen area draws bright lines.
- **Baking inside a frame.** Bake at load.
- **A sleeping render-done wait every frame.** Follow the wait rules in [AGENTS.md](../../AGENTS.md).
- **An emulator reads the frame black.** Judge the frame read on a console.

## Related

- [Racing game recipe](./racing-game.md)
- [What do you want to make?](../start-here/what-do-you-want.md), [call orders](../start-here/call-orders.md), [effect index](../effects/README.md)
- Genre guides: [light and glow](../start-here/genre-light-and-glow.md), [surfaces](../start-here/genre-surfaces-and-materials.md), [shadows](../start-here/genre-shadows.md), [camera](../start-here/genre-camera-and-screen.md).
- [Frame budget](../limits/frame-budget.md), [budgets](../limits/budgets.md), [recommended limits](../limits/recommended-limits.md)
- [Licence and credit](../start-here/license-and-credit.md): required when you ship any of this.
