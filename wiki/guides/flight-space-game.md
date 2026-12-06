---
title: "Flight and space: a recipe for the sun, the clouds and the speed"
tags: [guide, flight, space, game-type, recipe, effect]
updated: 2026-12-06
sources: [include/sh4der_glow.h, include/sh4der_bloom.h, include/sh4der_spark.h, include/sh4der_bolt.h, include/sh4der_look.h, include/sh4der_trail.h, include/sh4der_warp.h, include/sh4der_water.h, include/sh4der_hexheat.h, include/sh4der_cloudvolume.h, include/sh4der_lens.h, include/sh4der_motes.h, include/sh4der_rise.h, README.md, AGENTS.md]
---
# Flight and space: a recipe for the sun, the clouds and the speed

**What you will learn:** which effects suit a flight or space game, the order to add them, what to cut when the frame is slow, and what goes wrong.
**For:** a developer making a flight or space game on the Dreamcast who has never used SH4DER-PVR.

A flying ship needs a bright sun, engine glow, sparks from guns and hits, a sense of speed, shimmering hot air, a sea or cloud deck below, and eyes that adjust from sunlight into dark space. Most of these are full-screen layers or lots of small bright quads, so the frame budget is the hard part. Count your full-screen layers and keep the rest small. How far each part has been proven is on the [maturity page](../status/maturity.md).

## What you can make

- Engine nozzles with a soft glow, and tracers and exhaust sparks.
- A sun that bleeds light into the picture, with rays.
- Speed: motion blur, a boost shockwave, radial blur.
- A cloud deck to fly through, or a sea below.
- Heat shimmer over a hot horizon.
- Eyes that adapt from bright to dark.

## The effects, in the order to add them

1. **Sparks and tracers [spark].** Exhaust, tracers and hit flashes from a pool of 24 quads (`SH4DER_SPARK_MAX`). Load an atlas with no alpha, `sh4der_spark_init`, `sh4der_spark_reset`. On a shot, `sh4der_spark_streak` for a tracer with `SH4DER_SPARK_KEEP`, or `sh4der_spark_billboard` for a flash. Each frame `sh4der_spark_update`, then `sh4der_spark_draw` in the translucent list after the world. Page: [sparks](../effects/spark.md).
2. **Mesh bloom [bloom].** Glow on an engine nozzle, a sun disc or a lamp, with no frame read. `sh4der_bloom_rings` makes a round glow with its own level for each ring. Draw it additively, depth test on, no depth write. Page: [mesh bloom](../effects/bloom.md).
3. **Screen bloom and rays [glow].** The bright parts of the frame bleed light, and rays fan out from the sun. It needs the frame read. Start with `SH4DER_GLOW_THRESHOLD` 0.62, `SH4DER_GLOW_POWER` 2, `SH4DER_GLOW_STRENGTH` 0.45, `SH4DER_GLOW_RADIUS` 0.5, `SH4DER_GLOW_DARKEN_MAX` 0.25, and `SH4DER_GLOW_RAYS` 4 only when the sun is in view. Rays fade out when the sun is more than `SH4DER_GLOW_SUN_EDGE` 0.25 screen heights off screen. Step by step: [god rays](./god-rays.md). Page: [screen bloom](../effects/glow.md).
4. **Exposure and grade [look].** The eye adjusts from sun to dark. `SH4DER_LOOK_LIGHT_S` 2.0 and `SH4DER_LOOK_DARK_S` 6.0 seconds. Keep the gain between 0.4 and 2.0. Hold the eye while a light of the game's own is lit, such as a flashlight. Page: [exposure and grade](../effects/look.md).
5. **Screen overlays [lens].** A flash on a hit and a dark vignette. Page: [screen overlays](../effects/lens.md).
6. **Speed: motion blur [trail] and warp.** Trail blends the frame before over this one (`SH4DER_TRAIL_COPIES` 3 (the header allows 2 or 3); `SH4DER_TRAIL_SHIFT_MAX` 8 pixels). Warp gives a shockwave ring, heat wobble and radial speed blur from the frame as a texture. Pages: [motion blur](../effects/trail.md), [screen warp](../effects/warp.md).
7. **Clouds [cloudvolume].** A cloud deck marched on the processor into a small buffer drawn as one quad. `SH4DER_CLOUDVOLUME_STEPS` 16 by default, `SH4DER_CLOUDVOLUME_MAX_STEPS` 64. Page: [cloud deck](../effects/cloudvolume.md).
8. **Sea [water].** Directional waves, reflection and light through crests. See [water](../effects/water.md) and the sea demo's notes in `demo/OCEAN.md`.
9. **Heat shimmer [hexheat].** A honeycomb of small hexagons that shimmers over a hot far horizon. It needs a second draw of the far world into a band of a target. Know before use: the field is stripes, and at one driving speed they stand still. Page: [heat haze hexagons](../effects/hexheat.md).
10. **Specks and lightning [motes], [bolt].** Dust or embers in space (`max_draw` 96, at most `SH4DER_MOTES_DRAW_MAX` 128), and a weapon's arc (`SH4DER_BOLT_STRANDS` 4). Pages: [specks](../effects/motes.md), [lightning](../effects/bolt.md).

