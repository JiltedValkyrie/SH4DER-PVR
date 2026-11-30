---
title: "The benchmark disc: four entries and what to read from each"
tags: [method, suite, disc, run, ledger]
updated: 2026-11-29
sources: [demo/psm/suite/suite_bench21.json, demo/psm/suite/build.py, wiki/effects/suite.md, wiki/effects/distfade.md, wiki/effects/costsweep.md, wiki/methods/sq-vertex-submit.md, wiki/methods/u16-angles.md, wiki/methods/small-world.md, wiki/methods/static-lights.md]
---
# The benchmark disc: four entries and what to read from each

**What you will learn:** what is on the current benchmark disc, what each of its four entries shows, and what the owner should read from each one when she runs it.
**For:** the owner, running the disc on her console; and whoever files the run in the ledger.

The disc is one file, `out/cdi/psm-suite-bench-latest.cdi`, and each new build is copied over it. The same build is also kept under its own name, `out/cdi/psm-suite-bench-b27.cdi` (4,413,673 bytes, sha256 `812496b3aefb94756ec3c4c2cde1918271625bb4bea8205d469a58c13282f65e`). It is built from the list `demo/psm/suite/suite_bench21.json` by `demo/psm/suite/build.py`, and the menu is the suite menu described on the [suite page](../effects/suite.md).

**Status: built, NOT RUN on a console.** Nothing on this page is a result. Each entry's card on the menu says "Not measured yet: first console run of this test." A ledger row is written only after a console run, with the photo or log it came from.

## The four entries

The menu groups them under Town and Tools.

### Walk the town (Town)

- **What it is:** the small closed town to walk about in, with a fixed sun, baked corner shading (AO) on, and the shadow faded by distance with a 5 m feather. The town and its settings are described on [small world](small-world.md), [static lights](static-lights.md) and [shadow fade by distance](../effects/distfade.md).
- **Controls:** the stick looks; Y and A walk forward and back; X and B strafe. Start opens the settings panel, where L and R pick the tab and the D-pad and A change a row. The AO row steps off, plain, strong and deep. A+B+X+Y goes back to the menu.
- **What to read:** this is a program to play, with no result pages. Walk the whole town and look at three things. Do the shadows thin out and stop with distance without a visible edge or a pop? Do the four AO settings read differently from each other, and does "strong" look right to you? Does the frame feel steady while you turn and walk? Write down what you saw; a feel is not a measurement, and no figure comes from this entry.

### Shadow fade sweep (Tools)

- **What it is:** the shadow layer faded by distance from the camera, swept from a fade at 8 m up to 30 m and compared with no fade, over three camera moves: 20 m out and back, a full turn, and a 5 m circle. The reference is the same scene with the map pass and no layer. The method is the [cost sweep](../effects/costsweep.md) helper; the fade is [distfade](../effects/distfade.md).
- **Controls:** automatic, about 6 to 7 minutes. A and B turn the result pages, Start on the last page runs it again, A+B+X+Y goes back to the menu.
- **What to read:** the two result pages. For each fade distance and each move, how much graphics chip time the shadow layer itself costs a frame, and which move is the costliest. Compare each setting with the unfaded one, and with the band the helper reports (5,000 to 10,000 microseconds). The question it answers is what the fade saves on the PVR and which distance is the cheapest that still looks right. Photograph both pages; the CRC line lets the page be typed back and checked. **Ran once (2026-11-30, one console):** the fade saved at most 1.2 ms of PVR time and no frame time; D8 to D15 keep the worst frame within 10 ms; D30 and above equal no cut. The TA error events read 1,460 in every row including the unfaded one, which is not explained yet (PVR-212 to PVR-215).

### Sender byte check (Tools)

- **What it is:** the scene's ground and models sent once through every store-queue vertex sender and once through the plain C reference, then the bytes the tile accelerator received are read back from video memory and compared word for word. After that it times the stamp A/B (the sender writing the vertex command itself, or sending the record's own command word) on a cold set, a warm set and a tall-triangle set. The senders are described on [store-queue vertex submit](sq-vertex-submit.md).
- **Controls:** automatic, ends on result pages. A and B turn the pages, Start on the last page runs it again, A+B+X+Y goes back to the menu.
- **What to read:** first the byte check: every sender must report no word different from its C reference. Any difference is a bug in that sender and the page says which. Then the timings: does the stamp cost anything on the cold, the warm and the tall set? The stamp stays off by default until this run says it costs nothing. Photograph every page.

### 16-bit angles (Tools)

- **What it is:** the time of sine and cosine of one angle, of a model's rotation matrix and of the camera's view vectors, from 16-bit angles (65,536 to a turn) and from float angles, each checked against a double-precision answer. It draws nothing and does not use the PVR. The method is on [16-bit angles](u16-angles.md).
- **Controls:** automatic, ends on result pages. A and B turn the pages, Start on the last page runs it again, A+B+X+Y goes back to the menu.
- **What to read:** the check first (each form's answer against the double-precision one), then the times for the three shapes, then the per-frame costs worked out from them (those are DERIVED, not measured). The question is whether a rotation from a 16-bit angle is faster than from a float one at the size the town really runs. Photograph every page. **Ran once (2026-11-30, one console):** every form passes the check; u16 is faster only in SH4ZAM's `yxz` matrix call (about 14 %) and slower in the town's own code; a frame's rotations cost about 2 us. See SH4-087 to SH4-091.

## After the run

- Each finding goes in the ledger in the usual form: a claim, a status (MEASURED with the date and the number of consoles), the photo or log, and the test that proves it. A figure the pages print is MEASURED for that run on that console; any figure worked out from them is DERIVED.
- Then the wiki pages named above get their tables, and the header of the thing measured gets its pointer to the page.
- Until then, every one of these four is NOT RUN.
