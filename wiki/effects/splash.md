---
title: "Rain Splashes"
tags: [effect, splash, particles, weather]
updated: 2026-12-06
sources: [include/sh4der_splash.h, src/sh4der_splash.c, include/sh4der_fxbase.h, include/sh4der_emit.h, test/splash_test.c, demo/weather/weather.c, wiki/reference.md "The splash effect", wiki/reference.md "Splash tuning"]
---
# Rain Splashes

**What you will learn:** how the splashes find the spot where each raindrop lands, how the extra splashes are placed, and the calls to make, in order, from the world and the rain to the crowns on the ground.
**For:** a programmer who already has rain, from the [emitter](emit.md) on an [effect world](fxbase.md), and who wants the ground to show each landing.

> **In plain words.** When a raindrop hits the ground, a tiny crown of water jumps up for a fifth of a second. The library knows exactly where and when each drop lands, because every drop's fall is worked out from a number. So it draws a crown exactly where each nearby drop hits. Only the drops that land close to the eye are drawn that way. To fill in the rest of the wet ground, the library also puts a few crowns on every square of ground (one metre square by default). Each of these pops up three times a second, in a new spot each time. It stores nothing for them. Each crown is a small picture that always faces the camera. Words you may not know are in the [glossary](../glossary.md).

## Try this first

1. At load, call `sh4der_splash_init(&splash, seed)`. After every `pvr_init`, call `sh4der_splash_setup(&splash)`. The setup makes the crown picture (the atlas) in video memory, which takes 8,192 bytes. It returns 0 when video memory is short, and then nothing is drawn.
2. Make the rain with `sh4der_emit_preset(&rain, SH4DER_EMIT_RAIN)`. Its drops leave splashes. A contact is the spot where a drop meets the ground, and the rain's contact setting is `SPLASH`. Drizzle leaves rings on puddles instead. Snow, ash and embers leave nothing.
3. Each frame, in the translucent list after the world and the rain, call `sh4der_splash_draw(&splash, &rain, &world, weight)`. Pass the same `weight` you gave the rain.
4. Start from the defaults. A crown's square is 0.12 metres a side (set by `sh4der_splash_shape`). Its alpha (how solid it is) is 0.5. The untied share (`extra`) is 1. It scales the splashes that are not tied to any drop, which the ground gets on its own. Its colour is (0.85, 0.88, 0.90, 1), drawn in BLEND. The header's macros are `SH4DER_SPLASH_REACH` 6.0 (metres) and `SH4DER_SPLASH_LIFE` 0.2 (seconds). They are starting values, so tune them by eye.
5. If it looks too busy, or costs too much frame time, lower the untied share first. At 0, only the drops' own splashes are drawn.

Header: [sh4der_splash.h](../../include/sh4der_splash.h). Source: [sh4der_splash.c](../../src/sh4der_splash.c). Guides: [Water and weather](../start-here/genre-water-and-weather.md), [What do you want to make?](../start-here/what-do-you-want.md).

## What it does

Each splash is a square that always faces the camera. It is sent through the spark quad (see [Sparks and tracers](spark.md)). There are two kinds of splash.

- **The drops' own splashes.** The effect world can list its contacts, which are the spots where drops land, with a walk of its own (`sh4der_fx_contact_begin` and `sh4der_fx_contact_next`). The splash uses that walk to find every drop in the emitter's field (the set of drops that this emitter draws) that landed less than `SH4DER_SPLASH_LIFE` seconds ago and within `SH4DER_SPLASH_REACH` of the eye. Each one is drawn at the place where it landed. These are the same drops the rain draws, at the same weight, so a lighter shower has fewer splashes. They are drawn first, nearest first.
- **Untied splashes.** These are not tied to any drop. On every `SH4DER_SPLASH_EXTRA_CELL` square of ground, `SH4DER_SPLASH_EXTRA_PER_CELL` splashes each fire `SH4DER_SPLASH_EXTRA_HZ` times a second. Each time, they fire at a new place chosen from a hash (a fixed formula that turns a number into a scattered one). Nothing is stored for them. The untied share (`extra`) scales them. The weight of the ground there scales them too, so none appear in a dry room.

**How it looks.** A crown stands on the ground. For the first half of its life it shows the atlas's first crown. For the second half it shows the wider, lower crown, and it fades out. Over its life, it grows by the share `SH4DER_SPLASH_GROW` of its size. Near the reach, an untied splash fades out over `SH4DER_SPLASH_FADE_W` metres. A drop's own splash fades out over the shorter of `SH4DER_FX_FADE_W` and half the reach.