Rising lights suit lanterns, candles, fireflies and embers ([rise](../effects/rise.md)).

## The order of one frame

1. Read the last picture for the look, glow and trail.
2. Do the maths: the look's eye step, the glow's upload, the spark update, the motes collect, the bolt re-roll.
3. Render target passes, such as the hexagon band. They finish before the screen scene starts.
4. Opaque world: sky, sea, ground, ship. The cloud deck is one quad over its own sky, so draw it after the sky and check it does not cover the ship.
5. Punch-through list: motes, after the world.
6. Translucent list: mesh bloom, sparks, bolts, hexagons, after the world. Keep sprites spread out.
7. Full-screen layers: screen bloom (its bloom, halo, then rays), the look's grade, trail, the lens flash, the warp. Count them.
8. HUD last. The look and lens layers sit under it.

## What to cut first

1. Glow rays: do not call `sh4der_glow_draw_rays`.
2. Trail down to 2 copies, then off.
3. Screen bloom off, with mesh bloom kept for engine glow.
4. Fewer grade layers.
5. Fewer cloud steps, then no cloud deck.
6. Warp only in the frames that need it.
7. Sparks, bolts, motes and mesh bloom last: they are small.

## Common mistakes

- **The glow feeds itself.** Take your own glow and gain off the read with `sh4der_glow_unfeed` and `sh4der_frame_degain`.
- **Darken without bloom.** It lowers the scene's mean brightness.
- **Trail and colour fringe in one scene.** They share one stride register. Trail also needs 640 x 480, no anti-aliasing mode 2X and dithering off.
- **Many translucent shapes in one tile.** Spread sparks, motes and lamps out.
- **Sprites in the wrong list or drawn before the world,** or quads sent without `sh4der_tri_area_ok`.
- **The eye chases itself** if its read still holds last frame's gain.
- **Hexagons:** keep near things out of the band, and do not draw the hexagons nearer than the band's cut.
- **Motes drawn before the world.** Their list writes depth.
- **Water:** the header does not check the wave pointer for NULL.

## Related

- [Racing game recipe](./racing-game.md)
- [What do you want to make?](../start-here/what-do-you-want.md)
- Genre guides: [light and glow](../start-here/genre-light-and-glow.md), [water and weather](../start-here/genre-water-and-weather.md), [camera and screen](../start-here/genre-camera-and-screen.md).
- [Frame budget](../limits/frame-budget.md), [budgets](../limits/budgets.md), [recommended limits](../limits/recommended-limits.md)
- [Licence and credit](../start-here/license-and-credit.md): required when you use this library in a game.
