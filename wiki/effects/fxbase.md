---
title: "Effect world [fxbase]: where rain, snow, ash and embers fall, and how the wind moves them"
tags: [effect, fxbase, particles, weather, wind, prototype]
updated: 2026-12-04
sources: [include/sh4der_fxbase.h, test/fxbase_test.c, test/fx_harness.h, tools/check_nodes.py, README.md "The fx base"]
---
# Effect world [fxbase]: where rain, snow, ash and embers fall, and how the wind moves them

**What you will learn:** how one record says where an effect is, how strong, and how the wind moves it, so every particle emitter can share it.
**For:** a programmer adding falling or floating particles round the player (rain, snow, ash, sparks, embers), or writing a new emitter.

> **In plain words.** You draw boxes in your level: "it rains in here" and "it is dry in here" (a room, a doorway, under a bridge). Each box has a soft edge, so when you walk into the rain it starts gently instead of switching on. The ground round the player is cut into squares, and each square always holds the same raindrops in the same places, worked out from a number, so nothing is stored for each drop and nothing jumps when you turn round. Your game tells it the wind each step (how strong the gust is, and where it blows); the particles lean and drift with it. It draws nothing itself. An emitter, such as the [emit effect](emit.md), asks it for the particles and draws them.

## Try this first

1. `sh4der_fx_init(&world, 1)` once at load.
2. One wet box round your level: `sh4der_fx_volume(&world, 0, cx, cy, cz, hx, hy, hz, SH4DER_FX_FEATHER, 1.0f, 0)`. `SH4DER_FX_FEATHER` = 4.0 m (ADVISED, NOT RUN). A dry room inside it: the same call with index 1 and dry = 1.
3. Each frame: `sh4der_fx_camera(&world, eye_x, eye_y, eye_z, yaw, pitch, fov_y, 640, 480)`. Yaw 0 looks along +z, a positive yaw turns toward +x, a positive pitch looks up, all in radians.
4. Each game step: `sh4der_fx_wind(&world, gust, ahead, dir, 1.5f, 8.0f)`, then `sh4der_fx_step(&world, dt)`. With no gust schedule yet, pass gust 0 and ahead -1: a steady 1.5 m/s wind.
5. Leave the field's size at its defaults: `SH4DER_FX_CELL` = 2.0 m, `SH4DER_FX_REACH` = 12.0 m, `SH4DER_FX_PER_CELL` = 12 (ADVISED, NOT RUN).

**NOT RUN on a console.** Header: [sh4der_fxbase.h](../../include/sh4der_fxbase.h). Guides: [Water and weather](../start-here/genre-water-and-weather.md), [what do you want](../start-here/what-do-you-want.md).

## What it does

- **Boxes with soft edges.** Up to 8 boxes (`SH4DER_FX_VOLUMES`). A wet box brings the effect; a dry box takes it away. The strength at a point is the strongest wet box there, times what the strongest dry box leaves. Particles fall through a band from the box's floor, as high as the box but never more than `SH4DER_FX_HEIGHT` = 12 m.
- **A field fixed to the world.** The ground is cut into 2 m squares. Each square's particles come from a hash of the square and the particle's number: where it stands, where it is in its fall, how fast it falls, how it sways. The squares are visited from the nearest outward, and squares out of view are skipped. Far particles fade out over the last `SH4DER_FX_FADE_W` = 4 m.
- **Weaker means fewer, never different.** At strength 0.3 each square keeps its first particles; at 0.6 it keeps those and more. So as you walk out of the rain, drops vanish one by one; none jump.
- **Wind from your game.** Your game owns the gusts (its wind sound plays them too). Each step it passes this step's gust level (0 calm, 1 full), the level a little later (`ahead`, so the picture can lead the sound a touch; below 0 if you have none), the direction in degrees (0 blows toward +z, 90 toward +x), and the wind speed at calm and at full gust. There is no gust timer in the library.
- **A clock that never jumps.** The clock wraps every `SH4DER_FX_CLOCK_WRAP` = 1280 s, and every movement repeats a whole number of times in that, so the wrap is invisible. The wind's push is kept as whole squares plus a remainder, so it stays exact after hours.

