---
title: Screen overlays [lens]
tags: [effect, lens, post]
updated: 2026-12-06
sources: [include/sh4der_lens.h, src/sh4der_lens.c, README.md "The lens effect", README.md "Lens tuning"]
---
# Screen overlays [lens]

**What you will learn:** how to lay a dark edge, moving film grain, damage wedges and a white flash over the picture, using the first forms the library gives you and the variations for when those are not enough.

**For:** a programmer adding a vignette, film grain, hit-direction markers or a full-screen flash to a Dreamcast program built on SH4DER-PVR.

> **In plain words.** These are the overlays a camera lens and film add: a dark edge round the screen, a moving grain, a red wedge at the edge that shows which way a hit came from, and a white flash. None of them read the picture, so they need no [frame read](frame.md). Use them for a dark corner in a horror scene, grain in a cutscene, damage markers in a shooter, or a flash from lightning. They are drawn over the picture and under the HUD (the on-screen numbers and icons).

## What it looks like

- **Vignette:** the edges of the screen grow darker in a smooth curve toward the corners. The centre can sit off the middle of the screen, and the falloff can be smooth, straight or steep.
- **Grain:** a fine noise that moves each frame, darkening and brightening the picture by a few per cent. The average brightness stays the same.
- **Damage wedges:** a red soft band on the screen edge, where a hit came from. Up to four at once. Each fades in fast, holds, and fades out.
- **Flash:** a whole-screen colour that rises fast and decays, either added to the picture (light) or blended over it.

## How to add it

The lens draws in the translucent list, after the world and before the HUD. The first forms draw the whole screen at the default tuning, so you only need the calls below.

**At load, after `pvr_init`:**

1. Call `sh4der_lens_init();`. It makes the 64 x 64 grain tile in video memory and compiles the headers. It returns 1 once the headers are ready. Then ask `sh4der_lens_ready()`: it returns 1 when the grain tile is there. If you want no grain, call `sh4der_lens_init_headers();` instead, which needs no video memory.

2. Call `sh4der_lens_vignette_setup(w, h);` with the screen size in pixels. Call it again whenever the screen size changes. It returns 1 when the vignette's rim table is ready.

**Each frame, in the translucent list after the world:**

3. Call `sh4der_lens_vignette_draw();` (no arguments). It draws nothing until step 2 has returned 1.

4. Call `sh4der_lens_grain(frame, w, h);`, where `frame` is a counter that goes up every frame. The grain moves with the counter, so it changes each frame. It draws nothing when there was no video memory for the tile.

5. **Damage wedges.** Keep an array `sh4der_lens_hit_t hits[SH4DER_LENS_HIT_MAX];` (zero it at start). When something hits the player, call `sh4der_lens_hit_add(hits, SH4DER_LENS_HIT_MAX, right, fwd);`, with the attacker's direction in camera space: `right` is its component to the camera's right, `fwd` its component ahead. A direction close to a live wedge refreshes that wedge. Then each frame call `sh4der_lens_hit_tick(hits, SH4DER_LENS_HIT_MAX, dt);` and `sh4der_lens_hits_draw(hits, SH4DER_LENS_HIT_MAX, w, h);`.

6. **Flash.** Keep a `sh4der_lens_flash_t fl;` (zero it at start). When a flash happens call `sh4der_lens_flash_hit(&fl, SH4DER_LENS_FLASH_PEAK);`. Each frame call `sh4der_lens_flash_step(&fl, dt);` and `sh4der_lens_flash_draw(&fl, rgb, additive, w, h);`, where `rgb` is the colour (`SH4DER_LENS_FLASH_R`, `_G`, `_B`) and `additive` is 1 to add the flash, 0 to blend it over.

**At a PVR start** (every `pvr_init` clears video memory): call `sh4der_lens_forget();`, then `sh4der_lens_init();` and `sh4der_lens_vignette_setup(w, h);` again.

The overlays use these depth keys, under the HUD at 1000: vignette 430, grain 432, damage wedges 950, flash 960.

## Variants

When the first forms do not fit, the library has variations. Every variation draws in the translucent list and sends nothing (it returns 0) until its own header is compiled.

**A grain of your own** (`sh4der_lens_grain_t`). Make it one of four ways:

