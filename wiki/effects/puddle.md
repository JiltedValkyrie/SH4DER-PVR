---
title: "Puddles [puddle]: wet patches that fill in the rain and dry after"
tags: [effect, puddle, weather, prototype]
updated: 2026-12-04
sources: [include/sh4der_puddle.h, src/sh4der_puddle.c, include/sh4der_splash.h, include/sh4der_fxbase.h, test/puddle_test.c, test/fx_harness.h, README.md "The puddle effect"]
---
# Puddles [puddle]: wet patches that fill in the rain and dry after

**What you will learn:** where the puddles come from, how they grow and dry, and what each setting does.
**For:** a programmer who already has rain or drizzle from the [emitter](emit.md) and wants the ground to get wet.

> **In plain words.** The ground is cut into 2 m squares. A quarter of them get a puddle, picked by a number worked out from where the square is, so the same squares always have one and nothing is stored. You can also put puddles down yourself. While it rains, the puddles grow over a minute; when it stops, they shrink away over three minutes. Where a raindrop lands inside a puddle, a small ring spreads out and fades. A puddle never pokes out past the edge of the rainy area, or in under a roof.

## Try this first

1. At load: `sh4der_puddle_init(&puddle, 7)`. After every `pvr_init`, after the splash setup: `sh4der_puddle_setup(&puddle, &splash)` (it uses the splash atlas; no video memory of its own).
2. Each game step, next to `sh4der_fx_step`: `sh4der_puddle_step(&puddle, &world, w, dt)`, with `w` the weight you draw the rain at. Only this call makes the ground wetter or drier; a puddle record you never step stays dry.
3. Each frame, in the translucent list after the ground and before the rain: `sh4der_puddle_draw(&puddle, &emit, &world, w)`, with the rain's emitter and the same weight.
4. Leave the settings at their defaults first: share 0.25, size 0.8 m, ring 0.2 m, ring alpha 0.4 (`sh4der_puddle_shape`); `SH4DER_PUDDLE_FILL_S` = 60 s, `SH4DER_PUDDLE_DRY_S` = 180 s, `SH4DER_PUDDLE_REACH` = 10 m (ADVISED, NOT RUN; invented starting values, to tune by eye).
5. A puddle in a set place (under a gutter, a dip in the road): `sh4der_puddle_place(&puddle, 0, x, y, z, 1.2f)`.

**NOT RUN on a console.** Header: [sh4der_puddle.h](../../include/sh4der_puddle.h). Guides: [Water and weather](../start-here/genre-water-and-weather.md), [what do you want](../start-here/what-do-you-want.md).

## What it does

- **Where the puddles are.** A square holds a puddle when its number says so (the share setting), at a place inside the square and a size between 0.6 and 1 of the size setting. Up to 16 more are the ones you place, each with its own height, so a puddle can sit on a floor that is not the box's ground.
- **Held inside the weather.** A puddle's size is cut so it fits inside the rainy box it stands in and stays outside every dry box (a roof, a room). Near the soft edge of the rain, it also fades with the rain's strength there.
- **Wetness.** One number from 0 (dry) to 1 (soaked) for the whole record. It climbs toward the rain's strength over `SH4DER_PUDDLE_FILL_S` and falls toward it over `SH4DER_PUDDLE_DRY_S`. A light shower (weight 0.4) leaves puddles at 0.4 of their size.
- **Rings.** Every drop of the emitter that landed less than 0.7 s ago inside a puddle gets a ring that grows and fades. These are the same drops the rain draws, at the same strength. Rain and drizzle make rings; snow, ash and embers do not.
- **The look.** Each puddle is a flat picture lying on the ground, 2 cm up: the splash atlas's ragged blot, in a dark colour. Each ring is the atlas's ring, in a light colour, a little higher. A puddle right under your feet is cut where it meets the camera's near limit instead of being dropped.

## Cost

| Item | Cost | Status |
|---|---|---|
| RAM | 384 B a puddle record (sizeof on a 64-bit host) | COUNTED on the host, 2026-12-04 |
| Video memory | none of its own: the splash atlas | exact |
| TA | 3 to 5 vertices of 32 B a puddle or ring, plus one 32 B header; at most 32 puddles and 32 rings, 10,272 B | exact |
| Standing view, soaked, rain at weight 1 | 7 puddles, 6 rings, 52 vertices, 1,696 B | MEASURED, host |
| Console time and fill | none measured | NOT RUN |

## What the host tests show

`test/puddle_test.c`, on SH4ZAM's software back end (MEASURED, host only):

- A puddle record never stepped sends nothing, with or without an emitter.
- 30 s of full rain gives a wetness of 0.5; 90 s with no rain from soaked gives 0.5; a shower at 0.4 settles at 0.4; a negative, NaN or very long step does what the header says.
- Over 40,000 squares, 9,978 hold a puddle (share 0.25), every radius between 0.6 and 1 of the size.
- In an 18 x 14 m box with a roof in it, every puddle stays inside the box and outside the roof, and some are cut to fit. A placed puddle outside every rainy box is not drawn.
- Over 60 frames of rain and drizzle seen from above, 621 rings, exactly the contacts that landed inside a puddle.
- A puddle under the eye is cut at the near limit and drawn as one strip of 3 to 5 vertices.

## Tuning

The whole table is in README "Puddle tuning".

| Macro | Default | Meaning | Status |
|---|---|---|---|
| `SH4DER_PUDDLE_FILL_S` | 60.0 | Seconds to fill from dry in full rain | ADVISED, NOT RUN |
| `SH4DER_PUDDLE_DRY_S` | 180.0 | Seconds to dry from soaked with no rain | ADVISED, NOT RUN |
| `SH4DER_PUDDLE_REACH` | 10.0 | How far from the eye puddles and rings are drawn, metres | ADVISED, NOT RUN |
| `SH4DER_PUDDLE_RING_LIFE` | 0.7 | How long a ring lasts, seconds | ADVISED, NOT RUN |
| `SH4DER_PUDDLE_MAX_DRAW` | 32 | Most puddles a frame | ADVISED, NOT RUN |
| `SH4DER_PUDDLE_RING_MAX` | 32 | Most rings a frame | ADVISED, NOT RUN |

## Pitfalls

- Step it every game step. The draw never changes the wetness, so a game that forgets the step sees no puddles at all.
- Give the step and the draw the same weight as the rain, or the puddles fill in a dry spell and the rings disagree with the drops.
- Draw after the ground and before the rain, with the world's depth pair (`sh4der_fx_depth`), so the puddles sit on the ground and the rain falls in front of them.
- Call `sh4der_puddle_setup` after `sh4der_splash_setup`, again after every `pvr_init`; a 0 means the splash atlas is not there and nothing is drawn.

## Related

- [Rain splashes [splash]](splash.md): the atlas the puddles are drawn from.
- [Emitter [emit]](emit.md): the rain whose drops ring the puddles.
- [Effect world [fxbase]](fxbase.md): the rainy and dry boxes, and the walk that finds the landings.
- [Effect world camera for the scene [fxcam]](fxcam.md): the near cut the puddles are drawn through.
- [The weather cost run](../../demo/weather/README.md): a night street in rain, splashes and puddles, timed at four weights in TRI and QUAD (NOT RUN on a console).
