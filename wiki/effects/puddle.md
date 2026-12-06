---
title: "Puddles [puddle]: wet patches that fill in the rain and dry after"
tags: [effect, puddle, weather]
updated: 2026-12-06
sources: [include/sh4der_puddle.h, src/sh4der_puddle.c, include/sh4der_splash.h, include/sh4der_fxbase.h, include/sh4der_emit.h, test/puddle_test.c, test/fx_harness.h, README.md "The puddle effect"]
---
# Puddles [puddle]: wet patches that fill in the rain and dry after

**What you will learn:** where the puddles come from, how they fill up and dry out, the calls to make in order, and what each setting does.
**For:** a programmer who already has rain or drizzle from the [emitter](emit.md) (the part that makes the drops) and wants the ground to get wet.

> **In plain words.** The ground is cut into 2 m squares. A quarter of them get a puddle. Which squares get one is worked out from each square's position with a fixed formula, so the same squares always have a puddle, and nothing has to be stored. You can also put puddles down yourself. While it rains, the puddles grow over a minute; when it stops, they shrink away over three minutes. Where a raindrop lands inside a puddle, a small ring spreads out and fades. A puddle never pokes out past the edge of the rainy area, or in under a roof.

## What it looks like

Dark, flat patches lying on the ground, a little above it, with soft edges. While rain falls on them, light rings spread out from each drop that lands inside a puddle, and fade away. A puddle right under the player's feet is cut where it meets the camera's near limit, so it does not disappear.

## How it works

- **Where the puddles are.** The ground is split into a grid of squares. A square holds a puddle when its number, worked out from its position, is under the share setting. The puddle sits at a spot inside the square, and its size is between 0.6 and 1 of the size setting. You can also place up to 16 puddles yourself, each with its own height, so a puddle can sit on a floor, not only on the ground.
- **Inside the wet and dry boxes.** The [effect world](fxbase.md) is the shared set of boxes that the weather effects use. Wet boxes are the places where rain falls. Dry boxes, such as a roof or a room, are the places where it does not. A puddle's radius is cut so the puddle fits inside the wet box it stands in, and stays outside every dry box.
- **Wetness.** The puddles keep one number from 0 (dry) to 1 (soaked). It is stored in the puddle record, the state that `sh4der_puddle_init` makes, and all the puddles in one record share this number. It rises toward the rain's weight (the number you pass as `rain` in step 6, from 0 to 1) over `SH4DER_PUDDLE_FILL_S` seconds, and falls toward it over `SH4DER_PUDDLE_DRY_S` seconds. A puddle's radius is its size times the wetness, so a light shower leaves small puddles.
- **Rings.** Each drop that landed inside a puddle within the last `SH4DER_PUDDLE_RING_LIFE` seconds gets a ring that grows and fades. These are the same drops the rain draws, at the same weight. Only an emitter whose contacts setting is `SH4DER_EMIT_CONTACT_RINGS` or `SH4DER_EMIT_CONTACT_SPLASH` can ring a puddle. You set that with `sh4der_emit_contacts`. The RAIN and DRIZZLE presets are emitters of that kind.
- **The look.** Each puddle is a flat picture on the ground, lifted up by `SH4DER_PUDDLE_LIFT`. The picture is a ragged blot taken from the splash atlas (the one small image sheet that the rain splashes also use; see the [splash page](splash.md)), drawn in the puddle colour. Each ring is the atlas's ring picture, drawn in the ring colour.

## How to add it

Header: [sh4der_puddle.h](../../include/sh4der_puddle.h). Guides: [Water and weather](../start-here/genre-water-and-weather.md) and [what do you want](../start-here/what-do-you-want.md).

