---
title: "Skateboard run [skate]: a rider's tricks as a function of the clock"
tags: [effect, skate, character, animation, routine, prototype]
updated: 2026-11-30
sources: [include/sh4der_skate.h, test/skate_test.c, demo/skater/skater_scene.h, README.md "The skate effect", AGENTS.md "Files"]
---
# Skateboard run [skate]: a rider's tricks as a function of the clock

**What you will learn:** how a skateboard rider's run (pushing, rolling, a hop, a kickflip) comes from one function of the time, and what is not yet known.
**For:** a programmer animating a skater or a wheeled toy without keeping any state.

> **In plain words.** You tell the function how many seconds have passed. It tells you where the board is, which way it points, how deep the rider is crouched, how high the board is and how far it has spun. Nothing is remembered between calls, so you can jump to any second or replay a run exactly.

## Try this first

1. `sh4der_skate_init(&p)`: a ring of 3.2 m, 2.6 m/s, a 6.4 s cycle, an ollie of 0.32 m, a speed breathe of 0.25 (ADVISED, NOT RUN).
2. Each frame `sh4der_skate_at(&p, seconds, &s)`. Place the board at `s.x`, `s.z`, turned by `s.heading`, lifted by `s.hop`, nose up by `s.pitch`, spun by `s.flip`. Crouch the rider by `s.crouch`; use `s.push_amt` and `s.push_phase` for the pushing foot; a wheel turns `s.dist` over its radius.
3. Pose the rider through [boxfig](boxfig.md) (`demo/skater/skater_scene.h` shows it).

**NOT RUN on a console.** Header: [sh4der_skate.h](../../include/sh4der_skate.h). Guide: [Surfaces and materials](../start-here/genre-surfaces-and-materials.md).

## What it does

A cycle repeats. Shares of it: 0 to 0.35 three pushes; 0.35 to 0.62 rolling; 0.62 to 0.70 down into a crouch; 0.70 to 0.80 in the air (an ollie on a parabola, the nose rising and falling back); 0.80 to 1 rolling out. Every second cycle the board also turns once in the air: a kickflip. Every number is continuous across the edges, so a pose built on it does not jump.

## Cost

| Item | Cost | Status |
|---|---|---|
| A call | a few multiplies, two sine-cosines, one arc tangent; no state | ESTIMATE, counts |
| Console time | none | NOT RUN |

## Recommended limits

- Pass the real time since the run began. A bad time or setting is refused and nothing is written.
- `breathe` 0 to 0.5: above that the speed could go backward.
- Status ADVISED.

## Tuning

| Macro | Default | Meaning | Status |
|---|---|---|---|
| `SH4DER_SKATE_PUSH_END` | 0.35 | Share where the pushes end | ADVISED, NOT RUN |
| `SH4DER_SKATE_ROLL_END` | 0.62 | Share where the crouch begins | ADVISED, NOT RUN |
| `SH4DER_SKATE_POP` | 0.70 | Share where the board leaves the ground | ADVISED, NOT RUN |
| `SH4DER_SKATE_LAND` | 0.80 | Share where it lands | ADVISED, NOT RUN |
| `SH4DER_SKATE_PUSHES` | 3 | Pushes in the push share | ADVISED, NOT RUN |

## Pitfalls

- `flip` is an angle 0 to 2 pi, not a count of turns.
- The path is a ring starting at the origin; add your own offset to ride elsewhere.

## Related

- [Block characters [boxfig]](boxfig.md)
- [Shell fur [fur]](fur.md)
