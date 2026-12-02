---
title: "Camera shake [shake]: a jolt that fades with time and distance"
tags: [effect, shake, camera, routine, prototype]
updated: 2026-12-01
sources: [include/sh4der_shake.h, test/shake_test.c, README.md "The shake effect", AGENTS.md "Files"]
---
# Camera shake [shake]: a jolt that fades with time and distance

**What you will learn:** how an explosion near the camera jolts it, what each setting does, and what is not yet known.
**For:** a programmer who wants the camera to shake after a rocket, a heavy landing or a big gun, and to ignore a bullet.

> **In plain words.** You tell the function how strong the hit was, how long ago it happened and how far the camera is from it. It tells you how far to nudge the camera and how much to tilt it this frame. A big hit close by shakes hard and settles in under a second. The same hit far away, or a tiny bullet, does nothing. It remembers nothing, so any moment can be asked for at any time.

## Try this first

1. `sh4der_shake_init(&p)`: reach 40 m, 0.8 s, 13 Hz, 0.08 m, 0.03 rad, cutoff 0.05 (ADVISED, NOT RUN).
2. Each frame, for each live impact: `sh4der_shake_at(&p, strength, age, distance, seed, &s)`. Strength 1 is a rocket; about 0.02 is a bullet and gives nothing at all.
3. With more than one impact, `sh4der_shake_add` the results.
4. Move your camera's eye by `s.offset` (x right, y up, z forward, in the camera's own axes) and roll its up vector by `s.roll`. Do not shake the HUD.

**NOT RUN on a console.** Header: [sh4der_shake.h](../../include/sh4der_shake.h). Guides: [Surfaces and materials](../start-here/genre-surfaces-and-materials.md), [what do you want](../start-here/what-do-you-want.md).

## Try this first: a launch kick

For one heavy, low jolt (a launcher's back-blast, a big gun's kick) instead of a buzz. The camera is shoved sideways, dips a little, leans, swings once the other way and settles in half a second. The weapon's side picks the way.

1. `sh4der_shake_kick_init(&k)`: push 0.4 m, back 0.04 m, down 0.1 m, roll 0.03 rad, vary 0.25, 0.5 s, 3 Hz, rise 0.06 s, decay 5 (ADVISED).
2. Each frame after the launch: `sh4der_shake_kick_at(&k, strength, side, age, seed, &s)`. Strength 0 .. 1 (held at 1). `side` is a float held to -1 .. 1: +1 shoves the camera to the right first, -1 to the left, 0 gives no shove and no lean (only the dip and the small push back), 0.5 is half. A different `seed` a shot changes the small parts (dip, push back, lean) by up to `vary`; the shove is the same.
3. `sh4der_shake_add(&sum, &s)` to join it with an impact's shake, then move the camera by `sum.offset` in its own axes (x right, y up, z forward) and roll it by `sum.roll`. Camera only, never the physics.

The largest shove at strength 1 is about half of `push`. The shove goes out, back once, and to rest (3 crossings of zero in the half second, checked in `test/shake_test.c`). More `push` is a heavier gun; lower `freq` a slower swing; `back` 0 takes the part along z away. NOT RUN on a console.

## What it does

Each axis is two sine waves that never line up, so the shake looks random but is the same every time for the same `seed`. Its size is the strength, times a fade by distance (full at the impact, nothing from `reach`), times a fade by age (full at 0, nothing from `time_s`). Both fades are squared, so the shake dies away smoothly. A strength under `cutoff` is exactly nothing.

## Cost

| Item | Cost | Status |
|---|---|---|
| A call | 8 sine-cosines, 2 reciprocals, a few multiplies; no memory | ESTIMATE, counts |
| Console time | none | NOT RUN |

## Recommended limits

- Distance in metres. A bad value is refused and nothing is written.
- Keep the offset under about 0.1 m and the roll under about 0.05 rad (ADVISED): more reads as the picture breaking.
- Status ADVISED. To prove a setting: look at it on a console with a rocket at 3 m and at 30 m.

## Tuning

| Macro | Default | Meaning | Status |
|---|---|---|---|
| (fields of `sh4der_shake_params_t`) | reach 40, time_s 0.8, freq 13, offset 0.08, roll 0.03, cutoff 0.05 | see the header | ADVISED, NOT RUN |
| (fields of `sh4der_shake_kick_params_t`) | push 0.4, back 0.04, down 0.1, roll 0.03, vary 0.25, time_s 0.5, freq 3, rise_s 0.06, decay 5 | the launch kick | ADVISED, NOT RUN |

## Pitfalls

- The offset is in the camera's axes. Rotate it into the world before adding it to the eye.
- A rocket's `seed` should differ from the next rocket's, or two close hits shake in step.

## Related

- [Skateboard run [skate]](skate.md): another pure function of the clock.
