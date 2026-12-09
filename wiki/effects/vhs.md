---
title: "VHS Playback"
tags: [effect, vhs, tape, timebase, film, frame-texture, title-screen]
updated: 2026-12-08
sources: [include/sh4der_vhs.h, include/sh4der_timebase.h, include/sh4der_film.h, include/sh4der_ca.h, src/sh4der_ca.c, README.md "The vhs effect", README.md "Vhs tuning", test/vhs_test.c, demo/pvrhacks/pvrhacks.c, demo/pvrhacks/tools/title_art.py]
---
# VHS Playback

![a title picture played from a worn tape](../images/vhs.png)

**What you will learn:** how to play a still picture, such as a title card or a menu's background, as an old video tape shows it, and keep the menu's words sharp over it.
**For:** a programmer making a title screen, a menu or a pause screen with a home-video look.

> **In plain words.** A picture played from a worn video tape never sits still. Its rows sway sideways by about a pixel, the bottom few rows jump where the tape deck's two heads take turns, the colours smear a little, the brightness wanders, faint scratches and short white streaks come and go, and now and then the tracking slips and a torn band of rows rolls up the picture. This module does all of that to one picture, every frame. It is built from three parts of the library: [Tape Wobble](timebase.md) works out how far each row slides, the frame texture's band call (`sh4der_ca_channel_rows`, [Colour fringe](ca.md)) draws the picture as bands, and [Film Grain and Wear](film.md) gives the wear. Your menu's words are drawn after it, so they stay still.

## Try this first

1. At load, after `pvr_init`: `sh4der_vhs_init(&vhs, 640.0f, 480.0f);`. Then `sh4der_ca_setup(&g, 0, 1)`, and `pvr_txr_load(picture, g.tex[0], 640 * 480 * 2)` with your picture as RGB565, one row of 640 after the other. Then `sh4der_vhs_headers(&hdr);`.
2. Every frame, before the scene: `sh4der_vhs_frame(&vhs, t, &frame);`, with `t` the time in seconds.
3. In the opaque list: `sh4der_vhs_draw_op(&g, 0, &vhs, &frame);`.
4. First thing in the translucent list: `sh4der_vhs_draw_tr(&g, 0, &vhs, &frame, &hdr);`. Then your words and panels, at a z above `SH4DER_VHS_Z_WEAR` (2.5).

The defaults are the look of the PVR Hacks disc's menu: a sway of about a pixel, a slip every 13 seconds (`SH4DER_VHS_GLITCH_EVERY_S`) that lasts 0.45 seconds (`SH4DER_VHS_GLITCH_S`).

Choosing an effect: [What do you want?](../start-here/what-do-you-want.md) (the old film and tape row), or [Camera and screen](../start-here/genre-camera-and-screen.md). Header: [sh4der_vhs.h](../../include/sh4der_vhs.h).

## What it does

Each call to `sh4der_vhs_frame` plays one field of the tape and fills a `sh4der_vhs_frame_t`:

- **The rows.** One mesh row every 4 pixels of the picture (`SH4DER_VHS_STEP_PX`), 121 for a picture 480 high, each with its sideways shift in pixels. The tape model works out 240 rows (`SH4DER_VHS_SIM_ROWS`); each mesh row takes the nearest. No shift passes `SH4DER_VHS_OVERSCAN` (24 pixels).
- **The brightness.** One colour for a rectangle over the picture that multiplies it: the picture wanders 3 % at most (`SH4DER_VHS_FLICKER` 0.015 each way), at under 3 changes a second.
- **The wear.** Up to 24 flat quads (`SH4DER_VHS_QUADS_MAX`): faint scratches down the picture, up to 3 short white streaks (`SH4DER_VHS_DROPOUTS`), and during a slip, white noise in the torn band.
- **The slip.** Every `SH4DER_VHS_GLITCH_EVERY_S` seconds, none in the first period, the drum's flutter rises to `SH4DER_VHS_GLITCH_FLUTTER`, the tape's tension to `SH4DER_VHS_GLITCH_TENSION` (the top rows hook sideways), and a band `SH4DER_VHS_BAND_PX` high, its rows torn by up to `SH4DER_VHS_TEAR_PX`, rolls from under the picture to over its top. `frame.glitch` is 1 while it runs. For about half a second after a slip the top rows settle back.

