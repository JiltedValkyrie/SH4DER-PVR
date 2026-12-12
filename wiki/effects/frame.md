---
title: "Frame Readback"
tags: [effect, frame, post]
updated: 2026-12-06
sources: [include/sh4der_frame.h, src/sh4der_frame.c, wiki/reference.md "The frame read"]
---
# Frame Readback

**What you will learn:** how to read the finished picture back off the screen, and why every frame carries a small numbered mark in its corner.
**For:** a programmer using [Exposure and grade](look.md), [Screen bloom](glow.md), [Dark shafts of light](shafts.md), [Fake focus blur](focus.md) or [Corner darkening](ao.md), or anything else that must know what the viewer actually sees.

## What it is

Some effects need to know how bright the picture on screen is. Automatic brightness, for example, makes the picture brighter in a dark room, the way an eye adjusts. To do that, the library samples the picture on the screen at a small grid of 80 by 60 points and reads each point's colour.

There is a catch. The picture on the screen is one or two frames behind the one you are drawing now, and which of the two it is changes from frame to frame. If an effect assumes it is reading last frame, it corrects the wrong frame and the picture pulses. So every frame carries a tiny coloured block (the stamp) in its top-left corner, holding a number from 0 to 7. The read finds that number, so it knows which frame it saw, and you can look up the settings that frame was drawn with: its gain (how much it was brightened or darkened) and its glow strength.

**What it looks like:** nothing by itself, apart from a 4 x 4 pixel block in the corner. It is what lets automatic brightness and bloom stay steady instead of pulsing.

## What you get

| Output | What it is | Used by |
|---|---|---|
| `raw` grid | One sample for each grid point, 80 x 60, in RGB565 (16-bit colour: 5 bits red, 6 green, 5 blue) | The eye's brightness ([look](look.md)), [focus](focus.md) |
| `dark` grid (optional) | For each grid point, the darker of two samples (the point itself and the pixel 3 to the right and 3 down), channel by channel | [Screen bloom](glow.md), as its source picture |
| The stamp | Which frame was read, 0 to 7 | Looking up that frame's gain and glow, to take them off |

## Try this first

1. At load, call `sh4der_frame_hist_reset(&h)`.
2. Every frame, before drawing, call `id = sh4der_frame_next(&h, gain, gain_ln, glow)`.
3. Draw the scene. Then, last of all, call `sh4der_frame_stamp_draw(id, z)` in the translucent list (the list of blended polygons; see the [glossary](../glossary.md)).
4. Once the scene is on the screen, call `seen = sh4der_frame_read(raw, dark, 640, 480)`. `h.gain[seen]` is the gain that frame was drawn with.

Header: [include/sh4der_frame.h](../../include/sh4der_frame.h).

## How to add it

1. **At load:** `sh4der_frame_hist_t h; sh4der_frame_hist_reset(&h);`. The history `h` is a small table of the last eight frames: for each one it keeps the brightness gain, its log and the glow strength drawn on it, found by that frame's stamp number. The reset starts every frame in the history with gain 1 and no glow.
2. **Before drawing each frame:** `unsigned id = sh4der_frame_next(&h, gain, gain_ln, glow);`. `gain` is the brightness gain you apply to this frame (1 means none), `gain_ln` is its natural log, and `glow` is the glow strength you draw this frame (0 means none). The call records them and gives you the frame's number.
3. **Draw** the frame as usual.
4. **Last, over everything:** call `sh4der_frame_stamp_draw(id, z)` in the translucent list. Its depth test always passes, so the stamp is drawn over everything whatever `z` is.
5. **After the scene is on the screen:** call `unsigned seen = sh4der_frame_read(raw, dark, fb_w, fb_h);`, where `fb_w` and `fb_h` are the screen's width and height. `raw` is an array of `SH4DER_FRAME_GRID_X * SH4DER_FRAME_GRID_Y` `uint16_t` values. `dark` is an array of the same size, or `NULL` if you do not need it. The call returns the stamp number it found.
6. **Use the history:** `h.gain[seen]`, `h.gain_ln[seen]` and `h.glow[seen]` are what that frame was drawn with. To take the gain back off a grid, so you see the scene's real brightness, call `sh4der_frame_degain(raw, n, h.gain[seen])`.

Helpers:

- `sh4der_frame_stamp_argb(id)` turns a number into the stamp's colour, and `sh4der_frame_stamp_id(px)` turns a pixel's colour back into the number.
- `sh4der_frame_min565(p, q)` gives the darker of two pixels.
- `sh4der_frame_hot(facing)` says how directly you are looking at a sun. Pass `facing` as the cosine of the angle between the way the camera looks and the direction to the light. It gives 0 up to `SH4DER_FRAME_HOT_FROM`, rising to 1 when you look straight at it. Use it to make a sun grow and turn white as you face it.

`sh4der_frame_read` and `sh4der_frame_stamp_draw` run on a Dreamcast only. The rest is plain maths that also runs on a PC.

## Settings

From the header and the README's "Frame tuning" table:

| Macro | Value | Meaning |
|---|---|---|
| `SH4DER_FRAME_GRID_X` | 80 | Samples across the screen |
| `SH4DER_FRAME_GRID_Y` | 60 | Samples down the screen |
| `SH4DER_FRAME_STAMP_PX` | 4 | The side of the stamp block, in pixels |
| `SH4DER_FRAME_HISTORY` | 8 | How many frames the history remembers (the stamp holds 3 bits); change it only together with the stamp |
| `SH4DER_FRAME_HOT_FROM` | 0.85 | The cosine of the angle off the view's centre where a sun you face starts to grow (about 32 degrees) |

## Pitfalls

- **Draw the stamp last.** Anything drawn over it changes the number the read finds.
- **Read the screen, not a render target.** A render target (a picture the graphics chip draws into memory to use as a texture) may be only half drawn when you read it.
- **Do not assume the screen shows last frame.** Without the stamp, a correction lands on the wrong frame and the picture pulses.
- **A screen size under 2.** If `fb_w` or `fb_h` is under 2, the read reads nothing and returns 0.
- **No cache flush needed.** The read goes straight to video memory through an uncached address (the header says "uncached 16-bit reads"), so the processor's cache never holds a stale copy.
- **Emulators:** some show the processor a black screen unless they are set to copy the drawn frame into video memory. A real console reads the real frame.

## See also

- [Exposure and grade](look.md), [Screen bloom](glow.md), [Dark shafts of light](shafts.md), [Fake focus blur](focus.md)
