---
title: "Impacts [impact]: dust, sparks, holes, fireballs and debris where a shot lands"
tags: [effect, impact, particles, explosion, routine]
updated: 2026-12-06
sources: [include/sh4der_impact.h, include/sh4der_impact_rocket.h, src/sh4der_impact.c, test/impact_test.c, include/sh4der_shake.h, include/sh4der_spark.h, README.md "The impact effect"]
---
# Impacts [impact]: dust, sparks, holes, fireballs and debris where a shot lands

**What you will learn:** how to make a bullet hit and a rocket hit draw their dust, sparks, holes, fireballs, smoke, ground rings, debris and scorch marks on flat ground, how to call the library, what each setting does, and what to watch for.

**For:** a programmer adding shooting or explosions on flat ground to a Dreamcast program built on SH4DER-PVR.

> **In plain words.** When a bullet lands it kicks up a puff of dust, throws a few sparks and leaves a small hole that stays for a while. When a rocket lands it flashes, burns in a fireball, smokes, sends a bright ring racing along the ground, throws glowing chunks of debris that cool as they fall, and leaves a scorch mark with a glowing spot on it. You tell the library where and when something hit. The library remembers only the list of hits. Every puff and spark is worked out from the hit's age, so firing fast needs very little memory. A rocket can also shake the camera: see [shake](shake.md).

## What it looks like

- **A bullet:** two dust puffs that spread and fade, four sparks that fall, arc and end on the ground, and a hole: a pale chipped rim with a dark core. The core shows only when the hole's half size on screen is at least 1 pixel (2 pixels across), so a far hole is just the rim.
- **A rocket:** a bright flash, three fireball puffs, four smoke puffs, a ring on the ground that grows out to a 13 m half size, twelve pieces of debris that tumble and cool as they fall, and a scorch that stays for 10 seconds with a small glow lying on it.
- **Far particles** are never smaller than a least size on screen, so they do not vanish into the distance. **Near camera-facing quads** are capped at 160 pixels of half size, so a flash at the lens does not fill the screen.

## How to add it

The library keeps the list of hits, works out each particle, sorts out the budget and draws. You call six or seven functions.

**Once, at load:**

1. After `pvr_init`, take 8 KB of video memory for the sheet (the shape picture every puff and spark uses) and pass it to `sh4der_impact_init(vram);`. Use `pvr_mem_malloc(8192)` for `vram`. It returns 1, or 0 for a NULL, and then the draws do nothing. Call it again after any PVR start that clears video memory.

2. Declare `sh4der_impact_t im;` and call `sh4der_impact_reset(&im);` once.

**When something lands:**

3. Call `sh4der_impact_spawn(&im, SH4DER_IMPACT_BULLET, x, y, z);` or `SH4DER_IMPACT_ROCKET`. The point is in metres, with the ground at y 0. A y under 0 is raised to 0. It returns 1, or 0 for a bad kind or a point that is not a number (those are counted in `im.refused`).

4. A weapon that fires a stream of hits at one spot should first call `sh4der_impact_near(&im, kind, x, z, dist);`. It returns 1 when a live impact of that kind lies within `dist` metres of (x, z). In that case drop the new hit, so the holes do not stack in one tile.

**Each tick and each frame:**

5. Once a tick: `sh4der_impact_step(&im, dt);` (seconds). Each impact ages, and one past its life is emptied.

6. Once a frame: `sh4der_impact_budget_t budget; sh4der_impact_budget_init(&budget, &im);`. This sets how many quads the frame may send, and holds room for the rocket debris, which is drawn on another list.

7. Fill a `sh4der_spark_view_t view` (from `sh4der_spark.h`) with the camera: `right`, `up`, `fwd` and `eye` (the camera's axes and position, world space), `near_z` (greater than 0) and `focal_px` (the camera's live focal length in pixels). Give the live focal length every frame. The impact walk sets the sheet's cells and inset itself.

8. Make the screen record: `sh4der_spark_screen_t screen = sh4der_spark_screen_make(cx, cy, focal_y_px);`, where `cx, cy` is the viewport's centre in pixels. The depth key is the plain 1 / z.

9. Inside the translucent list, after the world: `sh4der_impact_draw_tr(&im, &view, &screen, &budget);`. It draws the blended flat marks, the blended particles, then the added ones.

10. Inside the punch-through list: `sh4der_impact_draw_pt(&im, &view, &screen, &budget);`, with the same budget. It draws the rocket debris.

**Optional: camera shake.**

