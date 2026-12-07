---
title: Drifting specks [motes] (a steady field of dust, embers and pollen)
tags: [effect, motes, particles]
updated: 2026-12-06
sources: [include/sh4der_motes.h, src/sh4der_motes.c, README.md "The motes effect"]
---
# Drifting specks [motes]: a steady field of dust, embers and pollen

![drifting snow specks](../images/motes.png)

**What you will learn:** how to fill the air round a source with small hard-edged dots that drift, fade and come back. The program keeps no memory for each dot. You will also learn the calls that draw the dots.
**For:** a programmer adding embers, dust, pollen, ash or snow round a fire, a light or the player.

> **In plain words.** The effect draws a steady cloud of tiny, hard-edged dots, such as embers, dust, pollen or ash. They drift, fade and come back. The program works out where each dot is from the time and a number that belongs to that dot. It keeps nothing for each dot, so a field of many dots costs very little memory. Use it for embers round a fire, dust in a beam of light, or pollen in the air.

## What it looks like

Small round dots, two to twelve pixels across, drifting round a point in the world. They fall and speed up under a downward pull. Each dot is born inside a box 4,000 units across and 500 to 600 units above its emitter (the point the dots come from). The dot grows in: it opens out from a point. It drifts at its own speed, and with its own acceleration (70 units a second squared downward in the ember look). Its colour cools from bright to the fade colour, and then it goes out. Dots further from the eye are drawn smaller. When there are too many dots for one frame, the ones kept are those with the highest score, which is brightness times screen area. So a small bright dot can be dropped while a larger, dimmer one is kept.

## How it works

A slot is one place in the field that dots pass through one after another. Each emitter owns `ceil(rate x life_hi)` slots (at most 256), where `ceil` rounds the number up. Each slot has its own life, between `life_lo` and `life_hi` seconds, and its own phase (where it starts in its cycle). At any time `t`, a slot is some number of generations into its life. A generation is one dot's life in that slot. Every random-looking value for that generation (the start place, the speed, the acceleration and the size) comes from an integer hash of the slot, the generation and a fixed number (a salt). So each time a slot starts again, its dot begins somewhere new, and the field never visibly repeats. Nothing is kept between frames.

## How to add it

1. **Set the look.** `sh4der_motes_params_t p; sh4der_motes_params_default(&p);` fills in the embers look (see Settings). Change the fields to get other looks. Then `sh4der_motes_params_valid(&p)` should return 1.
2. **Make the emitters.** Each emitter is a world position and a seed. Give each one its own seed, 1000 apart:

   ```c
   sh4der_motes_emitter_t em[2];
   em[0].anchor[0] = 0.0f; em[0].anchor[1] = 0.0f; em[0].anchor[2] = 0.0f; em[0].seed = 0u;
   em[1].anchor[0] = 5000.0f; em[1].anchor[1] = 0.0f; em[1].anchor[2] = 0.0f; em[1].seed = 1000u;
   ```

3. **Make the dot mask.** `uint16_t mask[16 * 16]; sh4der_motes_mask_make(mask);` fills a round dot in ARGB1555 (a 16-bit colour: one bit for transparency, then five bits each for red, green and blue), row by row. Load it into video memory with KallistiOS's texture loader (`pvr_txr_load_ex` with the 16-bit flag). That loader rearranges the pixels into the order the graphics chip reads them. Keep the pointer and the format flags.
4. **Compile the headers at load.** A header is the setup the graphics chip needs before it can draw a kind of shape.
   - `sh4der_motes_init_masked(texture, txr_format)` sets up the punch-through header over the mask. A punch-through shape has hard edges: each pixel is either fully drawn or left out, with no blending. It returns 1 on success.
   - `sh4der_motes_init_flat()` sets up the plain, untextured, opaque header. It is used only for the smallest dots. It returns 1 on success. Skip it if you do not use it.
5. **Set up the view each frame.** Use the camera that draws your world.
   - A `sh4der_spark_view_t view;`, with `right`, `up` and `fwd` (the camera's three axes, as unit vectors), `eye` (the camera's position), `near_z` (greater than 0; the nearest distance drawn) and `focal_px` (pixels of screen x for x / z = 1). The other fields of the spark view are not used here.
   - `sh4der_spark_screen_t screen = sh4der_spark_screen_make(cx, cy, focal_y_px);`, where `cx` and `cy` are the screen's centre in pixels (half the width and half the height), and `focal_y_px` is the vertical focal length in pixels.
6. **Collect the dots.** `sh4der_motes_draw_t d[SH4DER_MOTES_DRAW_MAX]; unsigned n = sh4der_motes_collect(&p, em, 2, t, &view, &screen, d);`. Here `t` is the time in seconds (0 or more). The call returns how many dots it kept, at most `max_draw`. It returns 0 for bad arguments.
7. **Draw.** Draw inside your own lists:
   - Punch-through (the masked dots): open the punch-through list with KallistiOS's `pvr_list_begin(PVR_LIST_PT_POLY)`. Then call `sh4der_motes_draw_masked(d, n, 0, &view, &screen);` (the masked dots only), and close the list.
   - Opaque (the flat dots, if you compiled the flat header): inside `PVR_LIST_OP_POLY`, call `sh4der_motes_draw_flat(d, n, &view, &screen);`.
   - Or pass `all` as 1 to `sh4der_motes_draw_masked` to send every dot, the flat ones too, through the mask. Then skip the flat draw.

