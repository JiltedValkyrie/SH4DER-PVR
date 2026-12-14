---
title: "Bullet and Rocket Impacts"
tags: [effect, impact, particles, explosion, routine]
updated: 2026-12-06
sources: [include/sh4der_impact.h, include/sh4der_impact_rocket.h, src/sh4der_impact.c, test/impact_test.c, include/sh4der_shake.h, include/sh4der_spark.h, wiki/reference.md "The impact effect"]
---
# Bullet and Rocket Impacts

**What you will learn:** how to make a bullet hit and a rocket hit draw their dust, sparks, holes, fireballs, smoke, ground rings, debris and scorch marks on flat ground. You will learn how to call the library, what each setting does, and what to watch for.

**For:** a programmer adding shooting or explosions on flat ground to a Dreamcast program built on SH4DER-PVR.

> **In plain words.** When a bullet lands, it kicks up a puff of dust, throws a few sparks, and leaves a small hole that stays for a while. When a rocket lands, it flashes, burns in a fireball, smokes, and sends a bright ring racing along the ground. It also throws glowing chunks of debris that cool as they fall, and it leaves a scorch mark with a glowing spot on it. You tell the library where and when something hit. The library remembers only the list of hits. Every puff and spark is worked out from the age of its hit, so firing fast needs very little memory. A rocket can also shake the camera: see [shake](shake.md).

## Words used on this page

- **Quad:** a flat shape with four corners. Most of the puffs, sparks and holes are quads.
- **Camera-facing quad:** a quad that always turns to face the camera.
- **Flat layer:** a quad that lies on the ground, such as a mark or a ring.
- **Layer:** one kind of particle in an impact, such as one set of dust puffs or one set of sparks. Each impact is made of several layers.
- **Budget:** the most quads that each frame may send to the PVR (the Dreamcast's graphics chip). The budget is shared out between the kinds of drawing.
- **Translucent list:** the group of see-through shapes the PVR draws after the solid ones.
- **Punch-through list:** the group where each pixel is either kept whole or cut out, depending on its alpha (its see-through value).
- **Blended:** mixed with what is already behind it on the screen.
- **Added:** brightened on top of what is already behind it, the way light adds up.
- **Depth key:** the number that tells the PVR which of two shapes is in front. Here it is simply 1 / z, where z is how far the point is in front of the camera. A larger key is nearer.

## What it looks like

- **A bullet:** two dust puffs that spread and fade, and four sparks that fall, arc and end on the ground. Then a hole: a pale, chipped rim with a dark core. The core shows only when the hole's half size on screen is at least 1 pixel (2 pixels across), so a far hole is just the rim.
- **A rocket:** a bright flash, three fireball puffs, four smoke puffs, and a ring on the ground that grows out to a 13 m half size. Twelve pieces of debris tumble and cool as they fall. A scorch stays for 10 seconds, with a small glow lying on it.
- **Far particles** are never drawn smaller than a least size on screen, so they do not vanish into the distance. **Near camera-facing quads** are capped at 160 pixels of half size, so a flash right at the lens does not fill the screen.

## How to add it

The library keeps the list of hits, works out each particle, shares out the budget, and draws. You make eight calls that every program needs:

| Call | When you make it |
|---|---|
| `sh4der_impact_init` | Once, after the PVR starts. |
| `sh4der_impact_reset` | Once, at load. |
| `sh4der_impact_spawn` | Each time something lands. |
| `sh4der_impact_step` | Once per tick. |
| `sh4der_impact_budget_init` | Once per frame. |
| `sh4der_spark_screen_make` | Once per frame. |
| `sh4der_impact_draw_tr` | Once per frame, in the translucent list. |
| `sh4der_impact_draw_pt` | Once per frame, in the punch-through list. |

Steps 4 and 11 are optional.

**Once, at load:**

1. After `pvr_init`, take 8 KB of video memory for the sheet (the shape picture that every puff and spark uses), and pass it to `sh4der_impact_init(vram);`. Use `pvr_mem_malloc(8192)` for `vram`. The call returns 1, or 0 when `vram` is NULL, and then the draws do nothing. Call it again after any PVR start that clears video memory.

2. Declare `sh4der_impact_t im;` and call `sh4der_impact_reset(&im);` once.

**When something lands:**

3. Call `sh4der_impact_spawn(&im, SH4DER_IMPACT_BULLET, x, y, z);`, or use `SH4DER_IMPACT_ROCKET` for a rocket. The point is in metres, with the ground at y 0. A y under 0 is raised to 0. The call returns 1. It returns 0 for a bad kind or for a point that is not a number, and those refusals are counted in `im.refused`.

4. (Optional.) A weapon that fires a stream of hits at one spot should call `sh4der_impact_near(&im, kind, x, z, dist);` before it spawns. It returns 1 when a live impact of that kind lies within `dist` metres of (x, z). In that case, drop the new hit, so the holes do not pile up on one patch of ground.

**Each tick and each frame:** a tick is one step of your game's own clock, and `dt` is the length of that step in seconds.

5. Once per tick, call `sh4der_impact_step(&im, dt);` (seconds). Each impact ages, and any impact past its life is cleared.

6. Once per frame, declare `sh4der_impact_budget_t budget;` and call `sh4der_impact_budget_init(&budget, &im);`. This sets how many quads this frame may send. It also keeps room for the rocket debris, which is drawn on a different list.

7. Fill a `sh4der_spark_view_t view` (from `sh4der_spark.h`) with the camera. Set `right`, `up`, `fwd` and `eye` to the camera's axes and position in world space. Set `near_z` (it must be greater than 0) and `focal_px` (the camera's focal length in pixels, which is the number that sets how big things look). Give the live focal length every frame. The impact code sets the sheet's cells and the inset for you. The inset is a thin margin at each cell's edge, which the picture read stays clear of so that neighbouring pictures do not bleed in.

