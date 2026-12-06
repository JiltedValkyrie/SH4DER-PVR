---
title: "Effect world [fxbase]: where rain, snow, ash and embers fall, and how the wind moves them"
tags: [effect, fxbase, particles, weather, wind]
updated: 2026-12-06
sources: [include/sh4der_fxbase.h, test/fxbase_test.c, test/fx_harness.h, tools/check_nodes.py, README.md "The fx base"]
---
# Effect world [fxbase]: where rain, snow, ash and embers fall, and how the wind moves them

**What you will learn:** how one record says where an effect is, how strong it is and how the wind moves it, so every particle emitter can share it.
**For:** a programmer adding falling or floating particles round the player (rain, snow, ash, sparks, embers), or writing a new emitter.

## What it is

You draw boxes in your level: "it rains in here" and "it is dry in here" (a room, a doorway, under a bridge). Each box has a soft edge, so when you walk into the rain it starts gently instead of switching on. The ground round the player is cut into squares, and each square always holds the same particles in the same places, worked out from a number, so nothing is stored for each drop and nothing jumps when you turn round. Your game tells it the wind each step; the particles lean and drift with it.

It draws nothing itself. An emitter, such as the [emit effect](emit.md), asks it for the particles and draws them.

**What it looks like:** rain, snow or ash all round the player that thins out softly at a doorway, stays out of dry rooms, and leans with the gusts.

## The parts

| Part | What it does |
|---|---|
| **Boxes** | Up to `SH4DER_FX_VOLUMES` (8). A wet box brings the effect, a dry box takes it away. The strength at a point is the strongest wet box there, times what the strongest dry box leaves. Particles fall through a band from the box's floor, as high as the box, but at least `SH4DER_FX_BAND_MIN` (1.0 m) and never more than `SH4DER_FX_HEIGHT`. |
| **The field** | The ground cut into `SH4DER_FX_CELL` squares, walked nearest first out to `SH4DER_FX_REACH`; squares out of view are skipped, and far particles fade over the last `SH4DER_FX_FADE_W`. Weaker means fewer, never different: at strength 0.3 a square keeps its first particles, at 0.6 those and more, so drops vanish one by one as you walk out. |
| **Wind** | Your game owns the gusts. Each step it passes the gust level now, the level a little later (`ahead`), the direction and the wind speed at calm and at full gust. There is no gust timer in the library. |
| **Clock** | Wraps every `SH4DER_FX_CLOCK_WRAP` seconds, with every movement a whole number of cycles in it, so the wrap never shows. The wind's push is kept as whole squares plus a remainder, so it stays precise over a long run. |

## Try this first

1. `sh4der_fx_init(&world, 1)` once at load.
2. One wet box round your level: `sh4der_fx_volume(&world, 0, cx, cy, cz, hx, hy, hz, SH4DER_FX_FEATHER, 1.0f, 0)`. A dry room inside it: the same call with index 1 and `dry` = 1.
3. Each frame: `sh4der_fx_camera(&world, eye_x, eye_y, eye_z, yaw, pitch, fov_y, 640, 480)`.
4. Each game step: `sh4der_fx_wind(&world, 0.0f, -1.0f, dir, 1.5f, 8.0f)`, then `sh4der_fx_step(&world, dt)`: a steady 1.5 m/s wind until you have a gust schedule.
5. Leave the field at its defaults and hand the world to an emitter ([emit](emit.md), preset RAIN).

Header: [include/sh4der_fxbase.h](../../include/sh4der_fxbase.h). Guides: [Water and weather](../start-here/genre-water-and-weather.md), [what do you want](../start-here/what-do-you-want.md).

## How to add it

