---
title: "Flight and space: a recipe for the sun, the clouds and the speed"
tags: [guide, flight, space, game-type, recipe, effect]
updated: 2026-12-06
sources: [include/sh4der_glow.h, include/sh4der_bloom.h, include/sh4der_spark.h, include/sh4der_bolt.h, include/sh4der_look.h, include/sh4der_trail.h, include/sh4der_ca.h, include/sh4der_warp.h, include/sh4der_water.h, include/sh4der_hexheat.h, include/sh4der_cloudvolume.h, include/sh4der_lens.h, include/sh4der_motes.h, include/sh4der_rise.h, README.md, AGENTS.md]
---
# Flight and space: a recipe for the sun, the clouds and the speed

**What you will learn:** which effects suit a flight or space game, the order to add them, what to cut when the frame is slow, and what goes wrong.
**For:** a developer making a flight or space game on the Dreamcast who has never used SH4DER-PVR.

A flying ship needs a bright sun, engine glow, sparks from guns and hits, a sense of speed, shimmering hot air, a sea or cloud deck below, and eyes that adjust from sunlight into dark space. Most of these are full-screen layers or lots of small bright quads, so the frame budget is the hard part. Count your full-screen layers and keep everything else small. The [maturity page](../status/maturity.md) lists how much testing each part has had.

## What you can make

- Engine nozzles with a soft glow, and tracers and exhaust sparks.
- A sun that bleeds light into the picture, with rays.
- Speed: motion blur, a boost shockwave, radial blur.
- A cloud deck to fly through, or a sea below.
- Heat shimmer over a hot horizon.
- Eyes that adapt from bright to dark.

## The effects, in the order to add them

1. **Sparks and tracers [spark].** Exhaust, tracers and hit flashes, drawn from a pool of 24 quads (`SH4DER_SPARK_MAX`).
   - At load, load an atlas with no alpha, then call `sh4der_spark_init` and `sh4der_spark_reset`.
   - On a shot, call `sh4der_spark_streak` with `SH4DER_SPARK_KEEP` for a tracer, or `sh4der_spark_billboard` for a flash.
   - Each frame, call `sh4der_spark_update`. Then call `sh4der_spark_draw` in the translucent list, after the world.
   - Page: [sparks](../effects/spark.md).
2. **Mesh bloom [bloom].** Glow on an engine nozzle, a sun disc or a lamp, with no frame read. `sh4der_bloom_rings` makes a round glow with its own level for each ring. Draw it additively, with depth test on and depth write off. Page: [mesh bloom](../effects/bloom.md).
3. **Screen bloom and rays [glow].** The bright parts of the frame bleed light, and rays fan out from the sun. It needs the frame read. Page: [screen bloom](../effects/glow.md). Step by step: [god rays](./god-rays.md). Start with these settings:

   | Setting | Value |
   |---|---|
   | `SH4DER_GLOW_THRESHOLD` | 0.62 |
   | `SH4DER_GLOW_POWER` | 2 |
   | `SH4DER_GLOW_STRENGTH` | 0.45 |
   | `SH4DER_GLOW_RADIUS` | 0.5 |
   | `SH4DER_GLOW_DARKEN_MAX` | 0.25 |
   | `SH4DER_GLOW_RAYS` | 4, and only when the sun is in view |

   Rays fade out when the sun is more than `SH4DER_GLOW_SUN_EDGE` (0.25 screen heights) off screen.
4. **Exposure and grade [look].** The eye adjusts from sun to dark. `SH4DER_LOOK_LIGHT_S` is 2.0 seconds and `SH4DER_LOOK_DARK_S` is 6.0 seconds. Keep the gain between 0.4 and 2.0. Hold the eye still while a light of the game's own is lit, such as a flashlight. Page: [exposure and grade](../effects/look.md).
5. **Screen overlays [lens].** A flash on a hit and a dark vignette. Page: [screen overlays](../effects/lens.md).
6. **Speed: motion blur [trail] and warp.**
   - Trail blends the previous frame over this one. `SH4DER_TRAIL_COPIES` is 3 (the header allows 2 or 3) and `SH4DER_TRAIL_SHIFT_MAX` is 8 pixels.
   - Warp uses the frame as a texture. It gives a shockwave ring, a heat wobble and a radial speed blur.
   - Pages: [motion blur](../effects/trail.md), [screen warp](../effects/warp.md).
