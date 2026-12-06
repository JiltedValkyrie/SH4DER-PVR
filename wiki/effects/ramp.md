---
title: "Distance ramp [ramp]: one linear 0..1 ramp between two distances"
tags: [effect, ramp]
updated: 2026-12-06
sources: [include/sh4der_ramp.h, test/ramp_test.c, README.md "The ramp helper", AGENTS.md "Files"]
---
# Distance ramp [ramp]: one linear 0..1 ramp between two distances

**What you will learn:** how to turn a distance into a strength that eases from 0 to 1 between two distances, in the two forms the header offers (one call, or a prepared ramp for a loop), and what each one needs.
**For:** a programmer fading a shadow, a fog, a level of detail or a light's reach by the camera's distance.

> **In plain words.** A ramp is a number that rises or falls smoothly from 0 to 1 between two distances, such as a shadow that fades in as you walk toward it. The ramp draws nothing itself. Other code uses the number as a strength. Use a ramp when a strength should ease in or out with distance, instead of switching on or off at a single distance.

A reciprocal is 1 divided by a number. The prepared form (see Variants) takes one once, and the one-call form takes one each time it is called.

## What it looks like

Nothing on its own. The ramp is a helper: it returns a number. Where that number goes decides the picture. A shadow multiplied by it fades in over the distance; a light's brightness multiplied by it dims toward the far end.

## How to add it

The header is `include/sh4der_ramp.h`. It has no tuning macros: the two distances are yours. Pick them from where the effect starts and where it is full.

1. **Pick the two distances.** Where the effect starts (`from`) and where it is full (`to`), in the same units as the distance you will pass in.
2. **For one point, one call:** `sh4der_ramp_in(from, len, d)` gives 0 up to `from`, 1 from `from + len` on, and a straight line between. `len` is the length of the fade, not the end distance. It takes one reciprocal each time it is called.
3. **For a loop, prepare the ramp once:** `sh4der_ramp_t r; sh4der_ramp_make(&r, from, to);` takes the reciprocal once at load or once per setup.
4. **Then, for each point:** `sh4der_ramp_up(&r, d)` rises from 0 at `from` to 1 at `to`. `sh4der_ramp_down(&r, d)` is the complement: 1 at `from`, 0 at `to`, the fade-out with distance.
5. **Use the number** as a strength: multiply it into the shadow, the fog, the light's alpha or the level of detail.

A ramp whose end is at or before its start, or whose length is 0 or less, is a step at the start. `sh4der_ramp_in` gives 1 from `from` on, and `sh4der_ramp_make` gives a step at `from`. A step is a sudden change, not a fade, so do not rely on one to fade.

## Variants

| Form | Calls | Use it when |
|---|---|---|
| One call | `sh4der_ramp_in(from, len, d)` | One point, or a few points each frame |
| Prepared, rising | `sh4der_ramp_make` once, then `sh4der_ramp_up` | Many points every frame over the same two distances |
| Prepared, falling | `sh4der_ramp_make` once, then `sh4der_ramp_down` | A strength that fades out with distance |

The prepared form stores two floats, 8 bytes in all: the distance `from`, and the reciprocal of the length. A step is stored with a reciprocal of 0, and the functions check for that case.

## Settings

The ramp has no macros. The two distances are the caller's.

| Setting | Value | What it does |
|---|---|---|
| `from` | the caller's | The distance where the ramp leaves 0 (rising) or 1 (falling) |
| `to` | the caller's | The distance where the ramp is full (rising) or gone (falling). `sh4der_ramp_make` takes this name. `sh4der_ramp_in` takes `len` instead, the length of the fade, which is `to` minus `from` |

## Pitfalls

- **Prepare the ramp for a loop.** The one-call form takes a reciprocal each time it is called. The prepared form takes it once, and then does only a multiply and a clamp for each point.
- **The output is clamped to 0 .. 1** for any distance, including far outside the range. You never need to clamp it again.
- **A ramp whose two ends are the same is a step, not a divide by zero.** Do not rely on a step to fade.
- **The ramp runs on the main processor (the CPU).** It is for a strength the program works out. A strength that the PVR (the graphics chip) must work out for each pixel, from a texture, is a different job.
- **The reciprocal takes a positive length.** The header passes it only lengths above zero; do not bypass that by writing your own divide.

## Related

- [Light pools [pool]](pool.md): a fade by distance for light pools, which uses this ramp for its lamp's reach.
- [Sun shadow map [psm]](psm.md): shadow tiles and the shadow demo.
- [Fake anisotropic filter [fakeaf]](fakeaf.md): its distance ranges fade between copies with this ramp.

Header: [include/sh4der_ramp.h](../../include/sh4der_ramp.h). Test: [test/ramp_test.c](../../test/ramp_test.c), which runs with `make test`.
