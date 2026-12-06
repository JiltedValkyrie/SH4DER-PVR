---
title: "Genre guide: camera and screen"
tags: [genre, guide, camera, screen, post, effect]
updated: 2026-12-06
sources: [README.md, AGENTS.md, include/sh4der_look.h, include/sh4der_taa.h, include/sh4der_trail.h, include/sh4der_lens.h, include/sh4der_warp.h, include/sh4der_hexheat.h, include/sh4der_ca.h, include/sh4der_film.h, include/sh4der_timebase.h, include/sh4der_visor.h, include/sh4der_focus.h, include/sh4der_dofmip.h, wiki/effects/look.md, wiki/effects/taa.md, wiki/effects/trail.md, wiki/effects/lens.md, wiki/effects/warp.md, wiki/effects/hexheat.md, wiki/effects/ca.md, wiki/effects/film.md, wiki/effects/timebase.md, wiki/effects/visor.md, wiki/effects/focus.md, wiki/effects/dofmip.md, wiki/effects/frame.md]
---
# Genre guide: camera and screen

**What you will learn:** which screen effect fits the look you want, what each one does, and how to start it.
**For:** a programmer adding a camera feel or a screen look to a Dreamcast program that uses SH4DER-PVR.

These effects change the whole picture, or part of it, after the world is drawn. Most of them cover the whole screen. Reader names follow the [names page](../effects/names.md), section 0. The [glossary](../glossary.md) explains the terms.

## What you can make

A player's eyes can adjust when they walk from a dark room into sun. A boost can get a speed blur, a cutscene can get smoother edges, and a close-up can keep one face sharp. A horror scene can get dark corners and grain, and a flashback can get worn film or a tape wobble.

## The effects

Three of these work on the picture itself. [look](../effects/look.md) reads the frame on screen back on a grid (the [frame read](../effects/frame.md)). [trail](../effects/trail.md) copies the front buffer, which is the picture already on screen. [ca](../effects/ca.md) draws the world into a render target, a picture the chip reads back as a texture.

### Exposure and grade [look]

**What it looks like:** the picture brightens or darkens as an eye adapts, and colour layers tint, lift or fade it.
**Use it when:** a player walks from a dark place into bright light, or a scene needs a day, night or fade look.
**How to use it:** read the frame, take its log average, step the eye with `sh4der_look_eye_step`, then draw the grade layers. The order is in AGENTS.md under "Call order: look" and in "Try this first" below.
**Starting settings:** `SH4DER_LOOK_GAIN_HI` 1.5. Keep the gain between 0.4 and 2.0, because RGB565 bands past that. `SH4DER_LOOK_TRANSIENT` 0.5 and `SH4DER_LOOK_OPEN` 0.3 set how strongly the eye shows. `SH4DER_LOOK_LIGHT_S` 2.0 and `SH4DER_LOOK_DARK_S` 6.0 are the seconds the eye takes to adapt to a brighter or a darker scene. Hold the eye while a torch is lit.
**Read more:** [header](../../include/sh4der_look.h), [effect page](../effects/look.md).

### Smooth edges over time [taa]

**What it looks like:** jagged edges soften, because each frame is blended with the one before, shifted by a fraction of a pixel.
**Use it when:** the camera rests, as in a cutscene, a menu backdrop or a photo mode.
**Starting settings:** `SH4DER_TAA_WEIGHT_HI` 0.75 is the history weight while the camera is still. Keep the history weight at 0.9 or below. `SH4DER_TAA_CUT_RAD` 0.35: a turn this big in one frame is a cut, and the history is dropped.
**Read more:** [header](../../include/sh4der_taa.h), [effect page](../effects/taa.md). Its layers are drawn through trail.

### Motion blur [trail]

**What it looks like:** when the camera turns, the picture smears into streaks, because the last frame is laid over this one and moved.
**Use it when:** a boost, a stun or a dizzy view needs a speed blur as the camera turns. It follows the camera's turn only; it draws no trails behind moving things.
**Starting settings:** `SH4DER_TRAIL_COPIES` 3 (history copies, 2 or 3) and `SH4DER_TRAIL_SHIFT_MAX` 8 (the longest copy offset, in pixels). `sh4der_trail_setup` returns the 128-byte mask, or NULL when video memory is short; with a NULL mask, `sh4der_trail_draw` and `sh4der_trail_draw_taa` draw nothing.
**Pitfall:** never use it together with [ca](../effects/ca.md): they share one stride register.
**Read more:** [header](../../include/sh4der_trail.h), [effect page](../effects/trail.md).

### Screen overlays [lens]

**What it looks like:** dark corners, moving grain, red wedges at the screen edge that show where a hit came from, and a white flash.
**Use it when:** a horror scene needs dark corners, a cutscene needs grain, or a hit needs a direction marker or a flash.
**Starting settings:** `SH4DER_LENS_VIG_SPOKES` 32 (fewer spokes show a shading error in the corners), `SH4DER_LENS_GRAIN_AMP` 0.06 (about plus or minus 3 %), and the layer depths `SH4DER_LENS_Z_VIG` 430.0 and `SH4DER_LENS_Z_FLASH` 960.0, which keep them under a HUD at 1000.
**Read more:** [header](../../include/sh4der_lens.h), [effect page](../effects/lens.md).

