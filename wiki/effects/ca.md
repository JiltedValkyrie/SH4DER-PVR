---
title: "Colour fringe (ca): the frame texture and chromatic aberration"
tags: [effect, ca, post, render-target]
updated: 2026-12-06
sources: [include/sh4der_ca.h, src/sh4der_ca.c, README.md "The frame texture and chromatic aberration"]
---
# Colour fringe (ca): the frame texture and chromatic aberration

![A brick room with red and blue fringes along the bright edges](../images/ca.png)

**What you will learn:** how to draw the world into a texture, and how to pull its red, green and blue apart toward the edges of the screen.
**For:** a programmer who wants a lens colour fringe, or any effect that needs the whole frame as a texture.

## What it is

The Dreamcast's graphics chip (the PVR, see the [glossary](../glossary.md#the-machine)) cannot read back the picture it is drawing. What it can do is draw the picture into a texture (a [render target](../glossary.md#drawing)) and then draw that texture on the screen. This module holds that frame texture for you.

It also gives the first effect built on it: the colour fringe, also called chromatic aberration. The picture is drawn three times, once for each colour channel, each scaled out from the screen's centre by a different amount. Red is pushed out most, green half as far, and blue not at all. In the middle the three line up; toward the corners red and blue drift apart.

**What it looks like:** a clean middle with red and blue edges in the corners, like a cheap camera lens. Made stronger, it looks like a damaged lens or a glitch.

## The variants

| Variant | What it does | Call |
|---|---|---|
| **Frame texture alone** | The world drawn into a texture and put on screen as one rectangle. You can move, scale or blend it (for a transition, or to mix in the last frame for smoothing over time). | `sh4der_ca_quad` |
| **Colour fringe** | Three meshes, one per channel: green drawn solid, red and blue added on top. | `sh4der_ca_channel` |
| **Banded** | Each row of the picture is moved sideways by its own amount: tape wobble, a torn broadcast, heat haze. | `sh4der_ca_channel_rows` |
| **Full or half size** | 640 x 480 (640 KB of video memory) or 320 x 240 (160 KB). | `half` in `sh4der_ca_setup` |

## Try this first

1. At load, set all fields of a `sh4der_ca_gpu_t ca;` to zero, then: `if (!sh4der_ca_setup(&ca, 0, 1)) printf("ca off: %u KB short\n", ca.short_kb);`
2. Every frame, if the setup worked: call `sh4der_ca_begin(&ca, 0)` where you would call `pvr_scene_begin`. Draw the world as usual, with every screen position multiplied by `ca.size.scale`, and finish the scene.
3. Then start a second scene for the screen. In its opaque (solid) display list call `sh4der_ca_channel(&ca, 0, SH4DER_CA_GREEN, 1.0f, 640, 480, z);`. In its translucent (blended) list make the same call with `SH4DER_CA_RED` and with `SH4DER_CA_BLUE`.
4. Draw the HUD after that, so it stays sharp.

At strength 1.00, red and blue end up 3 pixels apart in the corners. The useful range is 0.25 to 4.00; 12 pixels apart looks like a deliberately damaged lens.

Header: [include/sh4der_ca.h](../../include/sh4der_ca.h).

## How to add it

1. **Reserve the textures, at load.** Set a `sh4der_ca_gpu_t` to zero, then call `sh4der_ca_setup(&ca, half, n)`.
   - `half` is 0 for 640 x 480 or 1 for 320 x 240.
   - `n` is how many frame textures to reserve, 0 to `SH4DER_CA_TEXTURES`. Use 2 if you want to keep the previous frame too, for blending over time.
   - It returns 1 when all of them were reserved. On 0 nothing is reserved, and `ca.short_kb` says how many KB of video memory were missing: print it once and draw normally without the effect.
   - The setup also sets the graphics chip's single stride register (the row width it uses for every row-by-row texture, the kind that is not twiddled: see [Twiddled](../glossary.md)).
2. **Draw the world into the texture.** Call `sh4der_ca_begin(&ca, i)` in place of `pvr_scene_begin`. Multiply your screen positions by `ca.size.scale`. It returns -1 when texture `i` was not reserved; then nothing has begun, and you should draw to the screen instead.
3. **Put it on the screen,** with one of:
   - `sh4der_ca_quad(&ca, i, alpha, dx, dy, z, scale)`: one rectangle, moved by (dx, dy) pixels, with `scale` 1 meaning the size of the screen. With `alpha` 1 it goes in the opaque list; below 1 it is blended and goes in the translucent list.
   - `sh4der_ca_channel(&ca, i, chan, strength, w, h, z)`, called three times: `SH4DER_CA_GREEN` in the opaque list, then `SH4DER_CA_RED` and `SH4DER_CA_BLUE` in the translucent list.
   - `sh4der_ca_channel_rows(&ca, i, chan, strength, w, h, z, row_y, row_shift, n, overscan)`: the same, one channel per call, but with a mesh of `n` rows. Row k sits at height `row_y[k]` (the heights must never go down) and is moved sideways by `row_shift[k]` pixels. Two rows at the same height make a clean break. `overscan` is how many extra pixels hang off each side, so small shifts do not uncover the edge. It returns the number of triangles sent (0 on bad input).
4. **Draw the HUD** after the channels, straight to the screen.
5. **At exit, or when the size changes,** call `sh4der_ca_shutdown(&ca)`.

The exact video memory used: the graphics chip only accepts texture heights that are powers of two, so the texture's height is rounded up to the next one (480 to 512, 240 to 256), and every texel takes 2 bytes. So 640 x 480 takes 640 x 512 texels (640 KB) and 320 x 240 takes 320 x 256 (160 KB). Two textures take twice as much. `sh4der_ca_bytes` gives the bytes of one texture (multiply it by the number of textures you keep), and `sh4der_ca_short_kb(need, have)` tells you how many KB of video memory you are short.

## Settings

| Macro | Value | What it does |
|---|---|---|
| `SH4DER_CA_SPLIT_PX` | 3.0 | At strength 1, how many pixels apart red and blue are in the corners |
| `SH4DER_CA_MESH_X` / `_MESH_Y` | 8 / 6 | Cells across and down each channel's mesh |
| `SH4DER_CA_ROWS_MESH_X` | 2 | Cells across the banded mesh |
| `SH4DER_CA_TEXTURES` | 2 | Most frame textures that can be reserved |
| `SH4DER_CA_RED` / `_GREEN` / `_BLUE` | 0 / 1 / 2 | Channel numbers: red pushed out most, green half as far, blue not moved |

Recommended (from the header): 640 x 480 for the fringe on its own; 320 x 240 when you also blend frames over time ([taa](taa.md)), or when video memory is short. The effect is off by default.

## Pitfalls

- **No memory, no effect.** A setup that returns 0 reserves nothing. Draw normally, and print `short_kb` once, not every frame.
- **There is one stride register for every row-by-row texture.** The setup sets it to the frame's width. [Motion blur](trail.md) uses it too, so do not run both at once.
- **Scale your screen positions** by `ca.size.scale` while drawing into the texture, or the world lands in one corner.
- **Green goes in the opaque list, red and blue in the translucent list.** Putting them in the wrong list gives the wrong colours.
- **There are two scenes every frame:** one that draws the world into the texture, and one that draws to the screen. Draw the HUD in the second.

## See also

- [Tape wobble](timebase.md): row shifts for `sh4der_ca_channel_rows`.
- [Screen warp](warp.md), [Smooth edges over time](taa.md), [Motion blur](trail.md).
- [Glossary](../glossary.md)
- [What do you want to make?](../start-here/what-do-you-want.md)