**The limit.** One draw sends at most `SH4DER_SPLASH_MAX_DRAW` splashes. The drops' own splashes come first.

**The atlas.** The atlas is the one small picture that every crown and ring is taken from. It is 64 by 64 texels (texels are the dots of a texture), in ARGB4444 format (4 bits each for alpha, red, green and blue). It is made at setup from arithmetic and a hash, not loaded from a file. It has four cells: two crowns, a ring and a puddle blot. The [puddles](puddle.md) use the last two.

**The blend.** Splashes use BLEND by default, which mixes each crown over what is behind it. ADD adds the crown's light on top instead. That gives a flash, which suits sparks that land on a floor.

## When to use it

- Rain on a yard, a road or a roof, seen from above. Use it for anything that should mark the ground where the drops land.
- Sparks that land on a floor. The SPARKS preset already has `SPLASH` contacts. Set the colour you want, and set the blend to ADD.
- Not for drizzle or snow. Drizzle leaves rings on puddles instead, and snow, ash and embers leave nothing at all.

## How to add it

What you need: SH4ZAM linked, `include/` on your include path, an effect world with at least one wet volume, and an emitter.

### At load

1. Set up the effect world. Call `sh4der_fx_init(&world, seed)`, then add one volume with `sh4der_fx_volume(&world, index, cx, cy, cz, hx, hy, hz, feather, weight, dry)`. The header's argument defaults are a centre at 0, half sizes of 10, 6 and 10 metres, and the feather `SH4DER_FX_FEATHER`.
2. Set the depth key (the rule that turns distance into the depth value the graphics chip, the PVR, compares) to the same pair the world's own geometry uses, with `sh4der_fx_depth(&world, z_base, z_scale)`. The default, 0 and 1, is the plain 1 / z key.
3. Make the rain. Call `sh4der_emit_init(&rain, seed)`, then `sh4der_emit_preset(&rain, SH4DER_EMIT_RAIN)`.
4. Make the splashes. Call `sh4der_splash_init(&splash, seed)`. If you want, set the size, alpha and untied share with `sh4der_splash_shape`, and the colour and blend with `sh4der_splash_colour`.

### After each `pvr_init`

5. Call `sh4der_emit_setup(&rain)` and `sh4der_splash_setup(&splash)`. Each returns 0 when video memory is short. If the rain's setup returns 0, the rain still draws in `SH4DER_EMIT_TRI` mode (only its textured modes send nothing). If the splashes' setup returns 0, the splashes draw nothing.

### Each frame

6. Set the camera with `sh4der_fx_camera(&world, ex, ey, ez, yaw, pitch, fov_y, w, h)`. The arguments are: the eye position; the yaw, which is 0 along +z and positive toward +x; the pitch, which is positive when looking up; the whole vertical field of view, in radians; and the screen size, in pixels. If it returns 0, it did not accept the values, and then nothing is drawn.
7. Once per game step, call `sh4der_fx_step(&world, dt)`. If the wind changes, call `sh4der_fx_wind` before it.
8. In the translucent list, after the world, draw the rain with `sh4der_emit_draw(&rain, &world, SH4DER_EMIT_TRI, weight)`. Then draw the splashes with `sh4der_splash_draw(&splash, &rain, &world, weight)`, using the same weight.

`weight` runs from 0 to 1, where 1 is full rain. `sh4der_fx_eye_weight(&world)` gives the weight at the eye. It is 0 in a room under a dry box.

### At exit

9. At exit, call `sh4der_splash_free(&splash)` and `sh4der_emit_free(&rain)`.

### Code sketch

```c
#include "sh4der_fxbase.h"
#include "sh4der_emit.h"
#include "sh4der_splash.h"

static sh4der_fxworld_t world;
static sh4der_emit_t rain;
static sh4der_splash_t splash;

void rain_init(void) {                      /* at load */
    sh4der_fx_init(&world, 1);
    sh4der_fx_volume(&world, 0, 0.0f, 0.0f, 0.0f, 10.0f, 6.0f, 10.0f, SH4DER_FX_FEATHER, 1.0f, 0);
    sh4der_fx_depth(&world, 0.0f, 1.0f);    /* the same pair as the world's own geometry */
    sh4der_emit_init(&rain, 1);
    sh4der_emit_preset(&rain, SH4DER_EMIT_RAIN);
    sh4der_splash_init(&splash, 5);
}

int rain_setup(void) {                      /* after every pvr_init; 0: video memory was short */
    return sh4der_emit_setup(&rain) && sh4der_splash_setup(&splash);
}

/* Each frame. The camera, the step's length dt in seconds, and weight from 0 to 1. */
void rain_frame(float ex, float ey, float ez, float yaw, float pitch, float fov_y, int w, int h,
                float dt, float weight) {
    sh4der_fx_camera(&world, ex, ey, ez, yaw, pitch, fov_y, w, h);
    sh4der_fx_step(&world, dt);
    /* ... the world is drawn into the opaque list here ... */
    /* inside the translucent list, after the world: */
    sh4der_emit_draw(&rain, &world, SH4DER_EMIT_TRI, weight);
    sh4der_splash_draw(&splash, &rain, &world, weight);
}

void rain_exit(void) {
    sh4der_splash_free(&splash);
    sh4der_emit_free(&rain);
}
```

