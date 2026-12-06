---
title: "RPG, town and adventure: a recipe for the town, the lamps and the walk"
tags: [guide, rpg, adventure, town, game-type, recipe, effect]
updated: 2026-12-06
sources: [include/sh4der_aobake.h, include/sh4der_aomesh.h, include/sh4der_pool.h, include/sh4der_motes.h, include/sh4der_mist.h, include/sh4der_deform.h, include/sh4der_look.h, include/sh4der_psm.h, include/sh4der_psm_a.h, include/sh4der_focus.h, include/sh4der_film.h, include/sh4der_rise.h, README.md, AGENTS.md]
---
# RPG, town and adventure: a recipe for the town, the lamps and the walk

**What you will learn:** how to build one frame of a town, village or ruin walk: baked corners, a sun's shadow, lamp pools, snow, fog, water and screen looks. You will also learn what to cut first and what goes wrong.
**For:** a developer making an RPG, town or adventure game on the Dreamcast who has never used SH4DER-PVR.

A town is mostly still, so its corners can be shaded once at load. It has one sun and some lamps. The sun's shadow must reach the few people who walk about, and each lamp throws a pool on the road. The HUD and dialogue must never drop out. How far each part has been proven is on the [maturity page](../status/maturity.md).

## What you can make

- Dark creases where walls meet floors, with almost no cost each frame.
- A sun shadow under the nearest people, and lamp pools on the road.
- Pollen, dust, fireflies, lanterns that lift off, fog over a pond, snow that keeps footprints.
- Eyes that adapt between indoors and out, a soft focus in a close-up, a worn-film flashback.

## The effects, in the order to add them

1. **Baked corner shading [aobake], [aomesh].** Bake a byte for each vertex at load, then multiply each vertex's ambient light by it. [aobake](../effects/aobake.md) is for boxes and a ground plane; [aomesh](../effects/aomesh.md) is for triangle walls. `SH4DER_AOBAKE_RAYS` 64, `SH4DER_AOBAKE_REACH` 3.0f, `SH4DER_AOBAKE_PUSH` 0.02f. Bake only the static part, because movers stay open. Never bake inside a frame.
2. **Light pools [pool].** A disc for each lamp, 2 to 4 cm above the road. Make two untextured translucent headers at load (depth test on, depth write off, no culling). Limit lamps by distance with `sh4der_pool_reach_make` once a frame; `SH4DER_POOL_REACH` 60.0f and `SH4DER_POOL_FADE_W` 10.0f are street-lamp values, so a town may want its own. Page: [light pools](../effects/pool.md).
3. **Sun shadow.** A sun or other directional light gives shadows through the sun shadow map. For a few people moving about a town, route A (the chip draws each caster flat dark on white and the ground multiplies it) is the usual start, with a fade by distance. `SH4DER_PSM_BIAS_A` 0.02f and `SH4DER_PSM_BIAS_B` 1.5f are the bias settings. Choose between the routes in the [shadows hub](../shadows/README.md). Pages: [sun shadow map](../effects/psm.md), [route A pass](../effects/psm-route-a.md), [tilecut](../effects/tilecut.md) for trimming a small shadow target.
4. **Air.** [Drifting specks](../effects/motes.md) (`max_draw` 96, drawn after the world in the punch-through list), [rising lights](../effects/rise.md) (additive), and a [mist bank](../effects/mist.md) for fog over a pond: `SH4DER_MIST_SLICES` 12, `SH4DER_MIST_OPACITY` 0.7f, `SH4DER_MIST_FEATHER` 2.0f.
5. **Ground and water.** [Dented ground](../effects/deform.md) keeps footprints in snow and closes them in mud (`SH4DER_DEFORM_CELL` 0.25f; refill 0 keeps snow dents). [Water](../effects/water.md) makes a pond or lake; fewer triangles make it cheaper.
6. **Screen looks.** [Exposure and grade](../effects/look.md) (`SH4DER_LOOK_GAIN_HI` 1.5f, `SH4DER_LOOK_LIGHT_S` 2.0f, gain kept between 0.4 and 2.0), [fake focus blur](../effects/focus.md) for a close-up, [old film](../effects/film.md) and [tape wobble](../effects/timebase.md) for a flashback, and [screen warp](../effects/warp.md) for a spell's shockwave.

A torch, a night screen or inner light ([torch](../effects/torch.md), [visor](../effects/visor.md), [holo](../effects/holo.md)) suit a lantern or magic scene.

## The order of one frame

1. At load: bake the static scenery, make the pool headers, fill the look's parameters.
2. Read the screen for the look and step the eye.
3. Draw the shadow target for the people, and wait for it before anything reads it.
4. Stamp feet into the dent grid and read each ground vertex's height.
5. Opaque world: ground, walls, props, people, with each vertex's ambient light multiplied by its baked byte.
6. Translucent list, after the ground: pools, the shadow layer, mist sheets, lamp halos, rising lights.
7. Punch-through list: motes, after the world.
8. Screen layers: focus, the look's grade under the HUD, film, tape bands (no HUD drawn through them).
9. HUD. A full vertex buffer drops the end of the list, so send text early or give it its own room.
10. Frame stamp last, if you use the frame read.

## What to cut first

1. Screen layers: film, tape, focus, warp.
2. Water: fewer triangles.
3. Mist: fewer sheets.
4. Motes: a lower `max_draw`.
5. Light pools: a shorter reach.
6. Shadow tiles: fewer people get one.
7. Keep the baked corners: they cost almost nothing each frame.

## Common mistakes

- **Baking something that moves, or reading the byte as real light.** It multiplies ambient light only.
- **Drawing a pool before the ground, or writing depth from it.**
- **Making the pool reach once for each lamp.** Make it once a frame.
- **Stacking translucent triangles in one tile.** Spread them out.
- **A shadow with no range.** A shadow over a whole town can need more casters and triangles than route A's pass takes (`SH4DER_PSM_A_CASTERS` 4 and `SH4DER_PSM_A_TRIS` 2200 a pass, see [route A pass](../effects/psm-route-a.md)), so give the shadow a range that reaches only the nearest people. See [static lights](../methods/static-lights.md).
- **Cutting one shadow table of two.** Cut every table the pass uses.
- **Drawing the HUD through the tape pass.**

## Related

- [Racing game recipe](./racing-game.md)
- [What do you want to make?](../start-here/what-do-you-want.md), [demo guide](../start-here/demo-guide.md)
- Genre guides: [shadows](../start-here/genre-shadows.md), [light and glow](../start-here/genre-light-and-glow.md), [water and weather](../start-here/genre-water-and-weather.md), [camera and screen](../start-here/genre-camera-and-screen.md).
- [Frame budget](../limits/frame-budget.md), [recommended limits](../limits/recommended-limits.md)
- [Licence and credit](../start-here/license-and-credit.md): required when you ship any of this.
