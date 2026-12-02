---
title: "Impacts [impact]: dust, sparks, holes, fireballs and debris where a shot lands"
tags: [effect, impact, particles, explosion, routine, prototype]
updated: 2026-12-01
sources: [include/sh4der_impact.h, include/sh4der_impact_rocket.h, src/sh4der_impact.c, test/impact_test.c, include/sh4der_shake.h, README.md "The impact effect", AGENTS.md "Files"]
---
# Impacts [impact]: dust, sparks, holes, fireballs and debris where a shot lands

**What you will learn:** what a bullet hit and a rocket hit draw, how to call it, what each setting does, what it costs in the worst case, and what is not yet known.
**For:** a programmer adding shooting or explosions on flat ground to a Dreamcast game built on SH4DER-PVR.

> **In plain words.** When a bullet lands it kicks up a puff of dust, throws a few sparks and leaves a small hole that stays for a few seconds. When a rocket lands it flashes, burns in a fireball, smokes, sends a bright ring racing along the ground, throws glowing chunks of debris that cool as they fall, and leaves a scorch mark with a few embers. You tell the library where and when something hit. It remembers only the list of hits, and works out every puff and spark from the hit's age, so firing fast costs very little memory. A rocket can also shake the camera: see [shake](shake.md).

## Try this first

What it is for: a shooting range, a war game's hits, a mortar or grenade.

1. Once after `pvr_init`: `sh4der_impact_init(vram)` with a place for the 8 KB sheet (the shape picture every puff and spark uses), and `sh4der_impact_reset(&im)`.
2. When something lands: `sh4der_impact_spawn(&im, SH4DER_IMPACT_BULLET, x, y, z)` (or `SH4DER_IMPACT_ROCKET`), in metres, ground at y 0. A weapon that fires a stream of hits at one spot should first ask `sh4der_impact_near(&im, kind, x, z, dist)` and drop the hit if it is near a live one (ADVISED: many holes in one spot are what costs the most).
3. Each tick: `sh4der_impact_step(&im, dt)`.
4. Each frame: `sh4der_impact_budget_init(&budget, &im)`, then inside the translucent list after the world `sh4der_impact_draw_tr(&im, &view, &screen, &budget)`, then inside the punch-through list `sh4der_impact_draw_pt(...)` with the same budget. `view` carries the camera's focal length: give it the live value every frame.
5. Camera shake: `sh4der_impact_shake(&im, &params, eye, &out)`, then move your own camera by `out.offset` in its own axes and roll it by `out.roll` ([shake](shake.md)). Bullets give none by default.

The numbers behind each look are the layer tables in `sh4der_impact.h` (bullet) and `sh4der_impact_rocket.h` (rocket). **NOT RUN on a console.** Header: [sh4der_impact.h](../../include/sh4der_impact.h). Guides: [Surfaces and materials](../start-here/genre-surfaces-and-materials.md), [what do you want](../start-here/what-do-you-want.md).

## What it does

- **A bullet:** 2 dust puffs, 4 sparks that fall and end on the ground, a hole (a pale chipped rim) and its dark core. The core is drawn only while it is at least a pixel across, so a far hole is just the rim.
- **A rocket:** a flash, 3 fireball puffs, 4 smoke puffs, a ring on the ground growing to 13 m, 12 pieces of debris that tumble and cool over 0.6 s, a scorch for 10 s and a few embers.
- **How a particle is worked out:** from the hit's seed, the particle's layer and number, and the hit's age. Position is the closed form under gravity (9.8 m/s², y up). Size can ease out. Colour goes over its life or a set time; alpha is held for a share of the life first.
- **The frame budget:** at most 64 camera-facing quads, 48 blended flat marks and 3 added flat marks a frame (115 in all). Rockets are drawn first, then bullets from the newest, so what is cut is the oldest dust and the oldest holes. The debris keeps its room whichever list is drawn first.
- **The pixel rules:** no particle is smaller than its least size on screen (so it never vanishes into the far distance), no camera-facing quad is bigger than 160 pixels of half size (so a flash at the lens does not fill the screen), and a quad under its show size is skipped.

## Cost

| Item | Cost | Status |
|---|---|---|
| Memory | 1,216 B for the hit list at 48 bullets and 2 rockets; 8 KB of video memory for the sheet; 8 KB of RAM while the sheet loads; three polygon headers | FACT (counted from the header) |
| Worst frame | 115 quads, 460 vertices, three headers | ESTIMATE, counts |
| PVR fill | 15 bullet hits a second, about 79,000 pixels at 5 m, about a quarter of one full screen layer | ESTIMATE (the sizes are design assumptions) |
| One tile | many translucent quads stacked in one 32 x 32 tile are what the PVR pays most for: the hardware ledger has 256 sorted translucent triangles in one tile at 6.4 ms against 82 us spread | MEASURED in the ledger for that test, not for this effect |
| Console time | none | NOT RUN |

## Recommended limits

- Spread the hits. `sh4der_impact_near` drops a hit that lands on a live one; a weapon's own scatter does it too (ADVISED).
- Keep `SH4DER_IMPACT_BULLETS` at 48 or fewer; lower it if the holes show cost (ADVISED).
- Draw order: blended marks, blended particles, then added ones. Do not mix a blended quad over an added one in the same pixel the other way round: the library sends them in that order.
- Marks lie 2 to 4 cm over the ground with a depth test of "equal or nearer". A far, slanted view may put that under one depth step. Fallback: lift the marks to 0.05 m, or scale the key (header, THE GROUND). OPEN: test at 5 m and 30 m on a console.
- Status ADVISED. To prove: a full-auto burst and a rocket on a console, PVR and SH-4 time apart.

## Tuning

| Macro | Default | Meaning | Status |
|---|---|---|---|
| `SH4DER_IMPACT_BULLETS` | 48 | Bullet hits kept, each with its hole; the oldest is replaced | ADVISED, NOT RUN |
| `SH4DER_IMPACT_ROCKETS` | 2 | Rocket hits kept, each with its scorch | ADVISED, NOT RUN |
| `SH4DER_IMPACT_PARTICLES` | 64 | Camera-facing quads a frame | ADVISED, NOT RUN |
| `SH4DER_IMPACT_MARKS` | 48 | Blended flat quads a frame | ADVISED, NOT RUN |
| `SH4DER_IMPACT_GLOWS` | 3 | Added flat quads a frame | ADVISED, NOT RUN |
| `SH4DER_IMPACT_GRAVITY` | 9.8 | Metres a second squared, down | FACT |
| `SH4DER_IMPACT_MAX_PX` | 160 | Largest half size of a camera-facing quad, pixels | ADVISED, NOT RUN |
| `SH4DER_IMPACT_SHAKE_ROCKET` | 1.0 | A rocket's shake strength | ADVISED, NOT RUN |
| `SH4DER_IMPACT_SHAKE_BULLET` | 0.02 | A bullet's (under the shake's cutoff, so none) | ADVISED, NOT RUN |
| `SH4DER_IMPACT_SHEET` | 64 | The sheet's side, texels | ADVISED, NOT RUN |

## Pitfalls

- The view's focal length must be the camera's live one. A fixed value makes the pixel rules wrong as soon as the view changes (a windowed and a full-screen view differ).
- The draw sends only what the budget allows: a crowd of hits will quietly lose its oldest dust. That is by design.
- A hit under the ground is raised to y 0. This is for flat ground only; there is no wall decal.
- No mip-maps on the sheet: a far particle is held at its least size instead.

## Related

- [Camera shake [shake]](shake.md)
- [Sparks [spark]](spark.md)
- [Light pools [pool]](pool.md)