- `sh4der_lens_grain_make(&g, tile, px, seed, kind);` makes a tile and uploads it. `tile` is a power of two from 16 to 128 (check with `sh4der_lens_grain_tile_ok(tile)`), `px` is the screen pixels a texel covers (1 or 2), and `kind` is `SH4DER_LENS_GRAIN_MONO`, `_CHROMA` (a colour grain) or `_SOFT` (a gentler one). It returns 1, or 0 when there is no video memory.
- `sh4der_lens_grain_load(&g, texels, tile, px);` uploads your own ARGB4444 texels (rows from the top). The library works out the tile's average brightness, so the average is kept for a tile that is not half grey.
- `sh4der_lens_grain_use(&g, tex, tile, px, mean);` uses a texture already in video memory. The library does not free it.

Then choose how it moves: `sh4der_lens_grain_move(&g, SH4DER_LENS_MOVE_HOLD, SH4DER_LENS_GRAIN_HOLD);`. `JUMP` gives a new offset every frame, `HOLD` keeps one for a few frames, `DRIFT` slides the grain down, and `STILL` does not move it (dirt on the glass).

Draw it over a rectangle: `sh4der_lens_grain_draw(&g, frame, x0, y0, x1, y1, z, amp, neutral);`. `amp` is the strength (0 to `SH4DER_LENS_GRAIN_AMP_MAX`). With `neutral` at 1 a second layer keeps the average brightness; at 0 only one layer is drawn and the picture is a little darker. Free it with `sh4der_lens_grain_free(&g);`, or mark it not ready after a PVR start with `sh4der_lens_grain_forget(&g);`.

