---
title: "RPG, town and adventure: a recipe for the town, the lamps and the walk"
tags: [guide, rpg, adventure, town, game-type, recipe, effect]
updated: 2026-12-06
sources: [include/sh4der_aobake.h, include/sh4der_aomesh.h, include/sh4der_pool.h, include/sh4der_motes.h, include/sh4der_mist.h, include/sh4der_deform.h, include/sh4der_look.h, include/sh4der_psm.h, include/sh4der_psm_a.h, include/sh4der_focus.h, include/sh4der_film.h, include/sh4der_rise.h, README.md, AGENTS.md]
---
# RPG, town and adventure: a recipe for the town, the lamps and the walk

**What you will learn:** how to build one frame of a town, village or ruin walk: baked corners, a sun's shadow, lamp pools, snow, fog, water and screen looks. You will also learn what to cut first and what goes wrong.
**For:** a developer making an RPG, town or adventure game on the Dreamcast who has never used SH4DER-PVR.

A town is mostly still, so its corners can be shaded once at load. It has one sun and some lamps. The sun's shadow must reach the few people who walk about, and each lamp throws a pool of light on the road. The HUD and dialogue must never drop out. The [maturity page](../status/maturity.md) lists how much testing each part has had.

## What you can make

- Dark creases where walls meet floors, with almost no cost each frame.
- A sun shadow under the nearest people, and lamp pools on the road.
- Pollen, dust, fireflies, lanterns that lift off, fog over a pond, and snow that keeps footprints.
- Eyes that adapt between indoors and out, a soft focus in a close-up, and a worn-film flashback.

## The effects, in the order to add them

1. **Baked corner shading [aobake], [aomesh].** At load, bake one byte for each vertex. Then multiply each vertex's ambient light by its byte. [aobake](../effects/aobake.md) is for boxes and a ground plane. [aomesh](../effects/aomesh.md) is for triangle walls. Defaults: `SH4DER_AOBAKE_RAYS` 64, `SH4DER_AOBAKE_REACH` 3.0f, `SH4DER_AOBAKE_PUSH` 0.02f. Bake only the static part, because things that move stay open. Never bake inside a frame.
2. **Light pools [pool].** A disc for each lamp, lifted 2 to 4 cm above the road at car scale. Scale that lift to your town's own units. At load, make two untextured translucent headers (depth test on, depth write off, no culling). Limit lamps by distance by calling `sh4der_pool_reach_make` once per frame. `SH4DER_POOL_REACH` 60.0f and `SH4DER_POOL_FADE_W` 10.0f are street-lamp values, so a town may want its own. Page: [light pools](../effects/pool.md).
3. **Sun shadow.** A sun or other directional light gives shadows through the sun shadow map. For a few people moving about a town, start with route A, with a fade by distance. In route A the graphics chip draws each shadow caster flat dark on white, and the ground then multiplies by that picture. `SH4DER_PSM_BIAS_A` 0.02f and `SH4DER_PSM_BIAS_B` 1.5f are the bias settings. Choose between the routes in the [shadows hub](../shadows/README.md). Pages: [sun shadow map](../effects/psm.md), [route A pass](../effects/psm-route-a.md), and [tilecut](../effects/tilecut.md) for trimming a small shadow target.
4. **Air.** Three effects:
   - [Drifting specks](../effects/motes.md) (`max_draw` 96), drawn after the world in the punch-through list.
   - [Rising lights](../effects/rise.md), drawn additively.
   - A [mist bank](../effects/mist.md) for fog over a pond: `SH4DER_MIST_SLICES` 12, `SH4DER_MIST_OPACITY` 0.7f, `SH4DER_MIST_FEATHER` 2.0f.