1. **Load:** `sh4der_fx_init(sh4der_fxworld_t *world, int seed)`.
2. **Boxes:** `sh4der_fx_volume(world, index, cx, cy, cz, hx, hy, hz, feather, weight, dry)`: the centre, the half sizes in metres, the soft edge, the strength 0 to 1, and 1 for a dry box. Index 0 to 7.
3. **Depth key:** `sh4der_fx_depth(world, z_base, z_scale)`: the same pair your own geometry sends (the key is `z_base + z_scale / z`).
4. **Every frame:** `sh4der_fx_camera(world, ex, ey, ez, yaw, pitch, fov_y, w, h)`. +y is up; yaw 0 looks along +z and a positive yaw turns toward +x; a positive pitch looks up; `fov_y` is the whole view height as an angle; all in radians.
5. **Every game step:** `sh4der_fx_wind(world, gust, ahead, dir, base, peak)`, then `sh4der_fx_step(world, dt)`. `gust` 0 calm to 1 full; `ahead` the gust level read `SH4DER_FX_AHEAD_FRAMES` steps later, below 0 if you have none; `dir` in degrees (0 blows toward +z, 90 toward +x); `base` and `peak` the wind speed in m/s at calm and at full gust.
6. **Reading it:** `sh4der_fx_eye_weight(world)` says how much the player is in the effect (0 to 1), for a sound, or to know whether the player stands in the effect. `sh4der_fx_weight_at(world, x, z, &ground, &band)` does the same at any point.
7. **Writing an emitter:** fill a `sh4der_fx_field_t` (`speed`, `jitter`, `sway`, `sway_hz`, `wind` share, `density`, `weight`, `seed`), then `sh4der_fx_field_begin(&it, world, &field)` and `sh4der_fx_field_next(&it, &particle)` until it returns 0. Each particle has its world place, velocity, alpha and view depth. Where drops meet the ground: `sh4der_fx_contact_begin(&it, world, &field, reach)` and `sh4der_fx_contact_next(&it, life, &particle)`. `sh4der_fx_spark_view(world, min_px, &view)` fills a spark view for `sh4der_spark_quad`.

### Node blocks

Every call a node graph may place has a `kosmos:node` comment above it: its stage (setup, step, frame or pure), its arguments with labels, ranges, defaults and units, its outputs, its choices and the tuning macros it shows. `tools/check_nodes.py` checks every block against the C under it; `make test` runs it. The words a block uses: `fov_y` is the whole view height in radians, 0.05 to 3; `runtime=sun` on an unwired direction means the unit direction from the surface toward the sun; `needs: texture` on a setup call means the drawing uses a texture that call makes (call it after every `pvr_init`); `static_light: yes` on a draw means it reads no light direction (see [static lights](../methods/static-lights.md)).

## Settings

The whole table is in README "Fx base tuning". The ones you will touch first:

| Macro | Value | Meaning |
|---|---|---|
| `SH4DER_FX_FEATHER` | 4.0 | Soft edge of a box, metres |
| `SH4DER_FX_CELL` | 2.0 | Side of a square, metres |
| `SH4DER_FX_REACH` | 12.0 | How far from the eye particles are made, metres |
| `SH4DER_FX_PER_CELL` | 12 | Particles a square holds at full strength |
| `SH4DER_FX_HEIGHT` | 12.0 | Highest band a particle falls through, metres |
| `SH4DER_FX_FADE_W` | 4.0 | Width of the far fade, metres |
| `SH4DER_FX_NEAR` | 0.8 | Particles nearer than this view depth are not drawn, metres |
| `SH4DER_FX_LEAD` | 0.5 | How far the picture leads the gust, toward `ahead` |
| `SH4DER_FX_AHEAD_FRAMES` | 6 | Steps ahead your game reads its gust for `ahead` |
| `SH4DER_FX_SLANT_MAX` | 60.0 | Largest lean of a streak from upright, degrees |
| `SH4DER_FX_DT_MAX` | 0.25 | Longest step the clock takes, seconds |

## Pitfalls

- Call `sh4der_fx_wind` before `sh4der_fx_step`, every step.
- `ahead` is a gust level, not a time. Read your schedule twice: once now, once a little later.
- Set `sh4der_fx_depth` to the same pair your world sends, or particles sort behind it.
- No camera, a weight of 0 or no wet box within reach: the field gives no particles, and nothing is sent.

## See also

- [Emitter [emit]](emit.md): draws this base's particles.
- [Splashes](splash.md), [Puddles](puddle.md), [fxcam](fxcam.md): built on the same world.
- [Drifting specks [motes]](motes.md): a field round a source instead of round the player.
