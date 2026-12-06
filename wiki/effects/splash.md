---
title: "Rain splashes [splash]: little crowns of water where rain lands, and how to add them"
tags: [effect, splash, particles, weather]
updated: 2026-12-06
sources: [include/sh4der_splash.h, src/sh4der_splash.c, include/sh4der_fxbase.h, include/sh4der_emit.h, test/splash_test.c, demo/weather/weather.c, README.md "The splash effect", README.md "Splash tuning"]
---
# Rain splashes [splash]: little crowns of water where rain lands, and how to add them

**What you will learn:** how the splashes find the place where each drop lands, how the extra splashes are placed, and the calls in order, from the world and the rain to the crowns on the ground.
**For:** a programmer who already has rain from the [emitter](emit.md) on an [effect world](fxbase.md) and wants the ground to show each landing.

> **In plain words.** When a raindrop hits the ground, a tiny crown of water jumps up for a fifth of a second. The library knows exactly where and when each drop lands, because every drop's fall is worked out from a number. So it draws a crown exactly there. Only some drops land where you are looking, so it also puts a few crowns on every square metre of wet ground, each popping up three times a second in a new place. It stores nothing for those. Each crown is a small picture that always faces the camera. Words you may not know are in the [glossary](../glossary.md).

## Try this first

1. At load: `sh4der_splash_init(&splash, seed)`. After every `pvr_init`: `sh4der_splash_setup(&splash)`. It makes the crown atlas in video memory (8,192 bytes). It returns 0 when video memory is short, and then nothing is drawn.
2. Make the rain: `sh4der_emit_preset(&rain, SH4DER_EMIT_RAIN)`. Its drops leave splashes (`SPLASH` contacts). Drizzle leaves rings on puddles instead. Snow, ash and embers leave nothing.
3. Each frame, in the translucent list after the world and the rain: `sh4der_splash_draw(&splash, &rain, &world, weight)`, with the same `weight` you gave the rain.
4. Start from the defaults. The crown is 0.12 metres (`sh4der_splash_shape`), alpha 0.5, the untied share 1, the colour (0.85, 0.88, 0.90, 1) in BLEND. The header's macros are `SH4DER_SPLASH_REACH` 6.0 (metres) and `SH4DER_SPLASH_LIFE` 0.2 (seconds). They are starting values: tune them by eye.
5. Too busy, or too heavy on the frame: lower the untied share first. At 0 only the drops' own splashes are drawn.

Header: [sh4der_splash.h](../../include/sh4der_splash.h). Source: [sh4der_splash.c](../../src/sh4der_splash.c). Guides: [Water and weather](../start-here/genre-water-and-weather.md), [What do you want to make?](../start-here/what-do-you-want.md).

## What it does

Each splash is a camera-facing quad, sent through the spark quad. There are two kinds.

- **The drops' own.** The effect world's contact walk (`sh4der_fx_contact_begin` and `sh4der_fx_contact_next`) lists every drop of the emitter's field that landed less than `SH4DER_SPLASH_LIFE` seconds ago, within `SH4DER_SPLASH_REACH` of the eye. Each is drawn at the place it landed. These are the same drops the rain draws, at the same weight, so a lighter shower has fewer splashes. They are drawn first, nearest first.
- **Untied ones.** On every `SH4DER_SPLASH_EXTRA_CELL` square of ground, `SH4DER_SPLASH_EXTRA_PER_CELL` splashes each fire `SH4DER_SPLASH_EXTRA_HZ` times a second, each time at a new place chosen from a hash. Nothing is stored for them. The untied share (`extra`) scales them, and so does the weight of the ground: none appear in a dry room.

**The look.** A crown stands on the ground. For the first half of its life it is the atlas's first crown. For the second half it is the wider, lower crown, and it fades. It grows by `SH4DER_SPLASH_GROW` of its size over its life. Near the reach an untied splash fades out over `SH4DER_SPLASH_FADE_W` metres; a drop's own splash fades over the shorter of `SH4DER_FX_FADE_W` and half the reach.

**The limit.** At most `SH4DER_SPLASH_MAX_DRAW` splashes a draw, the drops' own first.

**The atlas.** 64 x 64 texels, ARGB4444, made at setup from arithmetic and a hash. It has four cells: two crowns, a ring and a puddle blot. The [puddles](puddle.md) use the last two.

**The blend.** BLEND by default. ADD gives a flash, which suits sparks that land on a floor.

## When to use it

- Rain on a yard, a road or a roof seen from above: anything that should mark the ground where the drops land.
- Sparks that land on a floor. The SPARKS preset already has `SPLASH` contacts. Set the colour you want and the blend to ADD.
- Not for drizzle or snow. Drizzle leaves rings on puddles, and snow, ash and embers leave nothing.

## How to add it

What you need: SH4ZAM linked, `include/` on the include path, an effect world with at least one wet volume, and an emitter.

### At load

