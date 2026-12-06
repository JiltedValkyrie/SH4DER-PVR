---
title: "Fake focus blur [focus]"
tags: [effect, focus, post]
updated: 2026-12-06
sources: [include/sh4der_focus.h, src/sh4der_focus.c, README.md "The focus effect"]
---
# Fake focus blur [focus]

**What you will learn:** how to keep one part of the picture sharp and let the rest go soft, with no depth read.
**For:** a programmer who wants a close-up with a soft background, a scope's soft rim, a blurred game behind a pause menu, or a tilt-shift toy look.

## What it is

The console cannot tell how far away each pixel is, so real depth of field is out. This fakes it. A small copy of the screen is blurred on the CPU and drawn over the sharp frame through a mesh. The mesh is see-through where you want sharp and solid where you want soft, with a smooth edge between.

**What it looks like:** a camera focused on one thing. Inside your shape the picture is crisp; outside it is soft.

## The variants

| Shape | What it keeps sharp | Typical use |
|---|---|---|
| `SH4DER_FOCUS_DISC` | A circle | A scope, a zoom |
| `SH4DER_FOCUS_BAND` | A band across the screen | Tilt-shift (the toy town look) |
| `SH4DER_FOCUS_RECT` | A box | A close-up subject, a dialogue face |

## Try this first

1. At load: `sh4der_focus_init(&g)`. If it returns -1 there is no video memory: draw nothing.
2. `sh4der_focus_mask_default(&m, SH4DER_FOCUS_DISC)`: a 120 pixel circle in the middle of the screen with a 48 pixel soft edge.
3. Each frame, after the world and before the HUD: blur the look's grid, upload it, submit the mesh (see below).

Header: [include/sh4der_focus.h](../../include/sh4der_focus.h).

## How to add it

1. **At load:** `sh4der_focus_gpu_t g; if (sh4der_focus_init(&g) < 0)` then turn the effect off. It allocates the blur texture (16,384 bytes of video memory, 128 x 64 RGB565) and compiles a translucent header.
2. **Pick the mask:** `sh4der_focus_mask_t m; sh4der_focus_mask_default(&m, shape);` then move or resize it: `m.cx`, `m.cy` the centre in pixels; `m.hw` the disc radius or the box half width; `m.hh` the band or box half height; `m.feather` the soft edge in pixels (above 0).
3. **Each frame, get the grid:** the 80 x 60 RGB565 grid of the frame on screen, the same one [Exposure and grade](look.md) reads through the [frame read](frame.md). No second read is needed.
4. **Blur it:** `sh4der_focus_box565(grid, blurred)`, with `blurred` a 128 x 64 `uint16_t` array (the grid lands in its top-left corner).
5. **Upload:** `sh4der_focus_upload(&g, blurred)`.
6. **Draw:** inside the translucent list, after the world and before the HUD: `sh4der_focus_submit(&g, &m, SH4DER_FOCUS_Z)`.

If you draw the mesh yourself, `sh4der_focus_mesh(&m, out)` fills 408 vertices (`SH4DER_FOCUS_VERTS`) and `sh4der_focus_sharp(&m, x, y)` gives the sharpness 0 to 1 at any pixel.

## Settings

From the header and README "Focus tuning":

| Macro | Value | Meaning |
|---|---|---|
| `SH4DER_FOCUS_FEATHER` | 48.0 | Soft edge width, pixels |
| `SH4DER_FOCUS_DISC_R` | 120.0 | Disc radius, pixels |
| `SH4DER_FOCUS_BAND_H` | 60.0 | Band half height, pixels |
| `SH4DER_FOCUS_RECT_W` | 100.0 | Box half width, pixels |
| `SH4DER_FOCUS_RECT_H` | 80.0 | Box half height, pixels |
| `SH4DER_FOCUS_MAX` | 1.0 | Blur at full, 0 to 1 |
| `SH4DER_FOCUS_Z` | 1.0 | Mesh depth in the list |
| `SH4DER_FOCUS_SRC_W`, `_SRC_H` | 80, 60 | The sample grid |
| `SH4DER_FOCUS_TEX_W`, `_TEX_H` | 128, 64 | The blur texture (powers of two) |
| `SH4DER_FOCUS_GRID_X`, `_GRID_Y` | 16, 12 | Mesh cells across and down |
| `SH4DER_FOCUS_SCREEN_W`, `_SCREEN_H` | 640, 480 | Frame size, pixels |

## Pitfalls

- **No video memory, no effect.** An init that returns -1 means draw nothing.
- **The soft part lags a little.** The grid comes from the frame on screen, which is one or two frames old. Fast motion shows it.
- **Draw it before the HUD.** Otherwise the HUD goes soft too.
- **The blur is coarse.** It is an 80 x 60 picture stretched to the screen: good for a soft background, not for a fine lens blur.

## See also

- [Exposure and grade](look.md), [Frame read](frame.md): where the grid comes from.
- [Screen filters](visor.md): its thermal mode uses the same size of map.
- [dofmip](dofmip.md): focus blur by distance through mip bias, on textured polygons.
