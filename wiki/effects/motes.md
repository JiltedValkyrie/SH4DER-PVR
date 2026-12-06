---
title: Drifting specks [motes] (a steady field of dust, embers and pollen)
tags: [effect, motes, particles]
updated: 2026-12-06
sources: [include/sh4der_motes.h, src/sh4der_motes.c, README.md "The motes effect"]
---
# Drifting specks [motes]: a steady field of dust, embers and pollen

**What you will learn:** how to fill the air round a source with small hard dots that drift, fade and come back, with no memory kept for each dot, and the calls that draw them.
**For:** a programmer adding embers, dust, pollen, ash or snow round a fire, a light or the player.

> **In plain words.** A steady field of tiny hard-edged dots, such as embers, dust, pollen or ash, that drift, fade and come back. The program works out each dot's place from the time and a number, so it stores nothing for each dot. The viewer sees small specks drifting round a source. Use it for embers round a fire, dust in a beam of light or pollen in the air.

## What it looks like

Small round dots, two to twelve pixels across, drifting round a point in the world, falling and speeding up under a downward pull. Each dot is born inside a box 4,000 units across and 500 to 600 units above its emitter, grows in (it opens from a point), drifts with its own speed and its own acceleration (70 units a second squared downward in the ember look), cools from the bright colour to the fade colour, and goes out. Dots further from the eye are smaller, and the brightest ones are kept when there are too many for the frame.

## How it works

An emitter owns `ceil(rate x life_hi)` slots (at most 256). Each slot has its own life, between `life_lo` and `life_hi`, and its own phase. At any time `t`, the slot is some number of generations into its life, and every random value for that generation (start place, velocity, acceleration, size) comes from an integer hash of the slot, the generation and a salt. So a dot starts somewhere new on each loop and the field never visibly repeats. Nothing is kept between frames.

## How to add it

1. **Set the look.** `sh4der_motes_params_t p; sh4der_motes_params_default(&p);` fills the embers look (see Settings). Change the fields for other looks. Then `sh4der_motes_params_valid(&p)` should return 1.
2. **Make the emitters.** Each is a world position and a seed. Give each its own seed, 1000 apart:

   ```c
   sh4der_motes_emitter_t em[2];
   em[0].anchor[0] = 0.0f; em[0].anchor[1] = 0.0f; em[0].anchor[2] = 0.0f; em[0].seed = 0u;
   em[1].anchor[0] = 5000.0f; em[1].anchor[1] = 0.0f; em[1].anchor[2] = 0.0f; em[1].seed = 1000u;
   ```

3. **Make the dot mask.** `uint16_t mask[16 * 16]; sh4der_motes_mask_make(mask);` fills a round dot in ARGB1555, row by row. Load it into video memory with KallistiOS's texture loader (`pvr_txr_load_ex` with the 16-bit flag), which twiddles it. Keep the pointer and the format flags.
4. **Compile the headers at load.**
   - `sh4der_motes_init_masked(texture, txr_format)` for the punch-through header over the mask. It returns 1 on success.
   - `sh4der_motes_init_flat()` for the untextured opaque header, used only for the smallest dots. It returns 1 on success. Skip it if you do not use it.
