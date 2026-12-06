---
title: "Emitter [emit]: rain, drizzle, snow, sparks, ash and embers from the effect world"
tags: [effect, emit, particles, weather]
updated: 2026-12-06
sources: [include/sh4der_emit.h, src/sh4der_emit.c, test/emit_test.c, test/fx_harness.h, README.md "The emit effect"]
---
# Emitter [emit]: rain, drizzle, snow, sparks, ash and embers from the effect world

**What you will learn:** how to draw the particles of the [effect world](fxbase.md) as streaks or specks, and what each setting does.
**For:** a programmer who wants rain, drizzle, snow, ash, falling sparks or rising embers round the player.

## What it is

The effect world says where the particles are; the emitter draws them. A **streak** is a thin line that leans with the wind, like a raindrop or a falling spark. A **speck** is a small square, like a snowflake, ash or an ember. They can be blended (grey ash) or added (glowing sparks). When a gust comes, more particles show and they sway more. At weight 0 it sends nothing.

**What it looks like:** a field of falling rain round the camera, nearest drops first, leaning harder as the wind picks up.

## The variants

| Mode | What it does | What it needs |
|---|---|---|
| `SH4DER_EMIT_TRI` (start here) | Untextured: a streak is 3 vertices with its tail clear, a speck 4. | No texture. |
| `SH4DER_EMIT_QUAD` | Textured: a streak through a 64 x 16 streak texture, a speck through a 16 x 16 soft dot. Softer. | The textures `sh4der_emit_setup` makes. |
| Dots (`sh4der_emit_draw_dots`) | Specks as hard round dots on the punch-through list, alpha as a dither. | The motes mask; for a scene that cannot spend translucent fill. |

The presets (invented starting points, to tune by eye):

| Preset | Look |
|---|---|
| `SH4DER_EMIT_RAIN` | Grey-blue streaks 0.36 m long at 9 m/s, faint (alpha 0.35), all of the wind; leaves splashes. A fresh emitter looks like this. |
| `SH4DER_EMIT_DRIZZLE` | Short streaks (0.06 m) at 3 m/s, very faint (alpha 0.18); leaves rings on puddles. Pair it with a [mist bank](mist.md). |
| `SH4DER_EMIT_SNOW` | White specks 3 cm across at 1 m/s, swaying 0.3 m. |
| `SH4DER_EMIT_ASH` | Grey specks drifting down at 0.5 m/s with all of the wind. |
| `SH4DER_EMIT_SPARKS` | Orange streaks, added, 4 m/s, a fifth of the wind; leaves splashes. |
| `SH4DER_EMIT_EMBERS` | Orange specks, added, rising 0.8 m/s, 0.6 of the wind. |

The full rows are in README "Emit presets". Drawing RAIN at a lower weight gives a lighter shower. A storm is yours to set with `sh4der_emit_shape` (slant -45 to 45 degrees) and the world's gust.

## Try this first

1. At load: `sh4der_emit_init(&emit, 7)`, then `sh4der_emit_preset(&emit, SH4DER_EMIT_RAIN)`.
2. After every `pvr_init`: `sh4der_emit_setup(&emit)`.
3. Each frame, inside the translucent list, after the world: `sh4der_emit_draw(&emit, &world, SH4DER_EMIT_TRI, 1.0f)`.

Header: [include/sh4der_emit.h](../../include/sh4der_emit.h). Guides: [Water and weather](../start-here/genre-water-and-weather.md), [what do you want](../start-here/what-do-you-want.md).

## How to add it

