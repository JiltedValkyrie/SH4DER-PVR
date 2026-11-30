---
title: "Cost sweep [costsweep]: an effect's own PVR time at each setting, over the same camera walk"
tags: [effect, costsweep, routine, test, benchmark, prototype]
updated: 2026-11-29
sources: [include/sh4der_costsweep.h, test/costsweep_test.c, README.md "The costsweep helper", README.md "The shadow demo's shadow fade test (route A)", demo/psm/psm_dc.c, AGENTS.md "Files"]
---
# Cost sweep [costsweep]: an effect's own PVR time at each setting, over the same camera walk

**What you will learn:** how a console test can find how much of the graphics chip's time one effect takes, when the effect is drawn mixed into the rest of the picture, and how it picks the setting that fits a budget.
**For:** a programmer tuning an effect's setting (a distance, a size, a count) against a time budget.

> **In plain words.** The graphics chip (the PVR) reports one time for the whole screen. To see what one effect costs, this runs the same camera walk with the effect off and with each setting, and takes the "off" screen time away from each frame. It also times the frames with nothing waiting, and shows which setting stays inside the budget on the hardest part of the walk.

## Try this first

1. The budget: `SH4DER_COSTSWEEP_LO_US` 5000 and `SH4DER_COSTSWEEP_HI_US` 10000 (5 to 10 ms, the owner's for the shadow fade test). ADVISED.
2. Put the reference setting first (the effect off, everything else on). ADVISED.
3. Freeze everything that moves except the camera, and fix the light, so every setting draws the same picture but for the effect. ADVISED.
4. Give every setting the same camera moves at the same speeds ([Test camera walk [campath]](campath.md)). ADVISED.

On a console: NOT RUN, no figures.

Header: [include/sh4der_costsweep.h](../../include/sh4der_costsweep.h).

## What it does

For each setting and each move it runs two passes:

- **Pass T** times each frame from start to start, with no waits of the test's own.
- **Pass P** waits for every render and reads its time: the effect's own render (a render target pass, if it has one) and the screen's.

The effect's own time for a frame is its render plus the screen less the reference's screen at the same frame of the same move. The pages give each setting's frame time and own time on each move (mean and worst), its vertices, and which setting is the largest that keeps the costliest move inside the budget.

Header only, plain C. Version: PROTOTYPE v0.1, host tested (`test/costsweep_test.c`); NOT RUN on a console.

## Cost

| Item | Cost | Status |
|---|---|---|
| RAM | 8,448 B on the host (the figures, 2 B a counted frame of the reference) | as-stated (host `sizeof`) |
| CPU a frame | a few adds and compares | NOT MEASURED. ESTIMATE |
| Pass P | every render waited for: its frame times are not used | by design |

## Tuning

| Macro | Default | Meaning | Status |
|---|---|---|---|
| `SH4DER_COSTSWEEP_LO_US` | 5000 | Budget low end, microseconds | ADVISED (the owner's) |
| `SH4DER_COSTSWEEP_HI_US` | 10000 | Budget high end | ADVISED (the owner's) |
| `SH4DER_COSTSWEEP_SETS_MAX` | 12 | Settings in a run | as-stated |
| `SH4DER_COSTSWEEP_MOVES_MAX` | 4 | Moves a setting | as-stated |
| `SH4DER_COSTSWEEP_REF_MAX` | 2048 | Counted frames of all moves together | as-stated |

## Pitfalls

- A frame that waited for something of its own (a texture upload) must be marked `skip`, or it spoils the frame figures.
- The difference is a difference of two readings from two runs of the same frame: the figures are MEASURED readings, the own time is worked out from them.

## Related

- [Test camera walk [campath]](campath.md), [Shadow fade by distance [distfade]](distfade.md), [Benchmarking](../methods/benchmarking.md), [Result page [page]](page.md)
