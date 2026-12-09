---
title: "The benchmark disc: four entries and what to read from each"
tags: [method, suite, disc]
updated: 2026-12-06
sources: [AGENTS.md, demo/psm/suite/build.py, wiki/effects/suite.md, wiki/effects/distfade.md, wiki/effects/costsweep.md, wiki/methods/sq-vertex-submit.md, wiki/methods/u16-angles.md, wiki/methods/small-world.md, wiki/methods/static-lights.md]
---
# The benchmark disc: four entries and what to read from each

**What you will learn:** what is on the benchmark disc, what each of its four entries shows, and what to read from each when you run it.
**For:** whoever runs the disc on a console, and whoever files the results in the hardware ledger (the project's record of facts measured on a real console).

The disc is the file `out/cdi/psm-suite-bench-latest.cdi`. It is built from the current suite list by `demo/psm/suite/build.py`, and each new build replaces it. `build.py` never overwrites an image itself, so move the old file out of `out/cdi` first, then build with `--image psm-suite-bench-latest.cdi`. The menu is the suite menu described on the [suite page](../effects/suite.md). It groups the four entries under Town and Tools.

## Walk the town (Town)

- **What it is:** a small closed town you walk around in. The sun is fixed, the baked corner shading (ambient occlusion, "AO") is on, and shadows fade out with distance over a 5 m feather (the last 5 m before the shadow's reach, the distance where it ends). See [small world](small-world.md), [static lights](static-lights.md) and [shadow fade by distance](../effects/distfade.md).
- **Controls:**

| Button | What it does |
|---|---|
| Stick | Look around |
| Y and A | Walk forward and back |
| X and B | Step left and right |
| Start | Open and close the settings panel |
| L and R (in the panel) | Pick the tab |
| D-pad and A (in the panel) | Change a row |
| Start held for 2 seconds | Go back to the menu |

  The AO row steps through off, plain, strong and deep.
- **What to read:** this is a program to play, and it has no result pages. Walk the whole town and ask yourself:
  1. Do the shadows thin out with distance and stop without a visible edge or a pop?
  2. Do the four AO settings look different, and does "strong" look right?
  3. Does the frame rate feel steady while you turn and walk?

  Write down what you saw.

## Shadow fade sweep (Tools)

- **What it is:** the shadow layer faded by distance from the camera, tried at several distances and compared with no fade. It runs over three camera moves: 20 m out and back, a full turn, and a circle with a 5 m radius. The method is the [cost sweep](../effects/costsweep.md) helper, a routine that runs the scene under each setting and camera move and works out how much graphics chip time the effect takes in each frame, compared with a reference setting that has the effect off. The fade is [distfade](../effects/distfade.md).
- **Controls:** it runs by itself. A and B turn the result pages, Start on the last page runs it again, and A held for two seconds on the last page goes back to the menu.
- **What to read:** the two result pages. For each fade distance and each camera move, they show how much graphics chip time the shadow layer itself costs per frame, and which move costs the most. Compare each setting with the unfaded one. Photograph both pages. The CRC line on each page lets you type the page back in and check it.

## Sender byte check (Tools)

- **What it is:** the scene's ground and models are sent through every store-queue vertex sender and through the plain-code version of the same sender. The bytes the tile accelerator received are then read back from video memory and compared word for word. After that it times the "stamp" option, which has two settings: the sender writes the vertex command itself, or it sends the command word stored in the record. See [store-queue vertex submit](sq-vertex-submit.md).
- **Controls:** it runs by itself and ends on result pages. A and B turn the pages, Start on the last page runs it again, and A held for two seconds on the last page goes back to the menu.
- **What to read:**
  1. The byte check first. Every sender must report that no word differs from the bytes its plain-code version gave. A difference means a bug in that sender, and the page shows the first word that differs.
  2. Then the stamp timings.

  Photograph every page.

## 16-bit angles (Tools)

- **What it is:** it computes the sine and cosine of one angle, a model's rotation matrix, and the camera's view vectors, once from 16-bit angles and once from float angles. Each result is checked against a double-precision answer. It draws nothing and does not use the PVR. See [16-bit angles](u16-angles.md).
- **Controls:** it runs by itself and ends on result pages. A and B turn the pages, Start on the last page runs it again, and A held for two seconds on the last page goes back to the menu.
- **What to read:** the accuracy check first, then the times for the three shapes (one angle, a model's matrix, the camera's vectors), then the per-frame costs worked out from those times. Photograph every page.

## After the run

File each finding in the hardware ledger. Each entry has a claim, a status, the photo or log it came from, and the test that proves it (see [benchmarking](benchmarking.md)). How far each part has been proven is on the [maturity page](../features.md).
