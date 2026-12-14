---
title: "Particle Emitter"
tags: [effect, emit, particles, weather]
updated: 2026-12-06
sources: [include/sh4der_emit.h, src/sh4der_emit.c, test/emit_test.c, test/fx_harness.h, wiki/reference.md "The emit effect"]
---
# Particle Emitter

**What you will learn:** how to draw the particles of the [effect world](fxbase.md) as streaks or specks, and what each setting does.
**For:** a programmer who wants rain, drizzle, snow, ash, falling sparks or rising embers round the player.

## What it is

The [effect world](fxbase.md) works out where the particles are; the emitter draws them. A particle is drawn in one of two shapes:

- A **streak** is a thin line that leans with the wind, like a raindrop or a falling spark.
- A **speck** is a small square, like a snowflake, a flake of ash or an ember.

Particles can be blended over the picture (grey ash) or added to it so they glow (sparks). When the wind gusts, more particles show and they sway more.

Every draw call takes a **weight** from 0 to 1: how much of the effect to draw. At 0 it sends nothing; a lower weight draws a lighter shower.

**What it looks like:** a field of falling rain round the camera, drawn nearest drops first, leaning harder as the wind picks up.

## Ways to draw it

| Mode | What it does | What it needs |
|---|---|---|
| `SH4DER_EMIT_TRI` (start here) | No texture. A streak is 3 vertices with a see-through tail; a speck is 4 vertices. | Nothing extra. |
| `SH4DER_EMIT_QUAD` | Textured, and softer. A streak uses a 64 x 16 streak texture and a speck a 16 x 16 soft dot. | The textures that `sh4der_emit_setup` makes. |
| Hard dots (`sh4der_emit_draw_dots`) | Specks as hard round dots on the punch-through list (cut-out polygons, each pixel either drawn or not; see [display list](../glossary.md)). Partial see-through is faked with a dither pattern. | The mask texture from the [drifting specks](motes.md). Use it in a scene that cannot afford many blended pixels. |

## Ready-made looks (presets)

The presets are invented starting points, to tune by eye:

| Preset | Look |
|---|---|
| `SH4DER_EMIT_RAIN` | Grey-blue streaks 0.36 m long falling at 9 m/s, faint (alpha 0.35), moved by all of the wind; leaves splashes. A new emitter starts with this look. |
| `SH4DER_EMIT_DRIZZLE` | Short streaks (0.06 m) at 3 m/s, very faint (alpha 0.18); leaves rings on puddles. Pair it with a [mist bank](mist.md). |
| `SH4DER_EMIT_SNOW` | White specks 3 cm across falling at 1 m/s, swaying 0.3 m. |
| `SH4DER_EMIT_ASH` | Grey specks drifting down at 0.5 m/s, moved by all of the wind. |
| `SH4DER_EMIT_SPARKS` | Orange streaks, added so they glow, falling at 4 m/s, moved by a fifth of the wind; leaves splashes. |
| `SH4DER_EMIT_EMBERS` | Orange specks, added so they glow, rising at 0.8 m/s, moved by 0.6 of the wind. |

Every value of each preset is in the README section "Emit presets". For a lighter shower, draw RAIN at a lower weight. For a storm, set your own lean with `sh4der_emit_shape` (slant -45 to 45 degrees) and raise the world's gust.

## Try this first

1. At load, call `sh4der_emit_init(&emit, 7)`, then `sh4der_emit_preset(&emit, SH4DER_EMIT_RAIN)`.
2. After every `pvr_init`, call `sh4der_emit_setup(&emit)`.
3. Every frame, inside the translucent list (the blended polygons), after the world, call `sh4der_emit_draw(&emit, &world, SH4DER_EMIT_TRI, 1.0f)`.

Header: [include/sh4der_emit.h](../../include/sh4der_emit.h). Guides: [Water and weather](../start-here/genre-water-and-weather.md), [what do you want](../start-here/what-do-you-want.md).

## How to add it