## Settings that matter

The values below come from the README's "Splash tuning" section. The first group is set in code, with `sh4der_splash_init` and the setter calls. The second group is set by macros in the header.

| Setting | Default | What it does |
|---|---|---|
| crown size (`sh4der_splash_shape`) | 0.12 m | The side of a crown's square, in metres. The setter keeps it between 0.03 and 0.5. |
| alpha (`sh4der_splash_shape`) | 0.5 | How solid the crown is, from 0 to 1. |
| untied share (`sh4der_splash_shape`, `extra`) | 1 | From 0 to 1. Scales the untied splashes. At 0, only the drops' own splashes are left. |
| colour and blend (`sh4der_splash_colour`) | (0.85, 0.88, 0.90, 1), BLEND | The crown's colour, and whether it is drawn with BLEND or ADD. |
| `SH4DER_SPLASH_REACH` | 6.0 | How far from the eye splashes are drawn, in metres. |
| `SH4DER_SPLASH_LIFE` | 0.2 | How long a splash lasts, in seconds. |
| `SH4DER_SPLASH_EXTRA_PER_CELL` | 3 | How many untied splashes a ground square holds at weight 1. |
| `SH4DER_SPLASH_EXTRA_CELL` | 1.0 | The side of an untied splash's ground square, in metres. |
| `SH4DER_SPLASH_EXTRA_HZ` | 3.0 | How many times a second each untied splash fires. |
| `SH4DER_SPLASH_GROW` | 0.6 | The share of its size that a crown grows by over its life. |
| `SH4DER_SPLASH_FADE_W` | 1.5 | The width of the fade that ends at the reach, in metres. It applies to untied splashes only. A drop's own splash uses the shorter of `SH4DER_FX_FADE_W` and half the reach. |
| `SH4DER_SPLASH_MAX_DRAW` | 64 | The most splashes one draw sends. |
| `SH4DER_SPLASH_ATLAS_SIDE` | 64 | The atlas's side, in texels. The atlas has four cells, each half that side. |

## Pitfalls

- **Load the texture before the transfer queue starts.** The texture goes into video memory by PVR DMA, and the transfer queue (`sh4der_dmaq`) holds that channel from `sh4der_dmaq_init` on, so the copy is refused. Call the setup before `sh4der_dmaq_init`, between scenes.
- **Use the rain's own emitter and weight.** A splash belongs to a drop that the rain drew. Another emitter, or another weight, gives splashes that do not match the rain.
- **Only an emitter with `SPLASH` contacts makes splashes.** An emitter set to `SH4DER_EMIT_CONTACT_RINGS` (drizzle) or `NONE` draws nothing here.
- **Draw after the world, and use the world's depth key.** Draw the splashes after the world, and give `sh4der_fx_depth` the same pair of numbers as the world's own geometry. Otherwise the crowns can show through walls, or sit wrongly behind nearby geometry.
- **The draw opens no list and waits for nothing.** The translucent list must already be open when you call it. No call in the splash path loads or reads XMTRX (the chip's transform matrix).
- **Call `sh4der_splash_setup` after every `pvr_init`.** If it returns 0, nothing is drawn.
- **Call `sh4der_fx_camera` every frame, before the draws.** The untied splashes are culled (left out when they are not in view) using the camera that this call sets. An old camera picks the wrong ones.
- **A dry room gets no untied splashes.** That is by design. The drops' own splashes are the only ones there.

## Related

- [Particle Emitter](emit.md): the rain itself, and the rules for sending it that the splash follows.
- [Effect World](fxbase.md): where it rains, and the walk over contacts that finds where drops land.
- [Sparks and Tracers](spark.md): the quad each crown is drawn with.
- [Puddles](puddle.md): the rings that drizzle and rain leave in puddles, taken from the same atlas.
- [Water and weather](../start-here/genre-water-and-weather.md): the genre guide.
- [The weather demo](../../demo/weather/README.md): a night street in rain with splashes and puddles, in one program.
