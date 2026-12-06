---
title: "Puddles [puddle]: wet patches that fill in the rain and dry after"
tags: [effect, puddle, weather]
updated: 2026-12-06
sources: [include/sh4der_puddle.h, src/sh4der_puddle.c, include/sh4der_splash.h, include/sh4der_fxbase.h, include/sh4der_emit.h, test/puddle_test.c, test/fx_harness.h, README.md "The puddle effect"]
---
# Puddles [puddle]: wet patches that fill in the rain and dry after

**What you will learn:** where the puddles come from, how they grow and dry, how to wire the calls in order, and what each setting does.
**For:** a programmer who already has rain or drizzle from the [emitter](emit.md) and wants the ground to get wet.

> **In plain words.** The ground is cut into 2 m squares. A quarter of them get a puddle, picked by a number worked out from where the square is, so the same squares always have one and nothing is stored. You can also put puddles down yourself. While it rains, the puddles grow over a minute; when it stops, they shrink away over three minutes. Where a raindrop lands inside a puddle, a small ring spreads out and fades. A puddle never pokes out past the edge of the rainy area, or in under a roof.

## What it looks like

Dark flat patches lying on the ground, a little above it, with soft edges. While rain falls on them, light rings spread out from each drop that lands inside a puddle and fade away. A puddle right under the player's feet is cut where it meets the camera's near limit, so it is not dropped.

## How it works

- **Where the puddles are.** A lattice square holds a puddle when its hashed number is under the share setting. The puddle sits at a place inside the square, with a size between 0.6 and 1 of the size setting. You can also place up to 16 puddles yourself, each with its own height, so a puddle can sit on a floor that is not the box's ground.
- **Held inside the weather.** A puddle's radius is cut so it fits inside the wet box it stands in and stays outside every dry box, such as a roof or a room.
- **Wetness.** One number from 0 (dry) to 1 (soaked) for the whole record. It rises toward the rain's weight over `SH4DER_PUDDLE_FILL_S` and falls toward it over `SH4DER_PUDDLE_DRY_S`. A puddle's radius is its size times the wetness, so a light shower leaves small puddles.
- **Rings.** Each drop of the emitter that landed under `SH4DER_PUDDLE_RING_LIFE` seconds ago, inside a puddle, gets a ring that grows and fades. These are the same drops the rain draws, at the same weight. Only an emitter whose contacts are RINGS or SPLASH rings a puddle. The RAIN and DRIZZLE presets are those.
- **The look.** Each puddle is a flat picture on the ground, lifted by `SH4DER_PUDDLE_LIFT`, the splash atlas's ragged blot in the puddle colour. Each ring is the atlas's ring in the ring colour.

## How to add it

Header: [sh4der_puddle.h](../../include/sh4der_puddle.h). Guides: [Water and weather](../start-here/genre-water-and-weather.md) and [what do you want](../start-here/what-do-you-want.md).

1. **At load: the record.** `sh4der_puddle_init(&puddle, seed)`. The seed (an int) picks which squares hold puddles. It sets the defaults: share 0.25, size 0.8 m, ring 0.2 m, ring alpha 0.4.
2. **At load: the splash record.** Set up the splash record first (`sh4der_splash_init(&splash, seed)` and then `sh4der_splash_setup(&splash)` after every `pvr_init`). The puddles draw from its atlas.
3. **After every `pvr_init`, after the splash setup:** `sh4der_puddle_setup(&puddle, &splash)`. It returns 1 when the header is compiled. It returns 0 when the splash record has no atlas, and then nothing is drawn. The puddle holds no video memory of its own.
4. **Optional: the look.** `sh4der_puddle_shape(&puddle, share, size, ring, alpha)`, `sh4der_puddle_colour(&puddle, r, g, b, a)` and `sh4der_puddle_ring_colour(&puddle, r, g, b)`. Each value is held to its range.
5. **Optional: placed puddles.** `sh4der_puddle_place(&puddle, index, cx, cy, cz, radius)`. `index` is 0 .. 15, `cy` is the ground's height, and `radius` (metres, held to 0 .. 5) is the radius when fully wet. A radius of 0 takes the puddle away.
6. **Each game step, next to `sh4der_fx_step`:** `sh4der_puddle_step(&puddle, &world, rain, dt)`. `rain` is the weight you draw the rain at, 0 to 1. Only this call moves the wetness. A record that is never stepped stays dry and draws nothing.
7. **Each frame, in the translucent list, after the ground and before the rain:** `sh4der_puddle_draw(&puddle, &emit, &world, weight)`. Pass the rain's emitter, and the same `weight` you stepped with. It returns the puddles and rings it drew. Do not open or close a list around the call.

