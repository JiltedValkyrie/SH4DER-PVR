---
title: "Timed run [waitrun]: a live demo that ends on a results page"
tags: [effect, waitrun, suite, test, pages]
updated: 2026-11-29
sources: [include/sh4der_waitrun.h, test/waitrun_test.c, README.md "The waitrun ending", wiki/effects/suite.md, wiki/effects/page.md, wiki/effects/pvrx.md]
---
# Timed run [waitrun]: a live demo that ends on a results page

**What you will learn:** how a demo that otherwise runs for ever gets a fixed-length run that ends in a text page and graphs you can photograph.
**For:** a programmer whose live demo is started from the suite disc's menu and needs a result a person can read.

> **In plain words.** A live demo you can walk around in has no result: you run it, you look at it, and there is nothing to photograph. This adds a timer. The demo runs for 20 seconds, every frame's time is noted, then the screen shows a page of numbers (frames, mean, best, worst) and two graphs. A and B turn the pages; holding A for two seconds on the last page, or pressing A+B+X+Y, goes back to the menu.

## Try this first

1. Settings: `SH4DER_WAITRUN_SECONDS` = 20 and `SH4DER_WAITRUN_SKIP` = 20 frames left out of the figures at the start (include/sh4der_waitrun.h; ADVISED).
2. Once, before the frame loop, when the program was started from the suite's menu (`suite_present()`): `sh4der_waitrun_init(&wr, SH4DER_WAITRUN_SECONDS)`.
3. At the top of every frame: `if (sh4der_waitrun_frame(&wr, timer_us_gettime64())) sh4der_waitrun_show(&wr, "NAME");`. Call it at the same place every frame.
4. A program started from its own disc keeps its live behaviour: do not call it there.
5. Do not use it in a program that draws its own result pages: the pages here shut the PVR down.

Header: [include/sh4der_waitrun.h](../../include/sh4der_waitrun.h). It includes `sh4der_suite.h`, `sh4der_pvrx.h` and `sh4der_page.h`.

## What it does

`sh4der_waitrun_frame` records each frame's time, start to start, in microseconds. When the run's seconds are used up it returns 1, and `sh4der_waitrun_show` shuts the PVR down and shows a text page (frames, mean, best, worst, frames over 20 ms) and two graphs (the mean and the worst frame of each of 64 slices of the run). It does not return to the program: it ends in the suite's page loop.

The run uses the woken wait (see [pvrx](pvrx.md)), one mode. A live scene cannot be replayed from its start for a second mode, so the sleep-against-wake comparison lives in the separate wait test, where the frames are identical.

The statistics are plain C and host tested. The pages are drawn with the [page kit](page.md).

Version: PROTOTYPE, ALPHA v0.1.

## Cost

| Item | Cost | Status |
|---|---|---|
| CPU | one clock read and one store a frame | by the code, not measured |
| RAM | 4 bytes a frame; `SH4DER_WAITRUN_MAX` 1,500 frames (25 s at 60 a second) = 6 KB | computed, not measured on a console |
| VRAM | 0 | |
| The pages | drawn once, after the PVR is shut down | NOT RUN on a console |

## Recommended limits

- 20 seconds and 20 skipped frames: the header's starting values (ADVISED). A run longer than 25 s at 60 frames a second does not fit the table.
- Call it only from the suite's menu.

## Evidence

- The statistics (mean, best, worst, frames over 20 ms, the slices) are checked on a host by `test/waitrun_test.c`.
- The results pages have not run on a console. NOT RUN.

## Test

`test/waitrun_test.c` runs on a host with `make test`. A console run of one demo through the suite menu is the test of the pages.
