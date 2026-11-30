---
title: Exposure and grade [look]
tags: [effect, look, post]
updated: 2026-11-29
sources: [include/sh4der_look.h, README.md "The look effect", README.md "Recommended settings", AGENTS.md "Call order: look"]
---
# Exposure and grade [look]

**What you will learn:** how the look effect adapts exposure, grades the picture and adds fog glare, and what each part costs.
**For:** a programmer who wants auto exposure and a colour grade over the whole screen.

> **In plain words.** The eye makes the picture brighter in a dark place and dimmer in a bright one, the way your own eyes adjust when you walk out into sunshine. The grade, a straight-line change to each colour, gives the whole picture one mood, and glare makes fog glow near a bright light. Use it when a scene swings between dark and light, or when the whole screen needs a colour mood. It reads a grid of samples from the [frame read](frame.md) and draws a few full-screen layers over the picture.

## Try this first

Make the picture adjust its brightness to the scene, with a light colour grade.

1. At load, call `sh4der_look_params_default(&p)` (`include/sh4der_look.h:183`). It fills the shipped eye: `SH4DER_LOOK_LIGHT_S` = 2.0 s into light and `SH4DER_LOOK_DARK_S` = 6.0 s into dark (`include/sh4der_look.h:87-88`, ADVISED).
2. Set the eye to strength 0.25, as the header's "Recommended settings" say: `p.transient` = `SH4DER_LOOK_TRANSIENT` x 0.25 = 0.125; `p.open` = `SH4DER_LOOK_OPEN` x 0.25 = 0.075; `p.gain_hi` = 1 + (`SH4DER_LOOK_GAIN_HI` - 1) x 0.25 = 1.125; `p.gain_lo` = 1 - (1 - `SH4DER_LOOK_GAIN_LO`) x 0.25 = 0.9375 (`include/sh4der_look.h:45-51`, ADVISED; the four results are arithmetic on those lines). Keep `gain_hi` at 2.0 or less and `gain_lo` at 0.4 or more, or RGB565 bands show (`include/sh4der_look.h:52-53`, ADVISED).
3. Each frame, call `sh4der_look_eye_step(&e, &p, read_ln, dt)` (`include/sh4der_look.h:194`), where `read_ln` is the frame read's log-average (`sh4der_look_log_average`, `include/sh4der_look.h:169`). Skip the step while a flashlight is lit (`include/sh4der_look.h:55-56`, ADVISED).
4. Pass the grade to `sh4der_look_solve` (`include/sh4der_look.h:214`), which gives at most `SH4DER_LOOK_LAYERS` = 6 layers (`include/sh4der_look.h:91`, ADVISED). Draw each layer full screen, under the HUD (the on-screen display), with depth always and no depth write (`README.md:431`, ADVISED).

Run on a console by the owner in Demo disc (her test; no measured numbers recorded yet). The page: "None of it is measured on a console."

Header: [include/sh4der_look.h](../../include/sh4der_look.h). Call order: [Call order](#call-order).

## What it does

Maths only, in a header (README:386-394; look.h:8-60):

- an **eye** that adapts to the frame's brightness: fast into light, slow into dark;
- a **grade**, a straight line per colour channel, turned into at most 6 full-screen layers;
- **fog glare**, which bends a copy of the client's fog colour and table.

The client reads the pixels, draws the quads and loads the fog. The read uses [Frame read](frame.md).

Version: v0.50, runs on screen on the demo disc (look.h:36).

## Call order

The full steps are in `AGENTS.md` "Call order: look" and README:396-410:

1. At load: `sh4der_look_bins`, `sh4der_look_params_default`, `sh4der_look_eye_reset`.
2. Each frame: read the frame on the grid, count `sh4der_look_luma565` bins, take `sh4der_look_log_average`.
3. `sh4der_look_eye_step` gives the gain. Put it in a grade, call `sh4der_look_solve`, and draw each layer full screen under the HUD.
4. Glare: `sh4der_look_glare` on a copy of the fog colour and table, then load them.

## Cost

As-stated (README:431). None of it is measured on a console.

| Item | Cost |
|---|---|
| The read | 4,800 uncached 16-bit loads and a 64-bin count a frame |
| The eye | one log and one exp series a frame |
| The grade | 0 to 6 full-screen quads of 4 vertices, no texture |
| VRAM | 0 |

The read goes through uncached video memory. The h2 bench measured a 16-bit loop from uncached video memory at 3.7 MB/s (MEASURED, one console, 2026-11-25, demo/psm/bench/NOTES.md h2). See the [bus and DMA ledger](../hardware/ledger-bus-dma.md). The read's own time on a console is not measured.

## Recommended limits

- At most 6 layers (README:429).
- Keep the gain between 0.4 and 2.0, because RGB565 bands past that (README:1219; look.h:45-58). `GAIN_HI` defaults to 1.5 (README:424).
- The "Recommended settings" (README:1213-1226; look.h:45-58) were found by eye by the author. They are not measured on hardware.

## Tuning

See `README.md` "Look tuning" (README:412-429) and "Recommended settings" (README:1213-1226).

## Pitfalls

- The log and exp are short series on both paths. SH4ZAM's fast forms read log(1) as 0.040 and exp(-0.012) as 0.963, which gives a grey cast and a drift (README:415). Those two values are a host run of SH4ZAM's software path, 2026-11-10, not a console figure (`include/sh4der_look.h`, lines 137 to 138).
- Hold the eye while a flashlight is lit (look.h:45-58).
- Hand the step a read with the gain taken off, or the eye chases itself (look.h:45-58). [Frame read](frame.md) takes it off.
- Draw the layers under the HUD, depth always, no depth write (README:410).

## Open

- The time of the 80 × 60 frame read on a console.

## Related

- [Frame read](frame.md), [Screen bloom](glow.md), [Screen spotlight](torch.md), [Screen filters](visor.md)
- [Bus and DMA ledger](../hardware/ledger-bus-dma.md)