## Settings

| Macro | Default | What it does |
|---|---|---|
| `SH4DER_PUDDLE_FILL_S` | 60.0 | Seconds for the wetness to rise from 0 to 1 in full rain. |
| `SH4DER_PUDDLE_DRY_S` | 180.0 | Seconds for the wetness to fall from 1 to 0 with no rain. |
| `SH4DER_PUDDLE_REACH` | 10.0 | Puddles and rings are drawn out to this distance from the eye, in metres. |
| `SH4DER_PUDDLE_FADE_W` | 2.0 | Width, in metres, of the fade that ends at the reach. |
| `SH4DER_PUDDLE_RING_LIFE` | 0.7 | How long a ring lasts, in seconds. |
| `SH4DER_PUDDLE_MAX_DRAW` | 32 | Most puddles one draw sends. |
| `SH4DER_PUDDLE_RING_MAX` | 32 | Most rings one draw sends. |
| `SH4DER_PUDDLE_CELL` | 2.0 | Side of a hashed spot's square, in metres. |
| `SH4DER_PUDDLE_PLACED` | 16 | Placed puddles a record holds (index 0 .. 15). |
| `SH4DER_PUDDLE_LIFT` | 0.02 | Height of a puddle over its ground, in metres. |
| `SH4DER_PUDDLE_MIN_R` | 0.05 | A puddle smaller than this radius is not drawn, in metres. |
| `SH4DER_PUDDLE_NEAR` | 0.1 | The view depth, in metres, a quad is cut at. |

The setters have their own defaults:

| Setter | Default |
|---|---|
| `sh4der_puddle_shape` share | 0.25 (the share of lattice squares that hold a puddle) |
| `sh4der_puddle_shape` size | 0.8 m (a hashed puddle's largest radius) |
| `sh4der_puddle_shape` ring | 0.2 m (a ring's largest radius) |
| `sh4der_puddle_shape` alpha | 0.4 (the rings' alpha) |
| `sh4der_puddle_colour` | (0.10, 0.11, 0.13, 0.5) |
| `sh4der_puddle_ring_colour` | (0.85, 0.88, 0.90) |

## Pitfalls

- **Step it every game step.** The draw never changes the wetness. A game that forgets the step sees no puddles.
- **Use the same weight for the step and the draw.** The step sets how wet the puddles are; the draw's weight sets how strong they look and which rings are sent. With two weights the rings no longer match the drops the rain shows.
- **Draw after the ground and before the rain.** The puddles then sit on the ground, and the rain falls in front of them.
- **Set up after the splash.** Call `sh4der_puddle_setup` after `sh4der_splash_setup`, and again after every `pvr_init`. A return of 0 means the atlas is missing, and nothing is drawn.
- **Do not open or close a list or a scene around the draw,** and do not wait for the PVR inside it.
- **Limit by budget.** `SH4DER_PUDDLE_MAX_DRAW` and `SH4DER_PUDDLE_RING_MAX` cap what one draw sends. A puddle is fill, and fill is what the translucent list costs.

## Related

- [Rain splashes [splash]](splash.md): the atlas the puddles are drawn from, and the splash rings.
- [Emitter [emit]](emit.md): the rain whose drops ring the puddles.
- [Effect world [fxbase]](fxbase.md): the wet and dry boxes, and the walk that finds where drops land.
- [Effect world camera for the scene [fxcam]](fxcam.md): the near cut the puddles are drawn through.
- [The weather street run](../../demo/weather/README.md): a night street in rain, with splashes and puddles.