### Screen warp [warp]

**What it looks like:** the picture ripples out from a point, shimmers like heat, wobbles like water, or breaks into large square pixels.
**Use it when:** an explosion needs a shockwave, a fire needs haze, a level is underwater, or a boost needs a radial blur.
**Starting settings:** `SH4DER_WARP_SOURCES` 4 and `SH4DER_WARP_BLUR_COPIES` 4 are the most. `SH4DER_WARP_PIXEL_CELL` 16 divides 320 and 240. `src/sh4der_warp.c` sends the mesh through `pvr_prim` and the pixelate pass by runs: leave those choices as they are.
**Read more:** [header](../../include/sh4der_warp.h), [effect page](../effects/warp.md).

### Heat haze hexagons [hexheat]

**What it looks like:** the far end of a hot view shimmers. It is cut into a honeycomb of small hexagons, and a slow, smooth wave moves a hexagon by up to about 2 pixels at the defaults, most at the road's far line (`SH4DER_HEXHEAT_PEAK` 0.25 of `SH4DER_HEXHEAT_S` 8.0), and by no more than 2.56 pixels (`SH4DER_HEXHEAT_OFFSET_MAX` 0.32 times `SH4DER_HEXHEAT_S` 8.0). No hexagon leaves its place.
**Use it when:** a hot far view by day, such as a road's far end or a desert horizon, needs heat, and a spare part of a render target you already draw can hold it.
**How to use it:** draw the far world a second time into a 256 x 128 band of a render target you already fill, then draw the hexagons so they sample it. The street demo's glue is `demo/pl4nar/src/heat_hex.h`; it draws the effect in a build with `-DPL4NAR_HEAT_HEX`. The street demo also has its own smoother haze, `demo/pl4nar/src/heat.h`, which is not the library's.
**Starting settings:** `SH4DER_HEXHEAT_S` 8.0 (a hexagon's centre to corner, in pixels) and `SH4DER_HEXHEAT_PEAK` 0.25 (the largest offset, as a share of that size; never more than 0.32). `SH4DER_HEXHEAT_WAVE_HEX` 7.0, `SH4DER_HEXHEAT_RISE_HEX` 1.5 and `SH4DER_HEXHEAT_WIND` 0.35 shape the wave. The band is `SH4DER_HEXHEAT_BAND_W` 256 by `SH4DER_HEXHEAT_BAND_H` 128.
**Pitfall:** every layer runs along one line, so the field is stripes, and in a driving game they stand still at one speed. Read "At one driving speed the pattern stands still" in the Pitfalls section of the effect page first. `SH4DER_HEXHEAT_DRIVE` (0.5) sets how much of the camera's travel goes into the scroll.
**Read more:** [header](../../include/sh4der_hexheat.h), [effect page](../effects/hexheat.md).

### Colour fringe [ca]

**What it looks like:** red and blue fringes sit toward the corners of the screen and none in the middle, as a cheap lens makes them.
**Use it when:** a camera or scope needs a colour fringe, or a hit or glitch look is wanted.
**Starting settings:** `SH4DER_CA_SPLIT_PX` 3.0: strength 1 puts red and blue 3 pixels apart in the corner (range 0.25 to 4.00). Use 640 x 480 for the fringe alone, and 320 x 240 when a temporal blend rides on it or video memory is short. `SH4DER_CA_TEXTURES` 2 holds a history for a temporal blend.
**Pitfall:** if there is not enough video memory, setup returns 0 and the effect is off with no error. Read `short_kb`.
**Read more:** [header](../../include/sh4der_ca.h), [effect page](../effects/ca.md).

### Old film wear [film]

**What it looks like:** the brightness swings a little, scratches come and go, dust specks appear, and the picture weaves by a pixel.
**Use it when:** a flashback, a title card or an old newsreel needs the look of worn film.
**Starting settings:** `SH4DER_FILM_FLICKER_MAX` 0.04 and `SH4DER_FILM_RATE_MAX_HZ` 3.0: at most an 8 % brightness swing, peak to peak, at 3 Hz or slower. `SH4DER_FILM_SCRATCH_SLOTS` 3 and `SH4DER_FILM_SPECKS_MAX` 12.
**Read more:** [header](../../include/sh4der_film.h), [effect page](../effects/film.md).

### Tape wobble [timebase]

**What it looks like:** rows of the picture slide sideways by different amounts, with a hook at the top and a jump near the bottom, as a worn tape plays.
**Use it when:** a cutscene, a security monitor or a broken broadcast should look as if it plays from video tape.
**How to use it:** call `sh4der_timebase_field` for each field, then draw the frame texture as bands with `sh4der_ca_channel_rows`. The header's own block lists the starting values for tension, flutter and head switching.
**Credit:** the header is a port of parts of NTSCRT by Finn McKenty (MIT). Keep his notice in the header, and credit NTSCRT in your project ([licence and credit](license-and-credit.md)).
**Read more:** [header](../../include/sh4der_timebase.h), [effect page](../effects/timebase.md).

### Screen filters [visor]

**What it looks like:** the picture turns into green night vision, amber or thermal, with grain, scanlines and a vignette, and it fades in and out.
**Use it when:** goggles, a thermal scope or an old security monitor needs a device's look.
**Starting settings:** `SH4DER_VISOR_FADE_IN_S` 0.25 and `SH4DER_VISOR_FADE_OUT_S` 0.40 (seconds), `SH4DER_VISOR_VIG_R` 280.0 and `SH4DER_VISOR_VIG_FEATHER` 200.0 (the clear disc and its falloff, in pixels).
**Read more:** [header](../../include/sh4der_visor.h), [effect page](../effects/visor.md).

### Fake focus blur [focus]

**What it looks like:** one band, disc or rectangle stays sharp while the rest of the picture goes soft.
**Use it when:** a dialogue close-up or a blurred backdrop needs one part sharp. It reads no depth, so the focus is a fake.
**Starting settings:** `SH4DER_FOCUS_FEATHER` 48.0 (pixels over which the sharp part falls to blur). Shape sizes: `SH4DER_FOCUS_DISC_R` 120.0, `SH4DER_FOCUS_BAND_H` 60.0, `SH4DER_FOCUS_RECT_W` 100.0 and `SH4DER_FOCUS_RECT_H` 80.0. The blur texture is `SH4DER_FOCUS_TEX_W` 128 by `SH4DER_FOCUS_TEX_H` 64, both powers of two.
**Read more:** [header](../../include/sh4der_focus.h), [effect page](../effects/focus.md).

### Focus pull by texture blur [dofmip]

**What it looks like:** textures soften as things get nearer or farther than the focus distance. Flat colours and outlines stay sharp.
**Use it when:** a cutscene or close-up keys a focus distance and you want the blur to follow distance, with no extra pass and no video memory.
**How to use it:** call `sh4der_dofmip_prepare` once a frame, then `sh4der_dofmip_code` for each polygon or object, and put the code in its mip bias. `sh4der_dofmip_combine` joins it with fakeaf's floor code.
**Starting settings:** `SH4DER_DOFMIP_REACH` 1.0, `SH4DER_DOFMIP_CURVE` 1.0 (a straight ramp), and a near and a far strength of 1.0 to 2.0 levels, each at most `SH4DER_DOFMIP_LEVELS_MAX` 2.75.
**Read more:** [header](../../include/sh4der_dofmip.h), [effect page](../effects/dofmip.md).

## Which to pick

- Exposure that follows the scene: look. A still camera that wants smooth edges: taa. A moving camera that wants a blur: trail.
- A hit or a mood: lens (corners, grain, wedges, flash), then film, tape wobble or visor for a device or an age.
- A shockwave, water or fire haze over the whole picture: warp. Heat on a far road: heat haze hexagons.
- One sharp part: fake focus blur. Focus that follows distance on textured surfaces: focus pull by texture blur.
- Each full-screen layer takes drawing time. Pick the one or two that carry the look.

## Pitfalls

- The exposure's eye reads a frame that still carries last frame's gain, and then pulses. Take the gain off the read (`sh4der_frame_degain`).
- A glow or blur with a grey cast, or a pulsing exposure: see [When it looks wrong](looks-wrong.md).

## Try this first

Start with exposure and grade [look]. The full order is in AGENTS.md under "Call order: look"; see also [call orders](call-orders.md).

1. Include `include/sh4der_look.h` and the frame read, `include/sh4der_frame.h` ([frame](../effects/frame.md)). The frame read's Dreamcast part is `src/sh4der_frame.c`.
2. At load, call `sh4der_look_bins`, `sh4der_look_params_default` and `sh4der_look_eye_reset`.
3. Each frame, read the picture on screen on the 80 x 60 grid, count each sample's luma bin with `sh4der_look_luma565`, and take `sh4der_look_log_average`.
4. Call `sh4der_look_eye_step` with that read and the frame time. Put the gain in a grade's exposure, call `sh4der_look_solve`, and draw each layer full screen under the HUD, with depth test always and no depth write.
5. Check it on a console. Walk from a dark room into sun: the picture should brighten and settle within the time `SH4DER_LOOK_LIGHT_S` sets (2.0, to 95 %). If it pulses, the read still carries last frame's gain.

How far each part has been proven is on the [maturity page](../status/maturity.md).

## Related

- [What do you want to make?](what-do-you-want.md)
- [Effect index](../effects/README.md)
- [Recommended limits](../limits/recommended-limits.md)
- [Glossary](../glossary.md)
- [Licence and credit](license-and-credit.md)
- [Demo guide](demo-guide.md)
- [Call orders](call-orders.md)
- [Ghosting with TAA](../guides/horror-night-game.md#ghosting-with-taa)