1. Set up the world: `sh4der_fx_init(&world, seed)`, then one volume with `sh4der_fx_volume(&world, index, cx, cy, cz, hx, hy, hz, feather, weight, dry)`. The header's argument defaults are a centre at 0, half sizes of 10, 6 and 10 metres, and the feather `SH4DER_FX_FEATHER`.
2. Set the depth key the world's geometry uses: `sh4der_fx_depth(&world, z_base, z_scale)`. The default, 0 and 1, is the plain 1 / z key.
3. The rain: `sh4der_emit_init(&rain, seed)`, then `sh4der_emit_preset(&rain, SH4DER_EMIT_RAIN)`.
4. The splashes: `sh4der_splash_init(&splash, seed)`. Optionally set the size, alpha and untied share with `sh4der_splash_shape`, and the colour and blend with `sh4der_splash_colour`.

### After each `pvr_init`

5. `sh4der_emit_setup(&rain)` and `sh4der_splash_setup(&splash)`. Each returns 0 when video memory is short. Then the rain still draws in `SH4DER_EMIT_TRI` (only its textured modes send nothing), and the splashes draw nothing.

### Each frame

6. `sh4der_fx_camera(&world, ex, ey, ez, yaw, pitch, fov_y, w, h)`: the eye, the yaw (0 along +z, positive toward +x), the pitch (positive up), the whole vertical field of view in radians, and the screen size in pixels. It returns 0 for values it does not take, and then nothing is drawn.
7. `sh4der_fx_step(&world, dt)` once a game step. Call `sh4der_fx_wind` before it if the wind changes.
8. In the translucent list, after the world: `sh4der_emit_draw(&rain, &world, SH4DER_EMIT_TRI, weight)` for the rain, then `sh4der_splash_draw(&splash, &rain, &world, weight)` with the same weight.

`weight` is 0 to 1, and full rain is 1. `sh4der_fx_eye_weight(&world)` gives the share at the eye, which is 0 in a room under a dry box.

### At exit

9. `sh4der_splash_free(&splash)` and `sh4der_emit_free(&rain)`.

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

/* Each frame. The camera, and the step's dt in seconds. weight: 0 .. 1. */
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

From README "Splash tuning". The first group is set with `sh4der_splash_init` and the setter calls. The second group is a macro in the header.

| Setting | Default | What it does |
|---|---|---|
| crown size (`sh4der_splash_shape`) | 0.12 m | A crown's side, in metres. The setter holds it between 0.03 and 0.5. |
| alpha (`sh4der_splash_shape`) | 0.5 | The crown's alpha, 0 to 1. |
| untied share (`sh4der_splash_shape`, `extra`) | 1 | 0 to 1. Scales the untied splashes. 0 leaves only the drops' own. |
| colour and blend (`sh4der_splash_colour`) | (0.85, 0.88, 0.90, 1), BLEND | The crown's colour, and BLEND or ADD. |
| `SH4DER_SPLASH_REACH` | 6.0 | Splashes are drawn out to this distance from the eye, in metres. |
| `SH4DER_SPLASH_LIFE` | 0.2 | How long a splash lasts, in seconds. |
| `SH4DER_SPLASH_EXTRA_PER_CELL` | 3 | Untied splashes a ground square holds at weight 1. |
| `SH4DER_SPLASH_EXTRA_CELL` | 1.0 | Side of an untied splash's ground square, in metres. |
| `SH4DER_SPLASH_EXTRA_HZ` | 3.0 | Times a second each untied splash fires. |
| `SH4DER_SPLASH_GROW` | 0.6 | Share of its size a crown grows by over its life. |
| `SH4DER_SPLASH_FADE_W` | 1.5 | Width of the fade that ends at the reach, in metres. Untied splashes only; a drop's own splash uses the shorter of `SH4DER_FX_FADE_W` and half the reach. |
| `SH4DER_SPLASH_MAX_DRAW` | 64 | Most splashes one draw sends. |
| `SH4DER_SPLASH_ATLAS_SIDE` | 64 | The atlas's side in texels (four cells of half that side). |

## Pitfalls

- **Use the rain's emitter and the rain's weight.** A splash belongs to a drop that was drawn. Another emitter or another weight gives splashes that do not match the rain.
- **Only an emitter with `SPLASH` contacts splashes.** `SH4DER_EMIT_CONTACT_RINGS` (drizzle) and `NONE` draw nothing here.
- **Draw after the world, with the world's depth key.** Draw the splashes after the world, and give `sh4der_fx_depth` the same pair as the world's own geometry. Otherwise the crowns can show through walls or sit behind near geometry.
- **The draw opens no list and waits for nothing.** The translucent list must already be open. No call in the splash path loads or reads XMTRX.
- **Call `sh4der_splash_setup` after every `pvr_init`.** A 0 means nothing is drawn.
- **Call `sh4der_fx_camera` every frame, before the draws.** The untied splashes are culled with the camera that call set, so a stale camera gives the wrong ones.
- **A dry room gets no untied splashes.** That is by design. The drops' own splashes are the only ones there.

## Related

- [Emitter [emit]](emit.md): the rain, and the sending rules the splash follows.
- [Effect world [fxbase]](fxbase.md): where it rains, and the contact walk that finds the landings.
- [Sparks and tracers [spark]](spark.md): the quad each crown is drawn with.
- [Puddles [puddle]](puddle.md): the rings that drizzle and rain leave in puddles, from the same atlas.
- [Water and weather](../start-here/genre-water-and-weather.md): the genre guide.
- [The weather demo](../../demo/weather/README.md): a night street in rain with splashes and puddles, in one program.
