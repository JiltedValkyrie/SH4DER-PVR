---
title: "Vignette, Film Grain and Flash"
tags: [effect, lens, post]
updated: 2026-12-06
sources: [include/sh4der_lens.h, src/sh4der_lens.c, wiki/reference.md "The lens effect", wiki/reference.md "Lens tuning"]
---
# Vignette, Film Grain and Flash

**What you will learn:** how to lay a dark edge, moving film grain, damage wedges and a white flash over the picture. You will use the library's simple calls, which draw the vignette, the grain and the flash over the whole screen with their default settings, and the damage wedges along the screen's edges. You will also learn the variations, for when the simple calls do not fit.

**For:** a programmer adding a vignette, film grain, hit-direction markers or a full-screen flash to a Dreamcast program built on SH4DER-PVR.

> **In plain words.** These are the overlays that a camera lens and film add. There is a dark edge round the screen, a moving grain, a red wedge at the edge that shows which way a hit came from, and a white flash. None of them read the picture, so they need no [frame read](frame.md). Use them for a dark corner in a horror scene, grain in a cutscene, damage markers in a shooter, or a flash from lightning. They are drawn over the picture and under the HUD (the on-screen numbers and icons).

## What it looks like

- **Vignette:** the edges of the screen grow darker in a smooth curve toward the corners. The centre can sit off the middle of the screen, and the falloff can be smooth, straight or steep.
- **Grain:** a fine noise that moves each frame, darkening and brightening the picture by a few per cent. The average brightness stays the same.
- **Damage wedges:** a soft red band on the screen edge, showing the direction a hit came from. Up to four can show at once. Each one fades in fast, holds, and fades out.
- **Flash:** a whole-screen colour that rises fast and then decays. It is either added to the picture (light) or blended over it.

## How to add it

