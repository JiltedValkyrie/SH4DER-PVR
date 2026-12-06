---
title: "Frame read [frame]"
tags: [effect, frame, post]
updated: 2026-12-06
sources: [include/sh4der_frame.h, src/sh4der_frame.c, README.md "The frame read"]
---
# Frame read [frame]

**What you will learn:** how to read the finished picture back off the screen, and why each frame carries a small numbered mark.
**For:** a programmer using [Exposure and grade](look.md), [Screen bloom](glow.md), [Dark shafts of light](shafts.md), [Fake focus blur](focus.md) or [Corner darkening](ao.md), or anything that must know what the viewer sees.

## What it is

The library samples the picture on the screen on a small grid of 80 by 60 points and reads how bright and what colour it is. The frame on screen is one or two frames behind the one being drawn, and which one changes from frame to frame. So every frame carries a tiny coloured block in its top-left corner holding a number from 0 to 7. The read finds that number and knows which frame it saw, and so which gain and glow that frame was drawn with.

**What it looks like:** nothing by itself, apart from a 4 x 4 pixel block in the corner. It is what lets automatic brightness and bloom stay steady instead of pulsing.

## What you get

| Output | What it is | Used by |
|---|---|---|
| `raw` grid | One sample a cell, RGB565, 80 x 60 | The eye's brightness (look), focus |
| `dark` grid (optional) | The darker of two samples a cell, per channel | The glow's source: the darker of two samples a cell, per channel |
| The stamp | Which frame was read, 0 to 7 | Taking that frame's gain and glow off |

## Try this first

1. At load: `sh4der_frame_hist_reset(&h)`.
2. Each frame, before drawing: `id = sh4der_frame_next(&h, gain, gain_ln, glow)`.
3. Draw the scene, then last of all `sh4der_frame_stamp_draw(id, z)` in the translucent list.
4. Once the scene is on screen: `seen = sh4der_frame_read(raw, dark, 640, 480)`. `h.gain[seen]` is the gain that frame was drawn with.

Header: [include/sh4der_frame.h](../../include/sh4der_frame.h).

## How to add it

1. **At load:** `sh4der_frame_hist_t h; sh4der_frame_hist_reset(&h);` (every frame starts with gain 1 and no glow).
2. **Before drawing each frame:** `unsigned id = sh4der_frame_next(&h, gain, gain_ln, glow);`. `gain` is the eye's gain laid over this frame (1: none), `gain_ln` its natural log, `glow` the glow strength drawn this frame (0: none).
3. **Draw** the frame as usual.
4. **Last, over everything:** `sh4der_frame_stamp_draw(id, z)` in the translucent list, with `z` in front of everything else.
5. **After the scene is on the screen:** `unsigned seen = sh4der_frame_read(raw, dark, fb_w, fb_h);`. `raw` is an array of `SH4DER_FRAME_GRID_X * SH4DER_FRAME_GRID_Y` `uint16_t`; `dark` the same size, or `NULL` if you do not need it. It returns the stamp it found.
6. **Use the history:** `h.gain[seen]`, `h.gain_ln[seen]`, `h.glow[seen]` are what that frame carried. To take the gain off a grid: `sh4der_frame_degain(raw, n, h.gain[seen])`.

Helpers: `sh4der_frame_stamp_argb(id)` and `sh4der_frame_stamp_id(px)` turn a number into the block's colour and back; `sh4der_frame_min565(p, q)` is the darker of two pixels; `sh4der_frame_hot(facing)` is a sun's "looked at" term, 0 up to `SH4DER_FRAME_HOT_FROM` and 1 dead on, for growing and whitening a sun you face.

`sh4der_frame_read` and `sh4der_frame_stamp_draw` are Dreamcast only; the rest is plain maths that runs on a host too.

## Settings

From the header and README "Frame tuning":

| Macro | Value | Meaning |
|---|---|---|
| `SH4DER_FRAME_GRID_X` | 80 | Samples across the frame |
| `SH4DER_FRAME_GRID_Y` | 60 | Samples down the frame |
| `SH4DER_FRAME_STAMP_PX` | 4 | The stamp block's side, pixels |
| `SH4DER_FRAME_HISTORY` | 8 | Frames of history (the stamp's 3 bits); change it together with the stamp |
| `SH4DER_FRAME_HOT_FROM` | 0.85 | Cosine off the view axis where a faced sun starts to grow (about 32 degrees) |

## Pitfalls

- **Draw the stamp last.** Anything drawn over it changes the number the read finds.
- **Read the screen, not a render target.** A render target may be half drawn.
- **Do not assume "last frame".** Without the stamp, a correction lands on the wrong frame and the picture pulses.
- **Frame size below 2.** The read returns 0 and reads nothing when `fb_w` or `fb_h` is under 2.
- **Uncached reads:** the library's read goes straight to video memory through an uncached address (`include/sh4der_frame.h`: "uncached 16-bit reads"), so it needs no cache flush.
- **Emulators:** some show the CPU a black screen unless they copy the drawn frame into video memory. A console reads the real frame.

## See also

- [Exposure and grade](look.md), [Screen bloom](glow.md), [Dark shafts of light](shafts.md), [Fake focus blur](focus.md)