7. **Clouds [cloudvolume].** A cloud deck that the processor marches through into a small buffer, which is then drawn as one quad. `SH4DER_CLOUDVOLUME_STEPS` is 16 by default and `SH4DER_CLOUDVOLUME_MAX_STEPS` is 64. Page: [cloud deck](../effects/cloudvolume.md).
8. **Sea [water].** Directional waves, reflection and light through crests. See [water](../effects/water.md) and the sea demo's notes in `demo/OCEAN.md`.
9. **Heat shimmer [hexheat].** A honeycomb of small hexagons that shimmers over a hot far horizon. It needs a second draw of the far world into a band of a render target. Know before you use it: the field is made of stripes, and they stand still only when the camera moves forward at one particular speed. Page: [heat haze hexagons](../effects/hexheat.md).
10. **Specks and lightning [motes], [bolt].** Motes are dust or embers drifting in space (`max_draw` 96, at most `SH4DER_MOTES_DRAW_MAX` 128). Bolts are jagged strands of light drawn from one point, with forks, such as a weapon's arc (`SH4DER_BOLT_STRANDS` 4). Pages: [specks](../effects/motes.md), [lightning](../effects/bolt.md).

Rising lights suit lanterns, candles, fireflies and embers. See [rise](../effects/rise.md).

## The order of one frame

1. Read the last picture for the look, glow and trail.
2. Do the maths: the look's eye step (one step of the eye's adjustment to the picture's brightness), the glow's upload (building the small bright map from the frame read and sending it to the graphics chip), the spark update, the motes collection (keeping the brightest specks on screen, up to `max_draw`) and the bolt re-roll (drawing the bolt's branches again, a few times a second).
3. Draw render target passes (pictures drawn off screen that a later step uses), such as the hexagon band (the strip of the far world that the hexagons sample). They must finish before the screen scene starts.
4. Opaque world: sky, sea, ground and ship. The cloud deck is drawn as one flat quad (a shape with four corners) that lies over the sky, so draw it after the sky. Check that it does not cover the ship.
5. Punch-through list: motes, after the world.
6. Translucent list, after the world: mesh bloom, sparks, bolts and hexagons. Keep the sprites spread out.
7. Full-screen layers: screen bloom (the bright parts added over the picture, then the wide soft halo, then the sun's rays), the look's grade, trail, the lens flash and the warp. Count them.
8. HUD last. The look and lens layers sit under it.

## What to cut first

Cut in this order:

1. Glow rays: do not call `sh4der_glow_draw_rays`.
2. Trail down to 2 copies, then off.
3. Screen bloom off, keeping mesh bloom for engine glow.
4. Fewer grade layers.
5. Fewer cloud steps, then no cloud deck.
6. Warp only in the frames that need it.
7. Sparks, bolts, motes and mesh bloom last, because they are small.

## Common mistakes

- **The glow feeds itself.** Take your own glow and gain out of the frame read with `sh4der_glow_unfeed` and `sh4der_frame_degain`.
- **Darken without bloom.** This lowers the scene's mean brightness.
- **Trail and colour fringe in one scene.** Trail (motion blur) and colour fringe (chromatic aberration, the red, green and blue fringes a cheap lens leaves at the corners of a picture) both use the PVR's stride register, the setting for how many bytes lie from the start of one row of a picture to the next. Never use both at once. Trail also needs 640 x 480, no anti-aliasing mode 2X and dithering off.
- **Many translucent shapes in one tile.** Spread sparks, motes and lamps out.
- **Sprites in the wrong list, or drawn before the world.** Also check that quads are sent through `sh4der_tri_area_ok`.
- **The eye chases itself.** This happens when the exposure reads a frame that still has last frame's gain in it.
- **Hexagons.** Keep near things out of the band (the strip of the far world from step 3), and do not draw the hexagons nearer than the band's near cut, which is the nearest distance the band covers.
- **Motes drawn before the world.** Their list writes depth.
- **Water.** The water header does not check that the wave table is not NULL. NULL is the pointer value that means there is no table.

## Related

- [Racing game recipe](./racing-game.md)
- [What do you want to make?](../start-here/what-do-you-want.md)
- Genre guides: [light and glow](../start-here/genre-light-and-glow.md), [water and weather](../start-here/genre-water-and-weather.md), [camera and screen](../start-here/genre-camera-and-screen.md).
- [Frame budget](../limits/frame-budget.md), [budgets](../limits/budgets.md), [recommended limits](../limits/recommended-limits.md)
- [Licence and credit](../start-here/license-and-credit.md): required when you use this library in a game.