11. Start the shake from `sh4der_shake_init(&sp);` and set `sp.reach = 80.0f;` (the impact header's start value; the other fields are `sh4der_shake_init`'s). Each frame call `sh4der_impact_shake(&im, &sp, eye, &sk);`. Move your own camera by `sk.offset` (metres, in the camera's axes: x right, y up, z forward) and roll it by `sk.roll` (radians). A bullet gives no shake by default, because its strength is under the shake's cutoff.

## Variants

- **Bullet and rocket** are two kinds of layers. Each is a table of layers, in `sh4der_impact.h` (the bullet) and `sh4der_impact_rocket.h` (the rocket). Each layer sets how many particles it has, its sheet cell, its blend, its flags, its life, its size from birth to end, its colour from birth to end, its lift, its scatter, its speed, its spin, gravity, a landing, and its pixel rules. The tables are the tuning: change a row and keep its shape.
- **Flat and camera-facing layers.** A flat layer is a square lying on the ground at its `lift` (the marks and the ring). The others face the camera.
- **Your own quads.** If you send your own quads, test each triangle with `sh4der_tri_area_ok` (`sh4der_guard.h`) before you send it.

## Settings

Default values are in `include/sh4der_impact.h` (lines 102 to 113). The layer tables are data, not macros.

| Macro | Default | What it does |
|---|---|---|
| `SH4DER_IMPACT_BULLETS` | 48 | Bullet impacts kept, each with its hole. The oldest is replaced. |
| `SH4DER_IMPACT_ROCKETS` | 2 | Rocket impacts kept, each with its scorch. The oldest is replaced. |
| `SH4DER_IMPACT_PARTICLES` | 64 | Camera-facing quads a frame, both lists. |
| `SH4DER_IMPACT_MARKS` | 48 | Blended flat quads a frame: holes, their cores, scorches. |
| `SH4DER_IMPACT_GLOWS` | 3 | Added flat quads a frame: rings and embers. |
| `SH4DER_IMPACT_GRAVITY` | 9.8 | Metres a second squared, downward. |
| `SH4DER_IMPACT_MAX_PX` | 160 | Largest half size of a camera-facing quad, in pixels. |
| `SH4DER_IMPACT_SHAKE_ROCKET` | 1.0 | A rocket's shake strength (0 to 1). |
| `SH4DER_IMPACT_SHAKE_BULLET` | 0.02 | A bullet's shake strength. Under the default cutoff of 0.05, so no shake. |
| `SH4DER_IMPACT_SHEET` | 64 | The sheet's side in texels (2 x 2 cells of 32). |
| `SH4DER_IMPACT_QUADS_MAX` | 115 | Most quads a frame: the three budgets added. |

The shake's reach for impacts is 80 m (set on the shake's parameters, step 11), not the shake's own 40 m start value.

## Pitfalls

- **The focal length must be live.** A fixed focal length makes the pixel rules wrong as soon as the view changes, such as a windowed and a full-screen view.
- **The budget drops the oldest.** The draw sends only what the budget allows. A crowd of hits quietly loses its oldest dust and holes. That is by design.
- **Stacking on one spot is the expensive case.** Translucent quads stacked in one 32 x 32 pixel tile cost the most on the PVR. Spread the hits (a weapon's scatter helps), lower `SH4DER_IMPACT_BULLETS`, or use `sh4der_impact_near` to drop a hit beside a live one.
- **Order of the lists.** Blended marks and particles come before the added ones inside `_draw_tr`, so the dust lies over a mark and the added light over both. Do not put a blended quad over an added one in the same pixel by drawing them the other way round.
- **Marks can fight the ground.** A flat mark lies 2 to 4 cm above the ground, with a depth test of "equal or nearer". On a far, slanted view that gap can be under one depth step. Lift the marks to 0.05 m, or scale the depth key with `screen.z_scale` (the header's suggested value is 1.0005).
- **Flat ground only.** A hit under the ground is raised to y 0. There is no wall decal.
- **No mip-maps on the sheet.** A far particle is held at its least size instead.
- **Call it after init.** Do not draw before `sh4der_impact_init`, and call init again after the video memory moves.

## Related

- [Camera shake [shake]](shake.md): the shake's maths, used here for the rocket's kick.
- [Sparks [spark]](spark.md): the quad and the view that the impact draws with.
- [Light pools [pool]](pool.md)
- [Surfaces and materials](../start-here/genre-surfaces-and-materials.md), [What do you want?](../start-here/what-do-you-want.md)