8. Make the screen settings with `sh4der_spark_screen_t screen = sh4der_spark_screen_make(cx, cy, focal_y_px);`, where `cx, cy` is the centre of the viewport in pixels. The depth key is simply 1 / z.

9. Inside the translucent list, after the world, call `sh4der_impact_draw_tr(&im, &view, &screen, &budget);`. It draws the blended flat marks, then the blended particles, then the added ones.

10. Inside the punch-through list, call `sh4der_impact_draw_pt(&im, &view, &screen, &budget);` with the same budget. It draws the rocket debris.

**Optional: camera shake.**

11. Start the shake with `sh4der_shake_init(&sp);`, then set `sp.reach = 80.0f;`. This makes the shake reach 80 m, the value the impact header uses. The other fields keep the values that `sh4der_shake_init` gives them. Each frame, call `sh4der_impact_shake(&im, &sp, eye, &sk);`. Move your own camera by `sk.offset` (metres, in the camera's own axes: x right, y up, z forward), and roll it by `sk.roll` (radians). A bullet gives no shake by default, because its strength is under the shake's cutoff.

## Variants

- **Bullet and rocket are two kinds of layers.** Each kind is a table of layers. The bullet's table is in `sh4der_impact.h`, and the rocket's is in `sh4der_impact_rocket.h`. For each layer, the table sets:
  - how many particles it has, and which cell of the sheet it uses;
  - its blend, its flags and its life;
  - its size and its colour, from birth to end;
  - its lift (how high above the impact it starts), and its sideways scatter (how far it may start off to the side);
  - its speed, its spin, and gravity;
  - what it does when it reaches the ground;
  - its pixel rules. A least size on screen keeps a far particle from shrinking to nothing. A show size is the on-screen size under which the particle is not drawn at all.

  The tables are the tuning. Change a row, and keep its shape.
- **Flat and camera-facing layers.** A flat layer is a square lying on the ground at its `lift` (the marks and the ring). The other layers face the camera.
- **Your own quads.** If you send your own quads, test each triangle with `sh4der_tri_area_ok` (in `sh4der_guard.h`) before you send it.

## Settings

The default values are in `include/sh4der_impact.h` (lines 102 to 113). The layer tables are data, not macros.

| Macro | Default | What it does |
|---|---|---|
| `SH4DER_IMPACT_BULLETS` | 48 | Bullet impacts kept, each with its hole. The oldest one is replaced. |
| `SH4DER_IMPACT_ROCKETS` | 2 | Rocket impacts kept, each with its scorch. The oldest one is replaced. |
| `SH4DER_IMPACT_PARTICLES` | 64 | Camera-facing quads per frame, both lists together. |
| `SH4DER_IMPACT_MARKS` | 48 | Blended flat quads per frame: holes, their cores and scorches. |
| `SH4DER_IMPACT_GLOWS` | 3 | Added flat quads per frame: rings and embers. |
| `SH4DER_IMPACT_GRAVITY` | 9.8 | Metres per second squared, pulling downward. |
| `SH4DER_IMPACT_MAX_PX` | 160 | Largest half size of a camera-facing quad, in pixels. |
| `SH4DER_IMPACT_SHAKE_ROCKET` | 1.0 | A rocket's shake strength (0 to 1). |
| `SH4DER_IMPACT_SHAKE_BULLET` | 0.02 | A bullet's shake strength. It is under the default cutoff of 0.05, so a bullet gives no shake. |
| `SH4DER_IMPACT_SHEET` | 64 | The sheet's side in texels (a 2 x 2 grid of 32-texel cells). |
| `SH4DER_IMPACT_QUADS_MAX` | 115 | Most quads per frame: the three budgets added together. |

## Pitfalls

- **Load the sheet before the transfer queue starts.** The sheet goes into video memory by PVR DMA, and the transfer queue (`sh4der_dmaq`) holds that channel from `sh4der_dmaq_init` on, so the copy is refused. Call `sh4der_impact_init` before `sh4der_dmaq_init`, between scenes.
- **Keep the focal length live.** A fixed focal length makes the pixel rules (the least and show sizes on screen, described under Variants) wrong as soon as the view changes, such as when the game switches between a window and full screen.
- **The budget drops the oldest quads.** The draw sends only what the budget allows, so a crowd of hits quietly loses its oldest dust and holes. This is by design.
- **Hits on one spot are the expensive case.** Translucent quads piled up in one 32 x 32 pixel block of the screen cost the PVR the most. Spread the hits out (a weapon's own scatter, the spread of its shots, helps), lower `SH4DER_IMPACT_BULLETS`, or use `sh4der_impact_near` to drop a hit next to a live one.
- **Keep the order of the lists.** Inside `sh4der_impact_draw_tr`, the blended marks and particles are drawn before the added ones. So the dust lies over a mark, and the added light lies over both. Do not draw a blended quad over an added one in the same pixel by reversing this order.
- **Marks can fight the ground.** A flat mark sits 2 to 4 cm above the ground, and it is drawn with a depth test of "equal or nearer". On a far, slanted view that gap can be smaller than one depth step (the closest two depths the depth buffer can tell apart). Then the mark and the ground fight over the same pixels. Lift the marks to 0.05 m, or scale the depth key with `screen.z_scale` (the header suggests 1.0005).
- **Flat ground only.** A hit under the ground is raised to y 0. There are no decals on walls.
- **No mip-maps on the sheet.** Mip-maps are smaller copies of a picture for far things. The sheet has none, so a far particle is held at its least size instead.
- **Call it after init.** Do not draw before `sh4der_impact_init`, and call init again after the video memory moves.

## Related

- [Camera Shake](shake.md): the shake's maths, used here for the rocket's kick.
- [Sparks [spark]](spark.md): the quad and the view that the impact draws with.
- [Light Pools and Blob Shadows](pool.md)
- [Surfaces and materials](../start-here/genre-surfaces-and-materials.md), [What do you want?](../start-here/what-do-you-want.md)