1. Set up the [effect world](fxbase.md) first (`sh4der_fxworld_t`, its camera, its wind, `sh4der_fx_depth` with the same depth pair as your world).
2. At load: `sh4der_emit_init(&emit, seed)` (each emitter its own seed). Pick a look with `sh4der_emit_preset(&emit, kind)` (returns 0 for an unknown kind), or set your own:
   - `sh4der_emit_shape(&emit, shape, length, width, size, speed, slant, sway, wind, density, alpha)`: `SH4DER_EMIT_STREAK` or `SH4DER_EMIT_SPECK`; streak length in metres (0.01 to 2) and width in pixels (0.5 to 4); speck size in metres (0.005 to 0.3); speed in metres a second downward, negative rises (-20 to 20); slant in degrees along the wind (-45 to 45); sway in metres (0 to 1); wind share, density at full gust and alpha, each 0 to 1.
   - `sh4der_emit_colour(&emit, r, g, b, a, blend)`: four floats 0 to 1 and `SH4DER_EMIT_BLEND` or `SH4DER_EMIT_ADD`.
   - `sh4der_emit_contacts(&emit, contacts)`: what a particle leaves on the ground, `SH4DER_EMIT_CONTACT_NONE`, `_RINGS` or `_SPLASH` (see [splash](splash.md), [puddle](puddle.md)).
3. After every `pvr_init`: `sh4der_emit_setup(&emit)`. It makes the textures, compiles the headers and points the sends at `pvr_prim`. A 0 means video memory was short: the textured modes then send nothing, TRI still draws.
4. Each frame, after `sh4der_fx_wind` and `sh4der_fx_step` on the world, inside the translucent list after the world: `sh4der_emit_draw(&emit, &world, mode, weight)`. `weight` 0 to 1 is how much of it to draw. It returns the particles drawn.
5. Or, inside the punch-through list: `sh4der_emit_draw_dots(&emit, &world, weight)`.
6. At exit or before freeing video memory: `sh4der_emit_free(&emit)`.

For a host test, point the sends at your own function with `sh4der_emit_sink(&emit, send, user)` instead of calling setup.

## Settings

| Macro | Value | What it does |
|---|---|---|
| `SH4DER_EMIT_MAX_DRAW` | 384 | Most particles one draw sends (nearest first) |
| `SH4DER_EMIT_DOTS_MAX` | 192 | Most dots one dots draw sends |
| `SH4DER_EMIT_CALM_DENSITY` | 0.6 | Share of the particles drawn with no gust (all at full gust) |
| `SH4DER_EMIT_GUST_SWAY` | 2.0 | Sway at full gust, times the calm sway |
| `SH4DER_EMIT_LEAN_JIT` | 6.0 | Most each streak's own lean differs at full gust, degrees |
| `SH4DER_EMIT_SPEED_JIT` | 0.15 | Share of the speed each particle varies by |
| `SH4DER_EMIT_SWAY_HZ` | 0.8 | Sway cycles a second when the preset gives none |
| `SH4DER_EMIT_MIN_PX` | 1.0 | Thinnest streak and smallest speck, pixels; thinner keeps its light, dimmer |
| `SH4DER_EMIT_SPECK_MAX_PX` | 16.0 | Largest speck, pixels |
| `SH4DER_EMIT_STREAK_LEN` | 64 | Streak texture, texels along |
| `SH4DER_EMIT_STREAK_ACROSS` | 16 | Streak texture, texels across |
| `SH4DER_EMIT_DOT_SIDE` | 16 | Soft dot texture, texels a side |

No streak leans more than `SH4DER_FX_SLANT_MAX` 60 degrees. `sh4der_emit_setup` makes all three textures (3,072 bytes in all) whatever mode you draw; TRI draws without them, but they are held once setup has run.

## Pitfalls

- Draw after the world in the translucent list, with the same depth pair (`sh4der_fx_depth`), or the particles hide behind it.
- The draw never opens or closes a list and never waits: your program does that.
- Call `sh4der_emit_setup` again after every `pvr_init`.
- Give each emitter its own seed, or two emitters draw the same pattern.
- A picture per particle (SPRITE) is not built yet.

## See also

- [Effect world [fxbase]](fxbase.md): where the particles are and how the wind moves them.
- [Splashes [splash]](splash.md) and [puddles [puddle]](puddle.md): what the drops leave on the ground.
- [Sparks and tracers [spark]](spark.md): single bursts at a point, not a field.
- [Drifting specks [motes]](motes.md): a field round a source.
- [The weather cost run](../../demo/weather/README.md): a night street in rain.