**A vignette of your own** (`sh4der_lens_vig_t`). Start from `sh4der_lens_vig_default(&v, w, h);`, then change the fields you need (`strength`, `inner`, `outer`, `tint[3]`, `spokes`, `rings`), and set the shape: `sh4der_lens_vig_round(&v, round);` (0 follows the screen's own shape, 1 is a circle), `sh4der_lens_vig_centre(&v, cx, cy);` (the centre as shares of the screen, 0.5 is the middle) and `v.curve` (`SH4DER_LENS_CURVE_SMOOTH`, `_LINEAR` or `_SQUARE`). Then call `sh4der_lens_vignette_shape(&v);` to use it, and `sh4der_lens_vignette_draw_at(ox, oy, z);` to draw it moved by `ox, oy` pixels at depth `z`. Use `(0, 0, SH4DER_LENS_Z_VIG)` for the same place as `sh4der_lens_vignette_draw`.

**A vignette mesh built once.** When the vignette does not change, build its vertices once and reuse them. `sh4der_lens_vig_mesh(&v, verts, cap);` fills an array of `sh4der_lens_vtx_t` and returns the count, which is `(rings + 1) x 2 x (spokes + 1)`, or 0 when `cap` is too small. Each frame, draw it with `sh4der_lens_vignette_mesh_draw(verts, count, per, ox, oy, z);`, where `per` is `2 x (spokes + 1)`.

## Settings

Default values come from `include/sh4der_lens.h` (lines 101 to 146, with the depth keys on lines 138 to 141). The macros are plain `#define`s with no guard, so do not redefine them. To give one overlay its own values, use the variations above: a caller's grain, or a caller's `sh4der_lens_vig_t`.

| Macro | Default | What it does |
|---|---|---|
| `SH4DER_LENS_VIG_STRENGTH` | 0.45 | Darkness at the edge (0 to 1). The multiplier falls to 1 minus this. |
| `SH4DER_LENS_VIG_INNER` | 0.60 | Radius where the darkening starts. |
| `SH4DER_LENS_VIG_OUTER` | 1.10 | Radius where it reaches full strength. Must be larger than `INNER`. |
| `SH4DER_LENS_VIG_ROUND` | 0.0 | 0 follows the screen's shape, 1 is a circle. |
| `SH4DER_LENS_VIG_SPOKES` | 32 | Spokes round the screen (3 to `SH4DER_LENS_SPOKES_MAX`, 32). |
| `SH4DER_LENS_VIG_RINGS` | 8 | Rings across the falloff (1 to `SH4DER_LENS_RINGS_MAX`, 16). |
| `SH4DER_LENS_TINT_R`, `_G`, `_B` | 1.0 each | Vignette colour multiplier at full (1 is neutral). |
| `SH4DER_LENS_GRAIN_TILE` | 64 | Grain tile, texels a side. Power of two. |
| `SH4DER_LENS_GRAIN_AMP` | 0.06 | Grain swing: about plus or minus 3 %. |
| `SH4DER_LENS_GRAIN_PX` | 1 | Screen pixels a grain texel covers (1 fine, 2 coarse). |
| `SH4DER_LENS_GRAIN_SEED` | 0x9a1d | Seed of the default tile. |
| `SH4DER_LENS_GRAIN_TILE_MIN` | 16 | Least texels a side of a grain of your own. |
| `SH4DER_LENS_GRAIN_TILE_MAX` | 128 | Most texels a side of a grain of your own. |
| `SH4DER_LENS_GRAIN_AMP_MAX` | 0.5 | Most amplitude a grain may have. |
| `SH4DER_LENS_GRAIN_HOLD` | 2 | Frames a `HOLD` grain keeps one offset. |
| `SH4DER_LENS_GRAIN_DRIFT` | 1 | Texels a frame a `DRIFT` grain slides. |
| `SH4DER_LENS_HIT_MAX` | 4 | Damage wedges at once. |
| `SH4DER_LENS_HIT_ATTACK_S` | 0.05 | Seconds to full alpha. |
| `SH4DER_LENS_HIT_HOLD_S` | 1.0 | Seconds at full alpha before it fades. |
| `SH4DER_LENS_HIT_LIFE_S` | 1.5 | Age at which a wedge is gone. |
| `SH4DER_LENS_HIT_MERGE_COS` | 0.9397 | Cosine of 20 degrees: a hit this close to a live wedge refreshes it. |
| `SH4DER_LENS_HIT_ALPHA` | 0.8 | Alpha on the edge at full. |
| `SH4DER_LENS_HIT_WIDTH` | 40.0 | Half width of the wedge on the edge, pixels. |
| `SH4DER_LENS_HIT_DEPTH` | 96.0 | How far the wedge reaches inward, pixels. |
| `SH4DER_LENS_HIT_TAPER` | 0.45 | Inner edge's half width as a share of `WIDTH`. |
| `SH4DER_LENS_HIT_R`, `_G`, `_B` | 1.0, 0.10, 0.05 | Wedge colour. |
| `SH4DER_LENS_FLASH_PEAK` | 0.35 | Highest level a hit reaches (0 to 1). |
| `SH4DER_LENS_FLASH_ATTACK_S` | 0.03 | Time constant with which the level follows the target. |
| `SH4DER_LENS_FLASH_DECAY_S` | 0.25 | Time constant with which the target falls. |
| `SH4DER_LENS_FLASH_R`, `_G`, `_B` | 0.60, 0.80, 1.00 | Flash colour (blue-white). |
| `SH4DER_LENS_Z_VIG`, `_Z_GRAIN`, `_Z_HIT`, `_Z_FLASH` | 430, 432, 950, 960 | Depth keys of the overlays, under the HUD at 1000. |

The vignette mesh is at most 32 spokes and 16 rings (`SH4DER_LENS_SPOKES_MAX`, `SH4DER_LENS_RINGS_MAX`).

## Pitfalls

- **Ask `sh4der_lens_ready()`, not `sh4der_lens_init()`.** `sh4der_lens_init` returns 1 even when there was no video memory for the grain tile. The lens then draws without grain. `sh4der_lens_ready()` says whether the tile is there, and nothing retries until the next PVR start.
- **A PVR start clears video memory.** Call `sh4der_lens_forget();` at each PVR start, then the init and the setup again.
- **Rebuild the vignette when the screen size changes.** Call `sh4der_lens_vignette_setup(w, h);` again.
- **A draw before its setup sends nothing.** Each draw checks that its header is compiled. If an overlay is missing, check that `sh4der_lens_init` (or `sh4der_lens_init_headers`, or a grain's own make) has run.
- **Do not fill a `sh4der_lens_vig_t` by hand.** Start from `sh4der_lens_vig_default`, or the centre and the curve are not set.
- **Neutral off darkens the picture.** With `neutral` at 0 the picture is darker by the amplitude times (1 minus the tile's average). That is the price of the saved layer.
- **Keep the grain amplitude under 0.5.** Past that the boost cannot give the average brightness back.
- **A grain from `sh4der_lens_grain_use` is yours.** `sh4der_lens_grain_free` leaves its texture alone, so you free it.
- **Use the library's constructors.** Build a grain with `make`, `load` or `use`, and read its fields only.
- **Keep the HUD over the overlays.** The overlays use depth keys 430 to 960, under the HUD's 1000. Keep the HUD at that key or above.

## Related

- [Frame read](frame.md): the screen filters that do read the picture.
- [Screen filters](visor.md): night, amber and thermal looks, with grain and scanlines on top of the grade.
- [Fake focus blur](focus.md)
