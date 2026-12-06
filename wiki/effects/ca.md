---
title: "Colour fringe (ca): the frame texture and chromatic aberration"
tags: [effect, ca, post, render-target]
updated: 2026-12-06
sources: [include/sh4der_ca.h, src/sh4der_ca.c, README.md "The frame texture and chromatic aberration"]
---
# Colour fringe (ca): the frame texture and chromatic aberration

**What you will learn:** how to draw the world into a texture, and how to pull its colours apart toward the screen's edges.
**For:** a programmer who wants a lens colour fringe, or any effect that needs the whole frame as a texture.

## What it is

The PVR cannot read the picture it is drawing, but it can draw the picture into a texture (a [render target](../glossary.md#drawing)) and then draw that texture on the screen. This module holds that frame texture, and the first effect made with it: the colour fringe (chromatic aberration). The picture is drawn three times, once per colour, about the screen's centre: red is pushed out most, green half as far, and blue not at all. In the middle the three line up; toward the corners red and blue drift apart.

**What it looks like:** a clean middle and red and blue edges in the corners, as a cheap camera lens gives. Stronger, it looks like a damaged lens or a glitch.

## The variants

| Variant | What it does | Call |
|---|---|---|
| **Frame texture alone** | The world drawn into a texture, put on screen as one quad. Can be moved, scaled or blended (for a transition or a temporal blend). | `sh4der_ca_quad` |
| **Colour fringe** | Three channel meshes: green opaque, red and blue added. | `sh4der_ca_channel` |
| **Banded** | Each row of the picture moved sideways by its own amount: tape wobble, a torn broadcast, heat haze. | `sh4der_ca_channel_rows` |
| **Full or half size** | 640 x 480 (640 KB of video memory) or 320 x 240 (160 KB). | `half` in `sh4der_ca_setup` |

## Try this first

1. At load: zero a `sh4der_ca_gpu_t ca;` then `if (!sh4der_ca_setup(&ca, 0, 1)) printf("ca off: %u KB short\n", ca.short_kb);`
2. Each frame, if it is on: `sh4der_ca_begin(&ca, 0)` in place of `pvr_scene_begin`, draw the world as usual (screen positions times `ca.size.scale`), finish the scene.
3. Then the screen scene: in the opaque list `sh4der_ca_channel(&ca, 0, SH4DER_CA_GREEN, 1.0f, 640, 480, z);` in the translucent list the same with `SH4DER_CA_RED` and `SH4DER_CA_BLUE`.
4. Draw the HUD after, sharp.

Strength 1.00 puts red and blue 3 pixels apart in the corner. Useful range 0.25 to 4.00; 12 pixels is a deliberately damaged lens.

Header: [include/sh4der_ca.h](../../include/sh4der_ca.h).

## How to add it

1. **Hold the textures (at load).** Zero a `sh4der_ca_gpu_t`, then `sh4der_ca_setup(&ca, half, n)`: `half` 0 for 640 x 480, 1 for 320 x 240; `n` 0 to `SH4DER_CA_TEXTURES` (2 for a history, for a temporal blend). It returns 1 when all are held. On 0 nothing is held and `ca.short_kb` says how many KB were missing: print it once and draw as normal. The setup sets the PVR's one stride register.
2. **Draw the world into the texture.** `sh4der_ca_begin(&ca, i)` in place of `pvr_scene_begin`. Multiply your screen positions by `ca.size.scale`. It returns -1 when texture `i` is not held (nothing begun: draw to the screen instead).
3. **Put it on screen**, one of:
   - `sh4der_ca_quad(&ca, i, alpha, dx, dy, z, scale)`: one quad, moved by (dx, dy) pixels, `scale` 1 to the screen. `alpha` 1 goes in the opaque list; under 1 is blended, in the translucent list.
   - `sh4der_ca_channel(&ca, i, chan, strength, w, h, z)` three times: `SH4DER_CA_GREEN` in the opaque list, `SH4DER_CA_RED` and `SH4DER_CA_BLUE` in the translucent list.
   - `sh4der_ca_channel_rows(&ca, i, chan, strength, w, h, z, row_y, row_shift, n, overscan)`: the same per channel, with `n` mesh rows at heights `row_y` (never falling) each moved by `row_shift` pixels. Two rows at the same height make a clean break. `overscan` pixels hang off each side so small shifts uncover nothing. Returns the triangles sent (0 on bad input).
4. **HUD** after the channels, straight to the screen.
5. **At exit or on a size change:** `sh4der_ca_shutdown(&ca)`.

Exact video memory, whole tile rows of 2-byte texels: 640 x 480 holds 640 x 512 texels (640 KB), 320 x 240 holds 320 x 256 (160 KB); two textures double it. `sh4der_ca_bytes` and `sh4der_ca_short_kb` do this sum.

## Settings

| Macro | Value | What it does |
|---|---|---|
| `SH4DER_CA_SPLIT_PX` | 3.0 | At strength 1, red and blue this many pixels apart in the corner |
| `SH4DER_CA_MESH_X` / `_MESH_Y` | 8 / 6 | Cells across and down a channel's mesh |
| `SH4DER_CA_ROWS_MESH_X` | 2 | Cells across the banded mesh |
| `SH4DER_CA_TEXTURES` | 2 | Most frame textures held |
| `SH4DER_CA_RED` / `_GREEN` / `_BLUE` | 0 / 1 / 2 | Channel numbers: red pushed out most, green half as far, blue not moved |

Recommended (header): 640 x 480 for the fringe alone; 320 x 240 when a temporal blend ([taa](taa.md)) rides on it or video memory is short. Off by default.

## Pitfalls

- **No memory, no effect.** A setup that returns 0 holds nothing; draw normally and print `short_kb` once, not every frame.
- **One stride register for every stride texture.** The setup sets it to the frame width. [Motion blur](trail.md) uses it too: do not run both at once.
- **Scale your screen positions** by `ca.size.scale` while drawing into the texture, or the world lands in a corner.
- **Green goes in the opaque list**, red and blue in the translucent list; the wrong list gives a wrong colour.
- **Two scenes a frame:** the world scene and the screen scene. Draw the HUD in the second.

## See also

- [Tape wobble](timebase.md): row shifts for `sh4der_ca_channel_rows`.
- [Screen warp](warp.md), [Smooth edges over time](taa.md), [Motion blur](trail.md).
- [What do you want to make?](../start-here/what-do-you-want.md)
