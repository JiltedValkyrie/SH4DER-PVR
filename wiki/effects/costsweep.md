---
title: "Cost sweep [costsweep]: an effect's own PVR time at each setting"
tags: [effect, costsweep, routine, test, benchmark]
updated: 2026-12-06
sources: [include/sh4der_costsweep.h, test/costsweep_test.c, README.md "The costsweep helper"]
---
# Cost sweep [costsweep]: an effect's own PVR time at each setting

**What you will learn:** how to build a console test that finds how much of the graphics chip's time one effect takes, and which of its settings fits a time budget.
**For:** a programmer tuning an effect's setting (a distance, a size, a count) against a budget.

## What it is

The graphics chip (the PVR; see the [glossary](../glossary.md)) reports how long it took to draw the whole screen, but not how much of that was one effect. The cost sweep runs the same camera walk once with the effect off (the reference) and once with each setting. For each frame it takes away the time the reference needed to draw the same frame. What is left is the effect's own part.

**What it looks like:** nothing on screen of its own. At the end it writes two result pages: each setting's frame time and own PVR time on each move, the costliest move, and the largest setting whose cost is at or under the top of the budget (10 ms).

## Why every move is walked twice

Every setting walks every move twice, in two passes called T and P. Pass T keeps frame times and adds no waits of its own. Pass P waits for every render so it can read the chip's times, and its frame times are not kept:

| Pass | What it does |
|---|---|
| **T** | No waits of the test's own. The time from the start of one frame to the start of the next is saved as that frame's time. |
| **P** | The program waits for every render and reads how long it took: the effect's own render, if it has one (`pvr_a_us`; for example a pass that draws into a texture, a render target), and the screen's render (`pvr_b_us`). Its frame times are not kept. |

The effect's own part of a frame is `pvr_a_us + pvr_b_us` less the reference's `pvr_b_us` at the same frame of the same move.

## Try this first

1. Budget: `SH4DER_COSTSWEEP_LO_US` 5000 and `SH4DER_COSTSWEEP_HI_US` 10000 (5 to 10 ms).
2. Make the reference the effect off, everything else on.
3. Freeze everything that moves except the camera, and keep the light still, so every setting draws the same picture apart from the effect.
4. Use the [test camera walk](campath.md) moves, at the same speeds in every setting.

Header: [include/sh4der_costsweep.h](../../include/sh4der_costsweep.h). It is plain C in one header. It allocates no memory and has no clock of its own: you give it the times.

## How to add it

1. Make a table of settings, `sh4der_costsweep_set_t` each: `name` (4 characters or fewer, for the pages), `value` (your number, such as a reach in metres), `flags` (yours), `pick` (1 if the setting may be chosen as the largest setting that fits the budget, 0 for a control: a setting measured only to compare against).
2. Make a table of moves, `sh4der_campath_move_t` (see [campath](campath.md)).
3. At start: `sh4der_costsweep_init(&c, set, nset, ref, move, nmove)`, `ref` the index of the reference setting. It returns 0 for a table too long, a reference out of range, a bad move, or more counted frames than `SH4DER_COSTSWEEP_REF_MAX`. `sh4der_costsweep_total(&c)` tells you how many frames the run takes.
4. Each frame, call `sh4der_costsweep_step(&c, &v)`. It returns 0 when the run is done. Otherwise `v.set` and `v.move` say which setting and move to draw, `v.pose` where the camera stands, `v.wait` whether this is pass P, and `v.counted` whether the frame counts in the results. If you must decide on waiting before you call step, read `sh4der_costsweep_waits(&c)`.
5. Draw the frame with that setting and pose. In pass P, wait for each render and read its time.
6. Fill a `sh4der_costsweep_frame_t` (`frame_us`, `pvr_a_us`, `pvr_b_us`, `verts` the vertices sent, `ta_events` the error events counted by the tile accelerator, the part of the PVR that takes in polygons, and `skip`, 1 when the frame waited for something of its own, such as a texture upload, so it is left out of the frame times) and call `sh4der_costsweep_record(&c, &fr)`.
7. When done: `sh4der_costsweep_report(&c, title, lines, nlines, SH4DER_COSTSWEEP_LO_US, SH4DER_COSTSWEEP_HI_US, pg_say, pg_break)` writes the two pages through the [result page](page.md) calls.
8. To read the result in your own code: `sh4der_costsweep_costliest(&c, set, by_worst)`, `sh4der_costsweep_band(&c, set, by_worst, lo, hi)` (-1 under, 0 inside, 1 over) and `sh4der_costsweep_largest_within(&c, by_worst, hi)` (-1 when no pick setting fits). `by_worst` 1 ranks each move by its worst frame; 0 ranks it by its average frame.

## Settings

| Macro | Value | What it does |
|---|---|---|
| `SH4DER_COSTSWEEP_LO_US` | 5000 | Budget low end, microseconds |
| `SH4DER_COSTSWEEP_HI_US` | 10000 | Budget high end, microseconds |
| `SH4DER_COSTSWEEP_SETS_MAX` | 12 | Most settings in a run |
| `SH4DER_COSTSWEEP_MOVES_MAX` | 4 | Most moves per setting |
| `SH4DER_COSTSWEEP_REF_MAX` | 2048 | Counted frames of all moves together |

## Pitfalls

- Mark a frame that waited for something of its own (a texture upload) with `skip = 1`, or it spoils the frame figures.
- Do not read the frame time in pass P: that pass waits on purpose.
- Every setting must walk the moves at the same speed, or the frames do not line up with the reference.
- The own part is a difference of two readings from two runs of the same frame, so one frame can come out slightly off. Read the means and the worst frame, not one frame.

## See also

- [Test camera walk [campath]](campath.md), [Shadow fade by distance [distfade]](distfade.md), [Result page [page]](page.md), [Benchmarking](../methods/benchmarking.md)