The two draw calls send the picture as bands: green in the opaque list, red and blue added in the translucent list with a small colour split between them (`SH4DER_VHS_SMEAR`), then the brightness rectangle and the wear quads.

## Making the picture

The bands cover the screen's 640 pixels plus 24 more on each side (the overscan), so a row moved sideways never shows an empty edge. The texture is spread over that whole width of 688 pixels. To see your picture at its own shape, make the texture this way:

1. Scale the picture to 640 x 480.
2. Give it 24 more columns on each side, the edge columns mirrored.
3. Scale that 688 x 480 picture back to 640 x 480 texels and pack it as RGB565 (a small ordered dither keeps gradients from banding).

`demo/pvrhacks/tools/title_art.py` does this at build time for the PVR Hacks disc, and also keys a logo onto the picture from its own flat background.

## Settings that matter

| Macro | Default | What it does |
|---|---|---|
| `SH4DER_VHS_FLUTTER` | 0.5 | How much the rows sway between slips: about a pixel either way. |
| `SH4DER_VHS_HEAD_US` | 0.6 | The head switch step, in microseconds: the bottom few rows jump 6 to 10 pixels. |
| `SH4DER_VHS_SMEAR` | 0.6 | The colour split between the channels. 0 gives none. |
| `SH4DER_VHS_FLICKER` | 0.015 | How far the brightness wanders each way. |
| `SH4DER_VHS_GLITCH_EVERY_S` | 13.0 | Seconds between slips. Set the field `glitch_every_s` to 0 for none. |
| `SH4DER_VHS_GLITCH_S` | 0.45 | How long a slip lasts. |
| `SH4DER_VHS_BAND_PX` | 18.0 | The torn band's height. |
| `SH4DER_VHS_TEAR_PX` | 14.0 | How far a row in the band tears. |
| `SH4DER_VHS_SEED` | 7 | Picks where the scratches, streaks and tears fall. |

Each is a field of `sh4der_vhs_t` with the same name in lower case, set by `sh4der_vhs_init`; change the field after the init. The README's tuning table lists the limits too.

Memory: the frame texture takes 640 KB of video memory. `sh4der_vhs_t` and `sh4der_vhs_frame_t` take about 2 KB together; keep them static. `sh4der_vhs_frame` needs about 5 KB of stack.

## Pitfalls

- **Video memory.** Load the picture after everything else has its video memory. When `sh4der_ca_setup` returns 0 there is no room: draw your menu without the picture.
- **The texture stride.** `sh4der_ca_setup` sets the PVR's one stride register to 640 texels for the whole chip. If something else draws stride textures of another width, set it again with `pvr_txr_set_stride` while no render runs.
- **Words over the picture.** Draw them in the translucent list at a z above `SH4DER_VHS_Z_WEAR`, so the list's sort draws them after the wear. Anything drawn under the picture's bands is hidden, and anything sent before them is bent with them.
- **Stack.** Call `sh4der_vhs_frame` from the main thread: the tape model keeps about 4.2 KB on the stack.
- **The credit.** The rows' timing is a C port of parts of NTSCRT by Finn McKenty (MIT). A program that uses this module credits NTSCRT and its author, beside SH4DER-PVR.

## Related

- [Tape Wobble](timebase.md): the tape model on its own, for a moving picture.
- [Film Grain and Wear](film.md): the wear of old film.
- [Colour fringe [ca]](ca.md): the frame texture and the band call.
- [Camera and screen guide](../start-here/genre-camera-and-screen.md).
