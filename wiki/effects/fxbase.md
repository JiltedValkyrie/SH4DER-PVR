---
title: "Effect world [fxbase]: where rain, snow, ash and embers fall, and how the wind moves them"
tags: [effect, fxbase, particles, weather, wind]
updated: 2026-12-06
sources: [include/sh4der_fxbase.h, test/fxbase_test.c, test/fx_harness.h, tools/check_nodes.py, README.md "The fx base"]
---
# Effect world [fxbase]: where rain, snow, ash and embers fall, and how the wind moves them

**What you will learn:** how one shared record says where a weather or particle effect is, how strong it is and how the wind moves it, so that every particle emitter in your game can use the same one.
**For:** a programmer adding falling or floating particles round the player (rain, snow, ash, sparks, embers), or writing a new emitter.

## What it is

The effect world (the fx base, `sh4der_fxbase.h`) is one record per scene, of type `sh4der_fxworld_t`. It holds the places where an effect happens, the camera, the wind and a clock. It draws nothing itself. A separate piece of code called an emitter, such as the [emit effect](emit.md), asks it for the particles near the player and draws them.

You place boxes in your level. A wet box says "it rains in here" and a dry box says "it is dry in here" (a room, a doorway, the space under a bridge). Each box has a soft edge, called the feather, so when you walk into the rain it starts gently instead of switching on at once.

The ground round the player is cut into squares. Each square always holds the same particles in the same places, because every particle is worked out from a number (a hash) instead of being stored. So nothing is kept in memory for each drop, and nothing jumps when you turn round. Your game tells the effect world the wind once every game step, and the particles lean and drift with it.

**What it looks like:** rain, snow or ash all round the player that thins out softly at a doorway, stays out of dry rooms, and leans with the gusts.

## The parts

| Part | What it does |
|---|---|
| **Boxes** | You can have up to `SH4DER_FX_VOLUMES` (8) boxes. A wet box brings the effect and a dry box takes it away. The strength at a point is the strongest wet box there, multiplied by what the strongest dry box there leaves. Particles fall through a band that starts at the box's floor and is as tall as the box, but at least `SH4DER_FX_BAND_MIN` (1.0 m) and never more than `SH4DER_FX_HEIGHT`. |
| **The field of particles** | The ground is cut into squares `SH4DER_FX_CELL` wide. They are visited nearest first, out to `SH4DER_FX_REACH` from the eye. Squares out of view are skipped, and far particles fade out over the last `SH4DER_FX_FADE_W`. A weaker effect means fewer particles, never different ones: at strength 0.3 a square keeps its first particles, and at 0.6 it keeps those and some more. So as you walk out of the rain, drops vanish one by one. |
| **Wind** | Your game owns the gusts. Each game step it passes in the gust level now, the gust level a little later (`ahead`), the wind direction, and the wind speed at calm and at full gust. The library has no gust timer of its own. |
| **Clock** | The clock wraps round to zero every `SH4DER_FX_CLOCK_WRAP` seconds. Every movement is set to repeat a whole number of times inside that period, so you never see the wrap. The distance the wind has pushed the particles is kept as a count of whole squares plus a remainder, so it stays precise over a long play session. |

## Try this first

1. Once at load: `sh4der_fx_init(&world, 1)`.
2. Put one wet box round your level: `sh4der_fx_volume(&world, 0, cx, cy, cz, hx, hy, hz, SH4DER_FX_FEATHER, 1.0f, 0)`. For a dry room inside it, make the same call with index 1 and the last argument (`dry`) set to 1.
3. Every frame: `sh4der_fx_camera(&world, eye_x, eye_y, eye_z, yaw, pitch, fov_y, 640, 480)`.
4. Every game step: `sh4der_fx_wind(&world, 0.0f, -1.0f, dir, 1.5f, 8.0f)`, then `sh4der_fx_step(&world, dt)`. This gives a steady wind of 1.5 m/s until you have your own gust schedule.
5. Leave the field at its default settings and hand the world to an emitter ([emit](emit.md), with its RAIN preset).

Header: [include/sh4der_fxbase.h](../../include/sh4der_fxbase.h). Guides: [Water and weather](../start-here/genre-water-and-weather.md), [what do you want](../start-here/what-do-you-want.md).

## How to add it

1. **At load:** call `sh4der_fx_init(sh4der_fxworld_t *world, int seed)`.
2. **Place the boxes:** `sh4der_fx_volume(world, index, cx, cy, cz, hx, hy, hz, feather, weight, dry)`. The arguments are the box's centre, its half sizes in metres, the width of its soft edge, its strength from 0 to 1, and 1 for a dry box (0 for a wet one). The index runs from 0 to 7.
3. **Match your depth values:** `sh4der_fx_depth(world, z_base, z_scale)`. Pass the same pair your own geometry uses to make the depth value it sends to the graphics chip (that value is `z_base + z_scale / z`).
4. **Every frame, set the camera:** `sh4der_fx_camera(world, ex, ey, ez, yaw, pitch, fov_y, w, h)`. The axes are: +y is up; a yaw of 0 looks along +z and a positive yaw turns toward +x; a positive pitch looks up. `fov_y` is the whole height of the view as an angle. The camera's angles are in radians; the wind direction and the lean of the streaks are in degrees.
5. **Every game step, set the wind and move the clock:** `sh4der_fx_wind(world, gust, ahead, dir, base, peak)`, then `sh4der_fx_step(world, dt)`.
   - `gust` is this step's gust level, from 0 (calm) to 1 (full gust). Read it from your gust schedule at the moment the picture shows, which the library calls the picture's own lookahead.
   - `ahead` is a second gust level, also from 0 to 1, read from the same schedule `SH4DER_FX_AHEAD_FRAMES` steps (6 by default) later than `gust`. It is a gust level, not a time. The look uses only the difference between `ahead` and `gust`. If you have no second reading, pass a number below 0, and the library uses `gust` in its place.
   - `dir` is in degrees: 0 blows toward +z and 90 toward +x.
   - `base` and `peak` are the wind speed in m/s at calm and at full gust.