5. **Ground and water.** [Dented ground](../effects/deform.md) keeps footprints in snow and closes them in mud (`SH4DER_DEFORM_CELL` 0.25f; a refill of 0 keeps snow dents). [Water](../effects/water.md) makes a pond or lake. Fewer triangles make it cheaper.
6. **Screen looks.**
   - [Exposure and grade](../effects/look.md): `SH4DER_LOOK_GAIN_HI` 1.5f, `SH4DER_LOOK_LIGHT_S` 2.0f, and keep the gain between 0.4 and 2.0.
   - [Fake focus blur](../effects/focus.md) for a close-up.
   - [Old film](../effects/film.md) and [tape wobble](../effects/timebase.md) for a flashback.
   - [Screen warp](../effects/warp.md) for a spell's shockwave.

A torch, a night screen or an inner light ([torch](../effects/torch.md), [visor](../effects/visor.md), [holo](../effects/holo.md)) suit a lantern or magic scene.

## The order of one frame

1. At load: bake the static scenery, make the pool headers and fill in the look's parameters.
2. Read the picture on screen for the look (a [frame read](../effects/frame.md) takes a grid of colour samples from it), then step the eye. The eye eases its gain (the brightness the look lays over the picture) toward the light it reads: fast into light and slow into dark.
3. Draw the shadow target for the people, and wait for it to finish before anything reads it.
4. Press each foot into the dent grid with `sh4der_deform_stamp`. The dent grid is a grid of square cells that records how far the ground is pressed down at each one. Then read each ground vertex's height from it with `sh4der_deform_height`.
5. Opaque world: ground, walls, props and people. Multiply each vertex's ambient light by its baked byte.
6. Translucent list, after the ground: pools, the shadow layer, mist sheets, lamp halos and rising lights.
7. Punch-through list: motes, after the world.
8. Screen layers: focus, the look's grade (under the HUD), film, and tape bands. Draw no HUD through the tape bands.
9. HUD. A full vertex buffer drops the end of the list, so send text early or give it its own room.
10. Draw the frame stamp last, if you use the frame read. The stamp is a small coloured block in the top left corner that marks which frame it is, so the read knows which frame it found.

## What to cut first

Cut in this order:

1. Screen layers: film, tape, focus and warp.
2. Water: use fewer triangles.
3. Mist: use fewer sheets.
4. Drifting specks (the motes effect): use a lower `max_draw`.
5. Light pools: use a shorter reach.
6. Shadow tiles (a small square of shadow picture for one person): give one to fewer people.
7. Keep the baked corners. They cost almost nothing each frame.

## Common mistakes

- **Baking something that moves, or reading the byte as real light.** The byte multiplies ambient light only.
- **Drawing a pool before the ground, or writing depth from it.**
- **Making the pool reach for each lamp.** Make it once per frame.
- **Stacking translucent triangles in one tile.** A screen tile is one 32 by 32 pixel square of the screen, and the graphics chip works through the screen a tile at a time. Spread the translucent triangles out.
- **A shadow with no range.** A shadow over a whole town can need more casters and triangles than route A's pass takes (`SH4DER_PSM_A_CASTERS` 4 and `SH4DER_PSM_A_TRIS` 2200 per pass, see [route A pass](../effects/psm-route-a.md)). Give the shadow a range that reaches only the nearest people. See [static lights](../methods/static-lights.md).
- **Cutting one tile table of two.** A tile table is the graphics chip's list of which screen tiles to draw. KallistiOS keeps two tile tables and flips between them at each render. Cut every table the pass uses.
- **Drawing the HUD through the tape bands.**

## Related

- [Racing game recipe](./racing-game.md)
- [What do you want to make?](../start-here/what-do-you-want.md), [demo guide](../start-here/demo-guide.md)
- Genre guides: [shadows](../start-here/genre-shadows.md), [light and glow](../start-here/genre-light-and-glow.md), [water and weather](../start-here/genre-water-and-weather.md), [camera and screen](../start-here/genre-camera-and-screen.md).
- [Frame budget](../limits/frame-budget.md), [recommended limits](../limits/recommended-limits.md)
- [Licence and credit](../start-here/license-and-credit.md): required when you ship any of this.