1. **At load, make the puddle record.** Call `sh4der_puddle_init(&puddle, seed)`. The seed (a whole number) decides which squares hold puddles. The call also sets the defaults: share 0.25, size 0.8 m, ring 0.2 m, ring alpha 0.4.
2. **At load, make the splash record.** Set up the splash record first: `sh4der_splash_init(&splash, seed)`, and then `sh4der_splash_setup(&splash)` after every `pvr_init`. The puddles draw their pictures from its atlas.
3. **After every `pvr_init`, and after the splash setup,** call `sh4der_puddle_setup(&puddle, &splash)`. It returns 1 when the puddles' PVR drawing settings are compiled and ready to use. It returns 0 when the splash record has no atlas, and then nothing is drawn. The puddle record holds no video memory of its own.
4. **Optional: change the look.** Call `sh4der_puddle_shape(&puddle, share, size, ring, alpha)`, `sh4der_puddle_colour(&puddle, r, g, b, a)` and `sh4der_puddle_ring_colour(&puddle, r, g, b)`. Each value is held to its allowed range.
5. **Optional: place puddles yourself.** Call `sh4der_puddle_place(&puddle, index, cx, cy, cz, radius)`. `index` is 0 to 15. `cy` is the height of the ground at that spot. `radius` (in metres, held to 0 to 5) is the radius the puddle has when it is fully wet. A radius of 0 takes the puddle away.
6. **Each game step, next to `sh4der_fx_step`,** call `sh4der_puddle_step(&puddle, &world, rain, dt)`. `rain` is the weight you draw the rain at, from 0 to 1. Only this call changes the wetness. A record that is never stepped stays dry and draws nothing.
7. **Each frame, in the translucent list after the ground and before the rain,** call `sh4der_puddle_draw(&puddle, &emit, &world, weight)`. The translucent list is the PVR's list of blended, see-through polygons (see the [glossary](../glossary.md), under Display list). Pass the rain's emitter and the same `weight` you stepped with. The call returns how many puddles and rings it drew. Do not open or close a list around the call.

## Settings

| Macro | Default | What it does |
|---|---|---|
| `SH4DER_PUDDLE_FILL_S` | 60.0 | Seconds for the wetness to rise from 0 to 1 in full rain. |
| `SH4DER_PUDDLE_DRY_S` | 180.0 | Seconds for the wetness to fall from 1 to 0 with no rain. |
| `SH4DER_PUDDLE_REACH` | 10.0 | Puddles and rings are drawn out to this distance from the eye, in metres. |
| `SH4DER_PUDDLE_FADE_W` | 2.0 | Width, in metres, of the fade that ends at the reach. |
| `SH4DER_PUDDLE_RING_LIFE` | 0.7 | How long a ring lasts, in seconds. |
| `SH4DER_PUDDLE_MAX_DRAW` | 32 | The most puddles one draw sends. |
| `SH4DER_PUDDLE_RING_MAX` | 32 | The most rings one draw sends. |
| `SH4DER_PUDDLE_CELL` | 2.0 | Side length of one grid square, in metres. Each square may hold one puddle. |
| `SH4DER_PUDDLE_PLACED` | 16 | How many puddles you can place yourself in one record (index 0 to 15). |
| `SH4DER_PUDDLE_LIFT` | 0.02 | Height of a puddle above the ground, in metres. |
| `SH4DER_PUDDLE_MIN_R` | 0.05 | A puddle with a smaller radius than this is not drawn, in metres. |
| `SH4DER_PUDDLE_NEAR` | 0.1 | The view depth, in metres, at which a flat quad is cut. |

The setters have their own defaults:

| Setter | Default |
|---|---|
| `sh4der_puddle_shape` share | 0.25 (the share of grid squares that hold a puddle) |
| `sh4der_puddle_shape` size | 0.8 m (the largest radius of a puddle that a square picks) |
| `sh4der_puddle_shape` ring | 0.2 m (the largest radius of a ring) |
| `sh4der_puddle_shape` alpha | 0.4 (the alpha, or see-through amount, of the rings) |
| `sh4der_puddle_colour` | (0.10, 0.11, 0.13, 0.5) |
| `sh4der_puddle_ring_colour` | (0.85, 0.88, 0.90) |

## Pitfalls

- **Step it every game step.** The draw never changes the wetness. A game that forgets the step shows no puddles.
- **Use the same weight for the step and the draw.** The step sets how wet the puddles get. The draw's weight sets how strong they look and which rings are sent. With two different weights, the rings no longer match the drops the rain shows.
- **Draw after the ground and before the rain.** The puddles then sit on the ground, and the rain falls in front of them.
- **Set up after the splash.** Call `sh4der_puddle_setup` after `sh4der_splash_setup`, and again after every `pvr_init`. A return of 0 means the atlas is missing, and nothing is drawn.
- **Do not open or close a list or a scene around the draw,** and do not wait for the PVR (the graphics chip) inside it.
- **Set a budget.** `SH4DER_PUDDLE_MAX_DRAW` and `SH4DER_PUDDLE_RING_MAX` cap what one draw sends. Fill (the screen area that a shape covers) is what makes the translucent list slow, and every puddle and ring adds to it.

## Related

- [Rain splashes [splash]](splash.md): the atlas the puddles are drawn from, and the splash rings.
- [Emitter [emit]](emit.md): the rain whose drops ring the puddles.
- [Effect world [fxbase]](fxbase.md): the wet and dry boxes, and the walk that finds where drops land.
- [Effect world camera for the scene [fxcam]](fxcam.md): the near cut the puddles are drawn through.
- [The weather street run](../../demo/weather/README.md): a night street in rain, with splashes and puddles.