The lens draws in the translucent list, after the world and before the HUD. (The translucent list is the group of see-through things the PVR (the Dreamcast's graphics chip) draws after the solid ones.) The simple calls draw the whole screen at the default settings, so you only need the calls below.

**At load, after `pvr_init`:**

1. Call `sh4der_lens_init();`. It makes the 64 x 64 grain tile in video memory (a small square of grain that repeats across the screen) and compiles the drawing settings the overlays need. The PVR calls these settings headers. It returns 1 once they are ready. Then ask `sh4der_lens_ready()`. It returns 1 when the grain tile is there. If you want no grain, call `sh4der_lens_init_headers();` instead. It needs no video memory.

2. Call `sh4der_lens_vignette_setup(w, h);` with the screen size in pixels. Call it again whenever the screen size changes. The vignette is drawn from a table of points round the screen's edge, and the call builds that table. It returns 1 when the table is ready.

**Each frame, in the translucent list after the world:**

3. Call `sh4der_lens_vignette_draw();` (no arguments). It draws nothing until step 2 has returned 1.

4. Call `sh4der_lens_grain(frame, w, h);`, where `frame` is a counter that goes up by one each frame. The grain moves with the counter, so it changes every frame. It draws nothing when there was no video memory for the tile.

5. **Damage wedges.** Keep an array `sh4der_lens_hit_t hits[SH4DER_LENS_HIT_MAX];` and zero it at start. When something hits the player, call `sh4der_lens_hit_add(hits, SH4DER_LENS_HIT_MAX, right, fwd);`. Here `right` is the part of the attacker's direction that lies along the camera's right axis, and `fwd` is the part that lies along the camera's forward axis (straight ahead). Both are measured in camera space. If the direction is close to a wedge that is still showing, that wedge is refreshed instead of a new one being made. Then, each frame, call `sh4der_lens_hit_tick(hits, SH4DER_LENS_HIT_MAX, dt);` and `sh4der_lens_hits_draw(hits, SH4DER_LENS_HIT_MAX, w, h);`.

6. **Flash.** Keep a `sh4der_lens_flash_t fl;` and zero it at start. When a flash happens, call `sh4der_lens_flash_hit(&fl, SH4DER_LENS_FLASH_PEAK);`. Each frame, call `sh4der_lens_flash_step(&fl, dt);` and then `sh4der_lens_flash_draw(&fl, rgb, additive, w, h);`. Here `rgb` is the colour, given by `SH4DER_LENS_FLASH_R`, `_G` and `_B`. Pass `additive` as 1 to add the flash to the picture, or 0 to blend it over the picture.

**Each time you call `pvr_init`** (every `pvr_init` clears video memory): call `sh4der_lens_forget();`, then `sh4der_lens_init();` and `sh4der_lens_vignette_setup(w, h);` again.

Each overlay has a depth key: a number that sets where it falls in the order of the translucent list. The depth test is off for these overlays, so a key never hides anything behind it. The keys are vignette 430, grain 432, damage wedges 950 and flash 960, and they all sit below the HUD's key of 1000.

## Variants

When the simple calls do not fit, the library has variations. Every variation draws in the translucent list. Until its own settings are compiled, it sends nothing and returns 0.

**A grain of your own** (`sh4der_lens_grain_t`). Make it in one of three ways:

- `sh4der_lens_grain_make(&g, tile, px, seed, kind);` makes a tile and uploads it. `tile` is a power of two from 16 to 128. Check it with `sh4der_lens_grain_tile_ok(tile)`. `px` is the number of screen pixels that one texel covers (1 or 2). A texel is one pixel of the tile's picture, not of the screen. `kind` is `SH4DER_LENS_GRAIN_MONO`, `_CHROMA` (a colour grain) or `_SOFT` (a gentler grain). The call returns 1, or 0 when there is no video memory.
- `sh4der_lens_grain_load(&g, texels, tile, px);` uploads your own tile of ARGB4444 texels (16-bit pixels, with four 4-bit channels: alpha, red, green and blue), with the rows listed from the top. The library works out the tile's average brightness. So the average is kept, even for a tile that is not half grey.
- `sh4der_lens_grain_use(&g, tex, tile, px, mean);` uses a texture that is already in video memory. The library does not free it.

Then choose how the grain moves with `sh4der_lens_grain_move(&g, SH4DER_LENS_MOVE_HOLD, SH4DER_LENS_GRAIN_HOLD);`. The move choices are in the table below.

| Move | What the grain does |
|---|---|
| `JUMP` | Takes a new position in the tile every frame. |
| `HOLD` | Keeps one position for a few frames (`SH4DER_LENS_GRAIN_HOLD` frames). |
| `DRIFT` | Slides slowly down the tile. |
| `STILL` | Does not move at all, like dirt on the glass. |

Draw the grain over a rectangle with `sh4der_lens_grain_draw(&g, frame, x0, y0, x1, y1, z, amp, neutral);`. `amp` is the strength, from 0 up to `SH4DER_LENS_GRAIN_AMP_MAX`. `neutral` decides whether the average brightness of the picture stays the same. With `neutral` at 1, a second layer brightens the picture to make up for the darkening of the first, so the average brightness is kept. With `neutral` at 0, only one layer is drawn, and the picture is a little darker. Free the grain with `sh4der_lens_grain_free(&g);`. Or, after a PVR start, mark it as not ready with `sh4der_lens_grain_forget(&g);`.

**A vignette of your own** (`sh4der_lens_vig_t`). Start from `sh4der_lens_vig_default(&v, w, h);`, and then change the fields you need: `strength`, `inner`, `outer`, `tint[3]`, `spokes` and `rings`. The vignette is built from spokes, the lines that run from the centre out to the edge, and rings, the bands that step outward from the centre. Then set the shape:

- `sh4der_lens_vig_round(&v, round);` picks the outline. 0 follows the screen's own shape, and 1 is a circle.
- `sh4der_lens_vig_centre(&v, cx, cy);` sets the centre as shares of the screen. 0.5 is the middle.
- `v.curve` sets the falloff: `SH4DER_LENS_CURVE_SMOOTH`, `_LINEAR` or `_SQUARE`.

Call `sh4der_lens_vignette_shape(&v);` to use it. To draw it moved by `ox, oy` pixels at depth `z`, call `sh4der_lens_vignette_draw_at(ox, oy, z);`. To draw it in the same place as `sh4der_lens_vignette_draw`, use `(0, 0, SH4DER_LENS_Z_VIG)`.

**A vignette shape built once.** A mesh is a set of triangles. If the vignette does not change, build its vertices once, as a mesh, and reuse them. `sh4der_lens_vig_mesh(&v, verts, cap);` fills an array of `sh4der_lens_vtx_t` and returns the number of vertices. That number is `(rings + 1) x 2 x (spokes + 1)`. It returns 0 when `cap` is too small. Each frame, draw the mesh with `sh4der_lens_vignette_mesh_draw(verts, count, per, ox, oy, z);`. Here `per` is the number of vertices in one ring, `2 x (spokes + 1)`.

## Settings

The default values come from `include/sh4der_lens.h` (lines 101 to 146, with the depth keys on lines 138 to 141). The macros are plain `#define`s with no guard, so do not redefine them. To give one overlay its own values, use the variations above: a grain of your own, or your own `sh4der_lens_vig_t`.

| Macro | Default | What it does |
|---|---|---|
| `SH4DER_LENS_VIG_STRENGTH` | 0.45 | How dark the edge gets (0 to 1). The multiplier falls to 1 minus this. |
| `SH4DER_LENS_VIG_INNER` | 0.60 | Radius where the darkening starts. |
| `SH4DER_LENS_VIG_OUTER` | 1.10 | Radius where the darkening reaches full strength. Must be larger than `INNER`. |
| `SH4DER_LENS_VIG_ROUND` | 0.0 | 0 follows the screen's shape, and 1 is a circle. |
| `SH4DER_LENS_VIG_SPOKES` | 32 | Spokes round the screen, from 3 up to `SH4DER_LENS_SPOKES_MAX` (32). |
| `SH4DER_LENS_VIG_RINGS` | 8 | Rings across the falloff, from 1 up to `SH4DER_LENS_RINGS_MAX` (16). |
| `SH4DER_LENS_TINT_R`, `_G`, `_B` | 1.0 each | Colour multiplier of the vignette at full strength. 1 is neutral. |
| `SH4DER_LENS_GRAIN_TILE` | 64 | Grain tile, in texels along each side. A power of two. |
| `SH4DER_LENS_GRAIN_AMP` | 0.06 | How much the grain swings: about plus or minus 3 %. |
| `SH4DER_LENS_GRAIN_PX` | 1 | Screen pixels that each grain texel covers (1 is fine, 2 is coarse). |
| `SH4DER_LENS_GRAIN_SEED` | 0x9a1d | Seed of the default tile. |
| `SH4DER_LENS_GRAIN_TILE_MIN` | 16 | Smallest tile side, in texels, for a grain of your own. |
| `SH4DER_LENS_GRAIN_TILE_MAX` | 128 | Largest tile side, in texels, for a grain of your own. |
| `SH4DER_LENS_GRAIN_AMP_MAX` | 0.5 | Largest amplitude a grain may have. |
| `SH4DER_LENS_GRAIN_HOLD` | 2 | Frames that a `HOLD` grain keeps one position. |
| `SH4DER_LENS_GRAIN_DRIFT` | 1 | Texels per frame that a `DRIFT` grain slides. |
| `SH4DER_LENS_HIT_MAX` | 4 | Damage wedges that can show at once. |
| `SH4DER_LENS_HIT_ATTACK_S` | 0.05 | Seconds to reach full alpha (see-through strength). |
| `SH4DER_LENS_HIT_HOLD_S` | 1.0 | Seconds at full alpha before the wedge starts to fade. |
| `SH4DER_LENS_HIT_LIFE_S` | 1.5 | Age at which a wedge is gone. |
| `SH4DER_LENS_HIT_MERGE_COS` | 0.9397 | Cosine of 20 degrees. A hit this close to a showing wedge refreshes it. |
| `SH4DER_LENS_HIT_ALPHA` | 0.8 | Alpha on the edge at full. |
| `SH4DER_LENS_HIT_WIDTH` | 40.0 | Half width of the wedge on the edge, in pixels. |
| `SH4DER_LENS_HIT_DEPTH` | 96.0 | How far the wedge reaches inward, in pixels. |
| `SH4DER_LENS_HIT_TAPER` | 0.45 | The inner edge's half width, as a share of `WIDTH`. |
| `SH4DER_LENS_HIT_R`, `_G`, `_B` | 1.0, 0.10, 0.05 | Colour of the wedge. |
| `SH4DER_LENS_FLASH_PEAK` | 0.35 | Highest level a hit reaches (0 to 1). |
| `SH4DER_LENS_FLASH_ATTACK_S` | 0.03 | Time constant with which the level follows the target up. |
| `SH4DER_LENS_FLASH_DECAY_S` | 0.25 | Time constant with which the target falls. |
| `SH4DER_LENS_FLASH_R`, `_G`, `_B` | 0.60, 0.80, 1.00 | Colour of the flash (blue-white). |
| `SH4DER_LENS_Z_VIG`, `_Z_GRAIN`, `_Z_HIT`, `_Z_FLASH` | 430, 432, 950, 960 | Depth keys of the overlays. They sit under the HUD at 1000. |

The vignette mesh holds at most 32 spokes and 16 rings (`SH4DER_LENS_SPOKES_MAX` and `SH4DER_LENS_RINGS_MAX`).

## Pitfalls

- **Load the texture before the transfer queue starts.** The texture goes into video memory by PVR DMA, and the transfer queue (`sh4der_dmaq`) holds that channel from `sh4der_dmaq_init` on, so the copy is refused. Call the setup before `sh4der_dmaq_init`, between scenes.
- **Ask `sh4der_lens_ready()`, not `sh4der_lens_init()`.** `sh4der_lens_init` returns 1 even when there was no video memory for the grain tile. The lens then draws without grain. `sh4der_lens_ready()` says whether the tile is there. Nothing tries again until the next PVR start.
- **A PVR start clears video memory.** Call `sh4der_lens_forget();` at each PVR start, and then run the init and the setup again.
- **Rebuild the vignette when the screen size changes.** Call `sh4der_lens_vignette_setup(w, h);` again.
- **A draw before its setup sends nothing.** Each draw first checks that its drawing settings are compiled. If an overlay is missing, check that `sh4der_lens_init` (or `sh4der_lens_init_headers`, or the grain's own make call) has run.
- **Do not fill a `sh4der_lens_vig_t` by hand.** Start from `sh4der_lens_vig_default`. Otherwise the centre and the curve are not set.
- **With `neutral` at 0, the picture gets darker.** It is darker by the grain's amplitude times (1 minus the tile's average brightness). That is the cost of using one layer instead of two.
- **Keep the grain amplitude under 0.5.** Above that, the brightening step cannot bring the average brightness back.
- **A grain from `sh4der_lens_grain_use` is yours to free.** `sh4der_lens_grain_free` leaves its texture alone, so you free the texture yourself.
- **Use the library's constructors.** Build a grain with `make`, `load` or `use`. Then only read its fields, and never set them yourself.
- **Keep the HUD drawn over the overlays.** The overlays' depth keys run from 430 to 960, below the HUD's key of 1000. Keep the HUD's key at 1000 or above.

## Related

- [Frame read](frame.md): the screen filters that do read the picture.
- [Screen filters](visor.md): night, amber and thermal looks, with grain and scanlines on top of the grade.
- [Fake focus blur](focus.md)