1. Set up the [effect world](fxbase.md) first: a `sh4der_fxworld_t`, its camera and its wind. Call `sh4der_fx_depth` on it with the same depth base and scale your world uses to turn a distance into the graphics chip's depth value, so the particles sort correctly against the world.
2. At load, call `sh4der_emit_init(&emit, seed)`, giving each emitter its own seed. Pick a look with `sh4der_emit_preset(&emit, kind)` (it returns 0 for an unknown kind), or set your own:
   - `sh4der_emit_shape(&emit, shape, length, width, size, speed, slant, sway, wind, density, alpha)`. `shape` is `SH4DER_EMIT_STREAK` or `SH4DER_EMIT_SPECK`. A streak's length is in metres (0.01 to 2) and its width in pixels (0.5 to 4). A speck's size is in metres (0.005 to 0.3). `speed` is metres per second downward, and a negative speed rises (-20 to 20). `slant` is the lean in degrees along the wind (-45 to 45). `sway` is in metres (0 to 1). The share of the wind that moves the particles, the density at a full gust, and the alpha are each 0 to 1.
   - `sh4der_emit_colour(&emit, r, g, b, a, blend)`: four floats from 0 to 1, and `SH4DER_EMIT_BLEND` or `SH4DER_EMIT_ADD`.
   - `sh4der_emit_contacts(&emit, contacts)`: what a particle leaves where it hits the ground: `SH4DER_EMIT_CONTACT_NONE`, `_RINGS` or `_SPLASH` (see [splash](splash.md) and [puddle](puddle.md)).
3. After every `pvr_init`, call `sh4der_emit_setup(&emit)`. It makes the textures, compiles the polygon headers (the block of drawing settings sent in front of each polygon), and points the emitter's output at the store-queue senders (`sh4der_sqsend.h`). If it returns 0, video memory was short: the textured mode then draws nothing, but TRI still draws.
4. Every frame, after `sh4der_fx_wind` and `sh4der_fx_step` on the world, inside the translucent list after the world, call `sh4der_emit_draw(&emit, &world, mode, weight)`. It returns how many particles it drew.
5. Or, inside the punch-through list, call `sh4der_emit_draw_dots(&emit, &world, weight)`.
6. At exit, or before you free video memory, call `sh4der_emit_free(&emit)`.

For a test on a PC, skip the setup and pass your own send function with `sh4der_emit_sink(&emit, send, user)`; it then receives everything the store-queue senders would have sent.

## Settings

| Macro | Value | What it does |
|---|---|---|
| `SH4DER_EMIT_MAX_DRAW` | 384 | The most particles one draw sends (nearest first) |
| `SH4DER_EMIT_DOTS_MAX` | 192 | The most dots one hard-dot draw sends |
| `SH4DER_EMIT_CALM_DENSITY` | 0.6 | The share of particles drawn with no gust (all are drawn at a full gust) |
| `SH4DER_EMIT_GUST_SWAY` | 2.0 | Sway at a full gust, as a multiple of the calm sway |
| `SH4DER_EMIT_LEAN_JIT` | 6.0 | The most any one streak's lean differs from the rest at a full gust, in degrees |
| `SH4DER_EMIT_SPEED_JIT` | 0.15 | The share by which each particle's speed varies |
| `SH4DER_EMIT_SWAY_HZ` | 0.8 | Sway cycles per second when the preset gives none |
| `SH4DER_EMIT_MIN_PX` | 1.0 | The thinnest streak and smallest speck, in pixels; anything thinner is drawn at this size but dimmer, so it keeps the same light |
| `SH4DER_EMIT_SPECK_MAX_PX` | 16.0 | The largest speck, in pixels |
| `SH4DER_EMIT_STREAK_LEN` | 64 | Streak texture length, in texels (texture pixels) |
| `SH4DER_EMIT_STREAK_ACROSS` | 16 | Streak texture width, in texels |
| `SH4DER_EMIT_DOT_SIDE` | 16 | Soft dot texture size, in texels per side |

No streak leans more than `SH4DER_FX_SLANT_MAX` 60 degrees. `sh4der_emit_setup` makes all three textures (3,072 bytes in all) whichever mode you draw in. TRI draws without them, but they stay in video memory once setup has run.

## Pitfalls

- **Load the texture before the transfer queue starts.** The texture goes into video memory by PVR DMA, and the transfer queue (`sh4der_dmaq`) holds that channel from `sh4der_dmaq_init` on, so the copy is refused. Call the setup before `sh4der_dmaq_init`, between scenes.
- Draw after the world in the translucent list, with the same depth base and scale (`sh4der_fx_depth`), or the particles hide behind the world.
- The draw never opens or closes a list and never waits for the graphics chip: your program does that.
- Call `sh4der_emit_setup` again after every `pvr_init`.
- Give each emitter its own seed, or two emitters draw the same pattern.
- Drawing each particle as its own picture (sprites) is not built yet.

## See also

- [Effect World](fxbase.md): where the particles are and how the wind moves them.
- [Splashes [splash]](splash.md) and [puddles [puddle]](puddle.md): what the drops leave on the ground.
- [Sparks and Tracers](spark.md): single bursts at one point, not a field.
- [Dust and Embers](motes.md): a field round a source.
- [The weather cost run](../../demo/weather/README.md): a night street in rain.
