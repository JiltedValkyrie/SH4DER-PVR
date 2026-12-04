---
title: "Rain splashes [splash]: little crowns of water where rain lands"
tags: [effect, splash, particles, weather, prototype]
updated: 2026-12-04
sources: [include/sh4der_splash.h, src/sh4der_splash.c, include/sh4der_fxbase.h, test/splash_test.c, test/fx_harness.h, README.md "The splash effect"]
---
# Rain splashes [splash]: little crowns of water where rain lands

**What you will learn:** how the splashes find where the rain lands, and what each setting does.
**For:** a programmer who already has rain from the [emitter](emit.md) and wants the ground to show it.

> **In plain words.** When a raindrop hits the ground, a tiny crown of water jumps up for a fifth of a second. The library knows exactly when and where each of its drops lands, because every drop's fall is worked out from a number. So it draws a crown there. Not many drops land where you are looking, so it also adds a few crowns of its own on every square metre of wet ground, each popping up three times a second in a new place. It stores nothing for any of them. A crown is a small picture that always faces the camera.

## Try this first

1. At load: `sh4der_splash_init(&splash, 5)`. After every `pvr_init`: `sh4der_splash_setup(&splash)` (8,192 B of video memory for the atlas).
2. Your rain: an emitter with `sh4der_emit_preset(&emit, SH4DER_EMIT_RAIN)`. Its contacts are SPLASH.
3. Each frame, in the translucent list after the rain: `sh4der_splash_draw(&splash, &emit, &world, w)`, with the same weight `w` you gave the rain.
4. Leave the settings at their defaults first: size 0.12 m, alpha 0.5, extra 1 (`sh4der_splash_shape`); `SH4DER_SPLASH_REACH` = 6 m, `SH4DER_SPLASH_LIFE` = 0.2 s (ADVISED, NOT RUN; invented starting values, to tune by eye).
5. Too busy, or too costly: lower the extra pin before anything else; 0 leaves only the drops' own.

**NOT RUN on a console.** Header: [sh4der_splash.h](../../include/sh4der_splash.h). Guides: [Water and weather](../start-here/genre-water-and-weather.md), [what do you want](../start-here/what-do-you-want.md).

## What it does

- **The drops' own splashes.** The [effect world](fxbase.md) can list every drop that touched the ground in the last 0.2 s, close to you, at the place it touched. These are the same drops the rain draws, at the same strength, so a lighter shower has fewer splashes.
- **Extra splashes.** On every 1 m square of wet ground, 3 more splashes (`SH4DER_SPLASH_EXTRA_PER_CELL`) each pop up 3 times a second (`SH4DER_SPLASH_EXTRA_HZ`) at a new place. They follow the strength of the area too, so none appear in a dry room.
- **The look.** A crown grows a little and fades out over its life; halfway through it changes to a wider, lower crown. Near the edge of the reach they fade out over 1.5 m.
- **Rain and sparks splash.** Drizzle leaves rings on puddles instead (the puddles' job), and snow, ash and embers leave nothing. For sparks, set the splash colour to orange with ADD for a flash where they land.
- **The atlas.** One 64 x 64 picture made when the program starts, from arithmetic: two crowns, a ring and a puddle blot. The puddles use the last two.

## Cost

| Item | Cost | Status |
|---|---|---|
| RAM | 160 B a splash record (sizeof on a 64-bit host) | COUNTED on the host, 2026-12-04 |
| Video memory | 8,192 B, the atlas | exact |
| TA | 4 vertices of 32 B a splash, plus one 32 B header; at most 64 splashes, 8,224 B | exact |
| Standing view of rain | 42 splashes (7 the drops' own), 5,408 B | MEASURED, host |
| Console time and fill | none measured | NOT RUN |

## What the host tests show

`test/splash_test.c`, on SH4ZAM's software back end (MEASURED, host only):

- Over 40 frames, 10,236 splashes of the drops' own: every one was the same drop, the same place and the same age as the rain's own walk gives.
- Looking down over the whole reach: 33.9 of the drops' own a frame, against 30.5 from the density.
- In a 4 x 4 m wet box: 19.2 extra splashes a frame, against 19.2 expected, all inside the box.
- Across the clock's wrap: 76 extra splashes compared, none moved.
- One splash followed: 12 frames at 60 a second (its 0.2 s life), its age rising by one frame each step.

## Tuning

The whole table is in README "Splash tuning".

| Macro | Default | Meaning | Status |
|---|---|---|---|
| `SH4DER_SPLASH_REACH` | 6.0 | How far from the eye splashes are drawn, metres | ADVISED, NOT RUN |
| `SH4DER_SPLASH_LIFE` | 0.2 | How long a splash lasts, seconds | ADVISED, NOT RUN |
| `SH4DER_SPLASH_EXTRA_PER_CELL` | 3 | Extra splashes on a square metre at full strength | ADVISED, NOT RUN |
| `SH4DER_SPLASH_EXTRA_HZ` | 3.0 | How often each extra splash pops up, a second | ADVISED, NOT RUN |
| `SH4DER_SPLASH_MAX_DRAW` | 64 | Most splashes a frame | ADVISED, NOT RUN |

## Pitfalls

- Give the splash draw the same weight and emitter as the rain, or the splashes and the drops disagree.
- Draw after the world, with the world's depth pair (`sh4der_fx_depth`), or the crowns show through walls.
- Call `sh4der_splash_setup` again after every `pvr_init`; a 0 means video memory was short and nothing is drawn.

## Related

- [Emitter [emit]](emit.md): the rain itself.
- [Effect world [fxbase]](fxbase.md): where it rains, and the walk that finds the landings.
- [Sparks and tracers [spark]](spark.md): the quad the crowns are drawn with.
- [Puddles [puddle]](puddle.md): the rings drizzle and rain leave in puddles, from the same atlas.
- [The weather cost run](../../demo/weather/README.md): a night street in rain, splashes and puddles, timed at four weights in TRI and QUAD (NOT RUN on a console).