Each frame, collect once and then draw.

## Variants

- **Embers, dust, pollen, ash, snow:** the same calls, with other values. The header gives only the embers values. Set your own fields for the others.
- **Masked only:** set `all` to 0 on `sh4der_motes_draw_masked`, and make no flat draw. Dots of `flat_px` or less are then not sent.
- **Flat for the smallest dots:** use `sh4der_motes_init_flat` and `sh4der_motes_draw_flat`. No texture is used for them.
- **Several sources:** one emitter per source, each with its own seed.

## Settings

These are set by `sh4der_motes_params_default` (the embers look). Distances are in world units. Sizes on screen are in pixels.

| Field | Default | What it does |
|---|---|---|
| `rate` | 30 | Dots born each second, per emitter |
| `life_lo`, `life_hi` | 4.5, 7.0 | How long a dot lives, in seconds, somewhere between these two |
| `box_xy` | 4000 | Side of the start box in x and y, centred on the emitter |
| `box_z_lo`, `box_z_hi` | 500, 600 | Start height above the emitter, somewhere between these two |
| `vel_lo`, `vel_hi` | {-50, -10, -10}, {-10, 10, -10} | Start velocity on each axis, units a second |
| `acc_lo`, `acc_hi` | {-30, -10, -70}, {-10, 10, -70} | Acceleration on each axis, units a second squared |
| `size_lo`, `size_hi` | 3, 20 | Side of the dot, units |
| `alpha_in` | 0.19 | Share of the life over which the dot fades in |
| `clip` | 0.333 | How far the mask is open as the dot fades in |
| `col_hold`, `col_end` | 0.30, 0.60 | Share of the life. The colour stays full until `col_hold`, and reaches the fade colour at `col_end` |
| `cull_k` | 0.08 | A dot dimmer than this is not drawn |
| `lod_cut` | 3500 | An emitter further than this from the eye is not drawn |
| `min_px`, `max_px` | 2, 12 | Smallest and largest side of a dot on screen, in pixels |
| `big_px`, `big_k` | 9, 0.8 | A dot wider than `big_px` is dimmed to `big_k` |
| `flat_px` | 3 | Dots this wide or less may use the flat draw |
| `max_draw` | 96 | Most dots in a frame (at most 128) |
| `color_argb` | 0xFFEBBCB8 | Colour at full brightness (a 32-bit colour: alpha, then red, green and blue) |
| `fade_argb` | 0xFF461810 | Colour a dying dot fades to |

Header macros:

| Macro | Value | What it does |
|---|---|---|
| `SH4DER_MOTES_SLOTS_MAX` | 256 | Slots one emitter holds (`rate x life_hi`, rounded up). More is refused |
| `SH4DER_MOTES_DRAW_MAX` | 128 | Most dots one collect call can hold |
| `SH4DER_MOTES_GEN_WRAP` | 4096 | Generations before the hash input repeats |
| `SH4DER_MOTES_GEN_PRIME` | 7919 | A prime number that spreads a slot's generations across the hash input |
| `SH4DER_MOTES_MASK_SIDE` | 16 | Side of the round mask, in texels |

With the embers look, an emitter has 30 x 7.0 = 210 slots.

## Pitfalls

- **Keep `t` small.** The generations repeat after `SH4DER_MOTES_GEN_WRAP` of them, so a dot starts to repeat after some hours. Wrap the clock in your own code.
- **Load the mask through the twiddling loader.** The mask is stored row by row. If you copy its bytes straight into video memory, the dots come out scrambled.
- **Set up the headers before drawing.** `sh4der_motes_draw_masked` returns 0 until `sh4der_motes_init_masked` has succeeded. The same goes for the flat draw and its init.
- **A masked-only draw loses the flat dots.** With `all` set to 0 and no flat draw, dots of `flat_px` or less are not sent.
- **The camera must be the world's camera.** If the view's axes or eye differ from the ones that draw the world, the specks drift off their places.
- **The cap keeps the highest scores, not the brightest dots.** Only `max_draw` dots are kept. A score is brightness times screen area, so a small bright dot can be dropped while a larger, dimmer one is kept. A dense field loses dots without any error. Read `n` to see how many were kept.
- **Depth writing is on.** In the punch-through list, a dot hides what is behind it, and what is behind it hides the dot.
- **Bad params give 0.** `sh4der_motes_collect` returns 0 when `sh4der_motes_params_valid` fails. Check the params after any change.

## Related

- [Sparks and tracers [spark]](spark.md): a pool of short bright sprites, for sparks rather than a steady drift.
- [Emitter on the effect base [emit]](emit.md): a general emitter that can use this look.
- [Rising lights [rise]](rise.md): lanterns and fireflies that rise instead of drifting.
- [Mist bank [mist]](mist.md): the fog that the specks float in.
- [Names](names.md): every effect's name and which genre it sits in.