5. **Fill the view each frame.** Use the camera that draws your world:
   - a `sh4der_spark_view_t view;` with `right`, `up`, `fwd` (the camera's axes, unit vectors), `eye` (the camera position), `near_z` (greater than 0) and `focal_px` (pixels of screen x for x / z = 1). The other fields of the spark view are not used here.
   - `sh4der_spark_screen_t screen = sh4der_spark_screen_make(cx, cy, focal_y_px);` where `cx`, `cy` are the screen centre in pixels (half the width and height) and `focal_y_px` the vertical focal length in pixels.
6. **Collect.** `sh4der_motes_draw_t d[SH4DER_MOTES_DRAW_MAX]; unsigned n = sh4der_motes_collect(&p, em, 2, t, &view, &screen, d);` `t` is the time in seconds (0 or more). It returns how many sprites were kept, at most `max_draw`, and 0 for bad arguments.
7. **Draw.** Inside your own list:
   - Punch-through (the masked dots): open the list with KallistiOS's `pvr_list_begin(PVR_LIST_PT_POLY)`, then `sh4der_motes_draw_masked(d, n, 0, &view, &screen);` (the masked dots only), then close the list.
   - Opaque (the flat dots, if you compiled the flat header): inside `PVR_LIST_OP_POLY`, `sh4der_motes_draw_flat(d, n, &view, &screen);`.
   - Or pass `all` as 1 to `sh4der_motes_draw_masked` to send every dot, flat ones too, through the mask, and skip the flat draw.

The per-frame order is: collect once, then draw.

## Variants

- **Embers, dust, pollen, ash, snow:** the same calls with other params. The header gives only the embers values; set your own fields for the others.
- **Masked only:** `all` 0 on `sh4der_motes_draw_masked`, and no flat draw. Dots of `flat_px` or less are then not sent.
- **Flat for the smallest dots:** `sh4der_motes_init_flat` and `sh4der_motes_draw_flat`. No texture is used for them.
- **Several sources:** one emitter per source, each with its own seed.

## Settings

Set by `sh4der_motes_params_default` (the embers look). Distances are world units; sizes on screen are pixels.

| Field | Default | What it does |
|---|---|---|
| `rate` | 30 | Specks born a second per emitter |
| `life_lo`, `life_hi` | 4.5, 7.0 | Life of a speck, seconds, between these |
| `box_xy` | 4000 | Side of the start box in x and y, centred on the emitter |
| `box_z_lo`, `box_z_hi` | 500, 600 | Start height above the emitter, between these |
| `vel_lo`, `vel_hi` | {-50, -10, -10}, {-10, 10, -10} | Start velocity per axis, units a second |
| `acc_lo`, `acc_hi` | {-30, -10, -70}, {-10, 10, -70} | Acceleration per axis, units a second squared |
| `size_lo`, `size_hi` | 3, 20 | Sprite side, units |
| `alpha_in` | 0.19 | Share of the life over which the speck fades in |
| `clip` | 0.333 | How far the mask is open as the speck fades in |
| `col_hold`, `col_end` | 0.30, 0.60 | Share of the life: colour full until `col_hold`, fade colour at `col_end` |
| `cull_k` | 0.08 | A speck dimmer than this is not drawn |
| `lod_cut` | 3500 | An emitter further than this from the eye is not drawn |
| `min_px`, `max_px` | 2, 12 | Least and largest sprite side on screen, pixels |
| `big_px`, `big_k` | 9, 0.8 | A sprite wider than `big_px` is dimmed to `big_k` |
| `flat_px` | 3 | Sprites this wide or less may use the flat draw |
| `max_draw` | 96 | Most sprites a frame (at most 128) |
| `color_argb` | 0xFFEBBCB8 | Colour at full brightness |
| `fade_argb` | 0xFF461810 | Colour a dying speck fades to |

Header macros:

| Macro | Value | What it does |
|---|---|---|
| `SH4DER_MOTES_SLOTS_MAX` | 256 | Slots one emitter holds (`rate x life_hi`, rounded up); more is refused |
| `SH4DER_MOTES_DRAW_MAX` | 128 | Most sprites one collect call can hold |
| `SH4DER_MOTES_GEN_WRAP` | 4096 | Generations before the hash input repeats |
| `SH4DER_MOTES_GEN_PRIME` | 7919 | Prime that spreads a slot's generations across the hash input |
| `SH4DER_MOTES_MASK_SIDE` | 16 | Side of the round mask, texels |

With the embers look an emitter has 30 x 7.0 = 210 slots.

## Pitfalls

- **Keep `t` small.** The generations repeat after `SH4DER_MOTES_GEN_WRAP`, so a speck repeats after some hours. Wrap the clock in your own code.
- **Load the mask through the twiddling loader.** The mask is row by row. Copying its bytes straight into video memory draws scrambled dots.
- **Initialise before drawing.** `sh4der_motes_draw_masked` returns 0 until `sh4der_motes_init_masked` has succeeded. The same goes for the flat draw and its init.
- **A masked-only draw loses the flat dots.** With `all` 0 and no flat draw, dots of `flat_px` or less are not sent.
- **The camera must be the world's camera.** If the view's axes or eye differ from the ones that draw the world, the specks drift off their places.
- **The cap drops the dimmest.** Only the brightest `max_draw` are kept. A dense field loses dim specks without an error. Read `n` to see what was kept.
- **Depth write is on.** In the punch-through list a speck hides what is behind it, and what is behind it hides the speck.
- **Bad params give 0.** `sh4der_motes_collect` returns 0 when `sh4der_motes_params_valid` fails. Check the params after any change.

## Related

- [Sparks and tracers [spark]](spark.md): a pool of short bright sprites, for sparks rather than a steady drift.
- [Emitter on the effect base [emit]](emit.md): a general emitter that can use this look.
- [Rising lights [rise]](rise.md): lanterns and fireflies that rise instead of drifting.
- [Mist bank [mist]](mist.md): the fog that the specks float in.
- [Names](names.md): every effect's name and which genre it sits in.