## Node blocks (for a node graph)

Every public call a graph may place has a `kosmos:node` comment above it: its stage (setup, step, frame or pure: a pure node can be read any time and only gives a value back), its arguments with labels, ranges, defaults and units (a direction may be left unwired and take the sun's, and a table of settings the build fills, such as per-layer fade distances, is an array with its count beside it), its outputs, its choices (a choice pin: rain, drizzle or snow, say; an output can be a choice too, such as a material, and so can a value an event carries) and the tuning macros it shows. The weight at the eye (`sh4der_fx_eye_weight`, "is the player in the rain?") is a pure node. `tools/check_nodes.py` checks every block against the C code under it; `make test` runs it.

The words a block uses:

- **The camera's field of view** (`fov_y`, given to `sh4der_fx_camera`): the whole height of the view, from the top edge of the screen to the bottom, as an angle in radians, 0.05 to 3. The library halves it itself.
- **The sun** (`runtime=sun`, on a direction pin left unwired): the direction from the surface toward the sun, one unit long. The light vectors of the sub-surface, shadow-map and light calls point that way, toward the light. The soft shadows (`sh4dow_prepare`, and `away` in the foot cones) take the way the light travels instead, so the shadow falls that way.
- **Needs a texture** (`needs: texture`, on a setup call): the effect's drawing uses a texture in video memory that this call makes, or that another setup made (the puddles use the splash atlas). Make the call after every `pvr_init` and count the video memory it makes. If it returns 0 the texture is not there, and the textured drawing sends nothing; the emitter's TRI mode still draws.
- **Static light** (`static_light: yes`, on a call that draws): the drawing reads no light direction. Its colour is a pin, so a light that moves costs it nothing. A node that takes a light has a sun pin instead, and that is where the fixed-light rule ([static lights](../methods/static-lights.md)) applies. A block with no `static_light` line says nothing either way.

## Cost

| Item | Cost | Status |
|---|---|---|
| RAM | 760 B a world, 32 B a field, 136 B an iterator (sizeof on a 64-bit host) | COUNTED on the host, 2026-12-04 |
| Video memory | none | exact |
| CPU | a hash, a fall and a view transform a particle; a box test a square | ESTIMATE, counts |
| Console time | none measured | NOT RUN |

## What the host tests show

`test/fxbase_test.c`, on SH4ZAM's software back end (MEASURED, host only):

- The wind's push over 100,000 steps is within 0.00002 m of a double-precision sum.
- A particle followed from step to step never moves more than the wind and its fall allow, across square wraps and the clock's wrap.
- Strength 0.3 gives 61 particles and 0.6 gives 109, and every one of the 61 is among the 109.
- A dry room inside a wet box: 0 particles inside it.

## Tuning

The whole table is in README "Fx base tuning". The ones you will touch first:

| Macro | Default | Meaning | Status |
|---|---|---|---|
| `SH4DER_FX_FEATHER` | 4.0 | Soft edge of a box, metres | ADVISED, NOT RUN |
| `SH4DER_FX_CELL` | 2.0 | Side of a square, metres | ADVISED, NOT RUN |
| `SH4DER_FX_REACH` | 12.0 | How far from the eye particles are made, metres | ADVISED, NOT RUN |
| `SH4DER_FX_PER_CELL` | 12 | Particles a square holds at full strength | ADVISED, NOT RUN |
| `SH4DER_FX_LEAD` | 0.5 | How far the picture leads the gust, toward `ahead` | ADVISED, NOT RUN |

## Planned

- Weather rows (rain, drizzle, snow), splashes and puddles sit on this base later.
- Sprite particles (a picture a particle) are planned for the emitter, not built.

## Pitfalls

- Call `sh4der_fx_wind` before `sh4der_fx_step`, every step.
- `ahead` is a gust level, not a time. Read your schedule twice: once now, once a little later.
- Set `sh4der_fx_depth` to the same depth pair your world sends, or particles sort behind it.

## Related

- [Emitter [emit]](emit.md): draws this base's particles.
- [Drifting specks [motes]](motes.md): a field round a source instead of round the player.