6. **Ask how strong the effect is:** `sh4der_fx_eye_weight(world)` says how far the player stands in the effect, from 0 to 1. Use it for a rain sound, or to know whether the player is in the rain at all. `sh4der_fx_weight_at(world, x, z, &ground, &band)` answers the same question at any point.
7. **Writing your own emitter:**
   - Fill a `sh4der_fx_field_t` with `speed`, `jitter`, `sway`, `sway_hz`, the `wind` share, `density`, `weight` and `seed`.
   - Call `sh4der_fx_field_begin(&it, world, &field)`, then call `sh4der_fx_field_next(&it, &particle)` until it returns 0. Each particle comes with its place in the world, its velocity, its alpha and its depth in the view.
   - For the places where drops meet the ground, call `sh4der_fx_contact_begin(&it, world, &field, reach)` and then `sh4der_fx_contact_next(&it, life, &particle)` the same way. It gives only the drops that met the ground less than `life` seconds ago.
   - `sh4der_fx_spark_view(world, min_px, &view)` fills in a spark view, the camera description that `sh4der_spark_quad` takes.

### Comments that describe each call to a node editor

A visual node editor is a graphical tool where you place calls as boxes and wire them together. Every call that such an editor may place has a comment above it that starts with `kosmos:node`. The comment lists the call's stage (setup, step, frame or pure), its arguments with labels, ranges, defaults and units, its outputs, its choices and the tuning macros it shows. The script `tools/check_nodes.py` checks every such comment against the C function under it, and `make test` runs that script.

Some words in these comments need explaining:

- `fov_y` is the whole height of the view in radians, from 0.05 to 3.
- The runtime is the program or engine that calls these functions and supplies values such as the wind, the camera and the sun. `runtime=sun` on a direction that nothing is wired to means the unit direction from the surface toward the sun.
- `needs: texture` on a setup call means the drawing uses a texture this call makes. Call it again after every `pvr_init` (the KallistiOS call that starts the graphics chip).
- `static_light: yes` on a drawing call means it reads no light direction (see [static lights](../methods/static-lights.md)).

## Settings

The whole table is in the README section "Fx base tuning". These are the ones you will change first:

| Macro | Value | Meaning |
|---|---|---|
| `SH4DER_FX_FEATHER` | 4.0 | Width of a box's soft edge, in metres |
| `SH4DER_FX_CELL` | 2.0 | Side of one ground square, in metres |
| `SH4DER_FX_REACH` | 12.0 | How far from the eye particles are made, in metres |
| `SH4DER_FX_PER_CELL` | 12 | Particles each square holds at full strength |
| `SH4DER_FX_HEIGHT` | 12.0 | Tallest band a particle falls through, in metres |
| `SH4DER_FX_FADE_W` | 4.0 | Width of the fade at the far edge, in metres |
| `SH4DER_FX_NEAR` | 0.8 | Particles nearer than this depth in the view are not drawn, in metres |
| `SH4DER_FX_LEAD` | 0.5 | How far the look moves from this step's gust toward `ahead`. 0 uses this step's gust only, 1 uses `ahead` in full, and 0.5 is halfway between. Lean, streak length and sway follow this blend. Drop density follows `ahead` while the gust is rising, and the blend while it falls |
| `SH4DER_FX_AHEAD_FRAMES` | 6 | How many steps after the `gust` reading the game reads `ahead` |
| `SH4DER_FX_SLANT_MAX` | 60.0 | Largest lean of a streak away from upright, in degrees |
| `SH4DER_FX_DT_MAX` | 0.25 | Longest step the clock will take at once, in seconds |

## Pitfalls

- Call `sh4der_fx_wind` before `sh4der_fx_step`, on every step.
- `ahead` is a gust level, not a time. Read the same schedule twice: once for `gust`, and once `SH4DER_FX_AHEAD_FRAMES` steps later for `ahead`.
- Set `sh4der_fx_depth` to the same pair your world uses, or the particles sort behind your geometry.
- If there is no camera, the weight is 0, or no wet box is within reach, the field gives no particles and nothing is sent.

## See also

- [Emitter [emit]](emit.md): draws the particles of this effect world.
- [Splashes](splash.md), [Puddles](puddle.md), [fxcam](fxcam.md): built on the same effect world.
- [Drifting specks [motes]](motes.md): a field of particles round a source instead of round the player.
