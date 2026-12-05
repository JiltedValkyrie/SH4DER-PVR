---
title: "Emitter [emit]: rain, drizzle, snow, sparks, ash and embers from the effect world"
tags: [effect, emit, particles, weather, prototype]
updated: 2026-12-04
sources: [include/sh4der_emit.h, src/sh4der_emit.c, test/emit_test.c, test/fx_harness.h, README.md "The emit effect"]
---
# Emitter [emit]: rain, drizzle, snow, sparks, ash and embers from the effect world

**What you will learn:** how to draw the particles of the [effect world](fxbase.md) as streaks or specks, and what each setting does.
**For:** a programmer who wants rain, drizzle, snow, ash, falling sparks or rising embers round the player.

> **In plain words.** The effect world says where the particles are. The emitter draws them. A streak is a thin line that leans with the wind, like a raindrop or a falling spark. A speck is a small square, like a snowflake, ash or an ember. They can be blended (grey ash) or added (glowing sparks). When a gust comes, more particles show and they sway more. It sends nothing at strength 0, so it costs nothing where it is dry.

## Try this first

1. At load: `sh4der_emit_init(&emit, 7)`, then `sh4der_emit_preset(&emit, SH4DER_EMIT_RAIN)` (or `_DRIZZLE`, `_SNOW`, `_ASH`, `_SPARKS`, `_EMBERS`). After every `pvr_init`: `sh4der_emit_setup(&emit)`.
2. Each frame, inside the translucent list, after the world: `sh4der_emit_draw(&emit, &world, SH4DER_EMIT_TRI, 1.0f)`. TRI needs no texture.
3. For a softer look, `SH4DER_EMIT_QUAD` draws through the small streak and dot textures (3,072 B of video memory).
4. A scene that cannot spend translucent fill: `sh4der_emit_draw_dots(&emit, &world, 1.0f)` inside the punch-through list (hard dots).
5. Your own look: `sh4der_emit_shape` (length, width, size, speed, slant, sway, wind share, density, alpha) and `sh4der_emit_colour` (four floats 0..1 and BLEND or ADD).

The presets are invented starting points (ADVISED, NOT RUN); the full rows are in README "Emit presets":

- **RAIN:** grey-blue streaks 0.36 m long falling at 9 m/s, faint (alpha 0.35), with all of the wind. It is also what a fresh emitter looks like.
- **DRIZZLE:** short streaks (0.06 m) at 3 m/s, very faint (alpha 0.18). Pair it with a [mist bank](mist.md) for wet, grey air.
- **SNOW:** white specks 3 cm across, falling at 1 m/s and swaying 0.3 m back and forth.
- **ASH:** grey specks drifting down at 0.5 m/s with all of the wind.
- **SPARKS:** orange streaks, added, 4 m/s, a fifth of the wind.
- **EMBERS:** orange specks, added, rising 0.8 m/s, 0.6 of the wind.

A light shower is RAIN at weight 0.4; a storm is RAIN with a full gust and a slant of 15 degrees.

**NOT RUN on a console.** Header: [sh4der_emit.h](../../include/sh4der_emit.h). Guides: [Water and weather](../start-here/genre-water-and-weather.md), [what do you want](../start-here/what-do-you-want.md).

## What it does

- **Streaks lean with the wind.** The lean is the wind over the fall speed, plus your slant. In a gust each streak leans a little differently (up to `SH4DER_EMIT_LEAN_JIT` = 6 degrees), and none leans more than `SH4DER_FX_SLANT_MAX` = 60 degrees.
- **Gusts bring more.** In calm, `SH4DER_EMIT_CALM_DENSITY` = 0.6 of the particles are drawn; at full gust, all of them. The sway doubles (`SH4DER_EMIT_GUST_SWAY` = 2.0).
- **Thin things keep their light.** A streak thinner than one pixel, or a speck smaller, is drawn one pixel wide and dimmer, so it does not flicker away.
- **It never opens a list or waits.** Your program opens and closes the lists; the emitter only sends its header and vertices. Every triangle with no screen area is dropped first.
- **What it leaves on the ground.** RAIN and SPARKS leave splashes ([splash](splash.md)), DRIZZLE leaves rings on puddles, the rest nothing; `sh4der_emit_contacts` changes it.
- **Reuses the library.** Textured streaks go through the spark quad, specks through the motes quad and mask. Neither is changed.

## Cost

| Item | Cost | Status |
|---|---|---|
| RAM | 352 B an emitter (sizeof on a 64-bit host) | COUNTED on the host, 2026-12-04 |
| Video memory | 3,072 B for QUAD and dots; none for TRI | exact |
| TA | 32 B a vertex: 3 a TRI streak, 4 a quad; at most `SH4DER_EMIT_MAX_DRAW` = 384 particles a draw | exact |
| Test scene | 120 particles: 11,552 B in TRI, 15,392 B in QUAD | COUNTED on the host, 2026-12-04 |
| Console time | none measured | NOT RUN |

## What the host tests show

`test/emit_test.c`, on SH4ZAM's software back end, with the sends going to a counter instead of the PVR (MEASURED, host only): the bytes and vertices of each mode, nothing sent at strength 0, the caps held, 120 particles in calm against 174 in a gust, the steepest storm lean 1.732 on screen against a cap of 1.732 (60 degrees). Each weather preset draws whole strips in both modes on the same scene: rain 120 particles, drizzle 121, snow 121.

## Tuning

The whole table is in README "Emit tuning".

| Macro | Default | Meaning | Status |
|---|---|---|---|
| `SH4DER_EMIT_MAX_DRAW` | 384 | Most particles a draw sends | ADVISED, NOT RUN |
| `SH4DER_EMIT_CALM_DENSITY` | 0.6 | Share drawn when there is no gust | ADVISED, NOT RUN |
| `SH4DER_EMIT_MIN_PX` | 1.0 | Thinnest streak and smallest speck, pixels | ADVISED, NOT RUN |
| `SH4DER_EMIT_SPECK_MAX_PX` | 16.0 | Largest speck, pixels | ADVISED, NOT RUN |

## Planned

- SPRITE particles (a picture a particle, from an atlas) are planned, not built.
- Rain, drizzle and snow rows, splashes and puddles come next, on this emitter and the effect world.

## Pitfalls

- Draw after the world in the translucent list, with the same depth pair (`sh4der_fx_depth`), or the particles hide behind it.
- Call `sh4der_emit_setup` again after every `pvr_init`; a 0 means video memory was short (TRI still draws).
- Give each emitter its own seed, or two emitters draw the same pattern.

## Related

- [Effect world [fxbase]](fxbase.md): where the particles are and how the wind moves them.
- [Sparks and tracers [spark]](spark.md): single bursts at a point, not a field.
- [Drifting specks [motes]](motes.md): a field round a source.
- [The weather cost run](../../demo/weather/README.md): a night street in rain, splashes and puddles, timed at four weights in TRI and QUAD (NOT RUN on a console).
