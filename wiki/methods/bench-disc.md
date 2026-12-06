---
title: "The benchmark disc: four entries and what to read from each"
tags: [method, suite, disc]
updated: 2026-12-06
sources: [AGENTS.md, demo/psm/suite/build.py, wiki/effects/suite.md, wiki/effects/distfade.md, wiki/effects/costsweep.md, wiki/methods/sq-vertex-submit.md, wiki/methods/u16-angles.md, wiki/methods/small-world.md, wiki/methods/static-lights.md]
---
# The benchmark disc: four entries and what to read from each

**What you will learn:** what is on the benchmark disc, what each of its four entries shows, and what to read from each when you run it.
**For:** the owner, running the disc on her console; and whoever files the run in the ledger.

The disc is `out/cdi/psm-suite-bench-latest.cdi`, built from the current suite list by `demo/psm/suite/build.py`. It is one file, replaced at each new build (`AGENTS.md`). `build.py` itself never overwrites an image, so the old file is moved out of `out/cdi` before the new one is built with `--image psm-suite-bench-latest.cdi`. The menu is the suite menu described on the [suite page](../effects/suite.md). The menu groups the entries under Town and Tools.

## Walk the town (Town)

- **What it is:** the small closed town to walk about in, with a fixed sun, baked corner shading (AO) on, and the shadow faded by distance with a 5 m feather. See [small world](small-world.md), [static lights](static-lights.md) and [shadow fade by distance](../effects/distfade.md).
- **Controls:** the stick looks; Y and A walk forward and back; X and B strafe. Start opens the settings panel, where L and R pick the tab and the D-pad and A change a row. The AO row steps off, plain, strong and deep. A+B+X+Y goes back to the menu.
- **What to read:** it is a program to play, with no result pages. Walk the whole town. Do the shadows thin out and stop with distance without a visible edge or a pop? Do the four AO settings read differently, and does "strong" look right? Does the frame feel steady while you turn and walk? Write down what you saw.

## Shadow fade sweep (Tools)

- **What it is:** the shadow layer faded by distance from the camera at several distances, compared with no fade, over three camera moves: 20 m out and back, a full turn, and a 5 m circle. The method is the [cost sweep](../effects/costsweep.md) helper; the fade is [distfade](../effects/distfade.md).
- **Controls:** automatic. A and B turn the result pages, Start on the last page runs it again, A+B+X+Y goes back to the menu.
- **What to read:** the two result pages. For each fade distance and each move, how much graphics chip time the shadow layer itself costs a frame, and which move is the costliest. Compare each setting with the unfaded one. Photograph both pages; the CRC line lets the page be typed back and checked.

## Sender byte check (Tools)

- **What it is:** the scene's ground and models sent through every store-queue vertex sender and through the plain C reference, then the bytes the tile accelerator received are read back from video memory and compared word for word. After that it times the stamp A/B (the sender writing the vertex command itself, or sending the record's own command word). See [store-queue vertex submit](sq-vertex-submit.md).
- **Controls:** automatic, ends on result pages. A and B turn the pages, Start on the last page runs it again, A+B+X+Y goes back to the menu.
- **What to read:** first the byte check: every sender must report no word different from its C reference. A difference means a bug in that sender, and the page gives the first word that differs. Then the stamp timings. Photograph every page.

## 16-bit angles (Tools)

- **What it is:** sine and cosine of one angle, a model's rotation matrix and the camera's view vectors, from 16-bit angles and from float angles, each checked against a double-precision answer. It draws nothing and does not use the PVR. See [16-bit angles](u16-angles.md).
- **Controls:** automatic, ends on result pages. A and B turn the pages, Start on the last page runs it again, A+B+X+Y goes back to the menu.
- **What to read:** the check first, then the times for the three shapes, then the per-frame costs worked out from them. Photograph every page.

## After the run

File each finding in the ledger: a claim, a status, the photo or log it came from, and the test that proves it (see [benchmarking](benchmarking.md)). How far each part has been proven is on the [maturity page](../status/maturity.md).
