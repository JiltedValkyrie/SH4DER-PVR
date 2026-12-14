---
title: "Depth of Field"
tags: [effect, focus, post]
updated: 2026-12-06
sources: [include/sh4der_focus.h, src/sh4der_focus.c, wiki/reference.md "The focus effect"]
---
# Depth of Field

**What you will learn:** how to keep one part of the picture sharp and let the rest go soft, without needing to know how far away each pixel is.
**For:** a programmer who wants a close-up with a soft background, a scope with a soft rim, a blurred game behind a pause menu, or a tilt-shift "toy town" look.

## What it is

The Dreamcast cannot read back how far away each pixel is, so real depth of field is not possible. This effect fakes it. Each frame, a small copy of the screen is blurred on the main processor and drawn over the sharp picture through a grid of triangles (the mesh). The mesh is see-through where you want the picture sharp and solid where you want it soft, with a smooth edge between the two.

**What it looks like:** a camera focused on one thing. Inside your chosen shape the picture is crisp; outside it, the picture is soft.

## The shapes

| Shape | What it keeps sharp | Typical use |
|---|---|---|
| `SH4DER_FOCUS_DISC` | A circle | A scope, a zoom |
| `SH4DER_FOCUS_BAND` | A band across the screen | Tilt-shift (the toy town look) |
| `SH4DER_FOCUS_RECT` | A box | A close-up subject, a face in a dialogue |

## Try this first

1. At load, call `sh4der_focus_init(&g)`. If it returns -1 there is not enough video memory: draw nothing.
2. Call `sh4der_focus_mask_default(&m, SH4DER_FOCUS_DISC)`. This gives a 120 pixel circle in the middle of the screen with a 48 pixel soft edge.
3. Every frame: blur the small screen copy and upload it between scenes, then draw the mesh after the world and before the HUD (the steps are below).

Header: [include/sh4der_focus.h](../../include/sh4der_focus.h).

## How to add it

1. **At load:** declare `sh4der_focus_gpu_t g;` and call `sh4der_focus_init(&g)`. If it returns less than 0, turn the effect off. It reserves the blur texture (16,384 bytes of video memory, 128 x 64 pixels in RGB565) and compiles the polygon header (the drawing settings) for a blended layer.
2. **Pick the shape:** declare `sh4der_focus_mask_t m;` and call `sh4der_focus_mask_default(&m, shape);`. Then move or resize it: `m.cx` and `m.cy` are the centre in pixels; `m.hw` is the disc's radius or the box's half width; `m.hh` is the band's or box's half height; `m.feather` is the width of the soft edge in pixels (above 0).
3. **Every frame, get the small screen copy:** an 80 x 60 RGB565 grid of samples of the frame on screen. It is the same grid that [Exposure and grade](look.md) reads through the [frame read](frame.md), so you do not need to read the screen a second time.
4. **Blur it:** call `sh4der_focus_box565(grid, blurred)`, where `blurred` is a 128 x 64 `uint16_t` array. The 80 x 60 grid lands in its top-left corner.
5. **Upload it:** call `sh4der_focus_upload(&g, blurred)`. It copies the blur into video memory by PVR-DMA and returns 0 when the copy ended, or -1 when it was refused (see the [transfer queue](dmaq.md)). The blurred grid must be 32-byte aligned.
6. **Draw it:** inside the translucent list (the blended polygons, see [display list](../glossary.md)), after the world and before the HUD, call `sh4der_focus_submit(&g, &m, SH4DER_FOCUS_Z)`.

If you draw the mesh yourself, `sh4der_focus_mesh(&m, out)` fills in 408 vertices (`SH4DER_FOCUS_VERTS`), and `sh4der_focus_sharp(&m, x, y)` gives how sharp any pixel is, from 0 to 1.

## Settings

From the header and the README section "Focus tuning":

| Macro | Value | Meaning |
|---|---|---|
| `SH4DER_FOCUS_FEATHER` | 48.0 | Width of the soft edge, in pixels |
| `SH4DER_FOCUS_DISC_R` | 120.0 | Disc radius, in pixels |
| `SH4DER_FOCUS_BAND_H` | 60.0 | Band half height, in pixels |
| `SH4DER_FOCUS_RECT_W` | 100.0 | Box half width, in pixels |
| `SH4DER_FOCUS_RECT_H` | 80.0 | Box half height, in pixels |
| `SH4DER_FOCUS_MAX` | 1.0 | The blur strength where the picture is fully soft, from 0 to 1 |
| `SH4DER_FOCUS_Z` | 1.0 | The mesh's depth in the list |
| `SH4DER_FOCUS_SRC_W`, `_SRC_H` | 80, 60 | Size of the grid of screen samples |
| `SH4DER_FOCUS_TEX_W`, `_TEX_H` | 128, 64 | Size of the blur texture (powers of two) |
| `SH4DER_FOCUS_GRID_X`, `_GRID_Y` | 16, 12 | Mesh cells across and down |
| `SH4DER_FOCUS_SCREEN_W`, `_SCREEN_H` | 640, 480 | Screen size, in pixels |

## Pitfalls

- **No video memory, no effect.** If the init returns -1, draw nothing.
- **The soft part lags a little behind the picture.** The grid is read from the frame on screen, which is one or two frames old, so fast motion shows it.
- **Draw it before the HUD.** Otherwise the HUD goes soft too.
- **The blur is coarse.** It is an 80 x 60 picture stretched over the whole screen: good for a soft background, not for a fine lens blur.

## See also

- [Exposure and grade](look.md), [Frame read](frame.md): where the grid comes from.
- [Screen filters](visor.md): its thermal mode uses a map the same size as the 80 x 60 grid the look effect reads (the grid in the settings above).
- [dofmip](dofmip.md): focus blur by distance, using the mip bias on textured polygons.
