---
title: "Benchmarking on a real console [bench]"
tags: [method, bench]
updated: 2026-12-06
sources: [demo/psm/bench/bench_h1.c, demo/psm/bench/build.py, demo/psm/bench/NOTES.md, include/sh4der_page.h, include/sh4der_qrpage.h, include/sh4der_fault.h, AGENTS.md, third_party/dc-forerunner/DREAMCAST_MAGIC.md, third_party/dc-forerunner/docs/PERFORMANCE.md]
---
# Benchmarking on a real console [bench]

**What you will learn:** how this project times code on a real Dreamcast, what counts as evidence, and the traps that give wrong numbers.
**For:** anyone timing code or hardware for this library, person or agent. Read it before you build a bench image.

A bench is a small program that runs on a console, times one thing and prints the result on screen. This page says how to build one and how to avoid fooling yourself.

## What counts as evidence

- Only a real Dreamcast counts. An emulator number is not evidence (`AGENTS.md`).
- Every number comes from the run that printed it. Say which console, which run and which photo or log it came from.
- Keep what the console printed apart from what you read into it. Never mix measured and worked-out numbers in one row.
- A finding goes into the [hardware ledger](../hardware/README.md), or it is not kept (`AGENTS.md`, "Wiki and the hardware ledger"). The labels are in [STRUCTURE.md](../STRUCTURE.md).
- How far each part has been proven is on the [maturity page](../status/maturity.md).

## How to build and run a bench image

1. Open a shell with the KallistiOS environment sourced.
2. Run `python demo/psm/bench/build.py --src <bench source> --tag <new tag>`. Step one makes the ELF (kos-cc), step two the disc image (mkdcdisc). The script fetches nothing.
3. The image lands in `demo/psm/out/cdi/` as `psm-bench-<tag>.cdi`. The script refuses to overwrite an image, so use a new tag each time.
4. Boot it on the console. Each test runs in its own stage, and the [fault catcher](fault-catcher.md) shows that stage on its screen, so a hang can name the test it was in (for how far this has been shown, see the [maturity page](../status/maturity.md)).
5. Results go to serial and to result pages on screen. The pages come in groups, with START to go on, so finished work can be photographed before the riskier tests run.
6. Read the numbers from photos of the pages. Note the photo file names.

A bench writes only RAM, video memory and registers. Nothing outlives a power cycle, and every wait has a limit. Times come from `timer_ns_gettime64` and from the SH-4's cycle counter (see trap 6). The timer test's first line prints the least gap between two timer reads; that is a call's period, not the timer's step, so do not read the resolution from it.

## Result pages

A result page is text on the console's screen. The page kit (`include/sh4der_page.h`) draws 64 x 22 characters of small text by default; `PG_BIG 1` gives KallistiOS's 12 x 24 BIOS font (42 x 14). The chip bench (`demo/psm/bench/bench_h1.c`) draws its own 12 x 24 pages. Three things make a page easier to use:

- A graph carries the shape (steps and outliers at a glance). A few exact numbers beside it carry the values that go into the ledger.
- A CRC-32 on the header line at the top of each page, over the page's content, so a number typed in from a photo can be checked. `tools/page_crc.py` checks a typed page.
- QR codes are being tested as a possible extra on a text page (`include/sh4der_qrpage.h`); whether a phone can read one off a television is not yet known. The text stays the record, and `tools/qr_check.py` checks the decoded strings of that test set.

The page kit is `include/sh4der_page.h`. Keep text inside the title-safe area: 64 pixels in from each side and 48 from the top and bottom (`include/sh4der_page.h`).

## Traps that give wrong numbers

1. **Two buffers a multiple of 16 KB apart.** The SH-4's data cache is 16 KB and direct-mapped, so two arrays a multiple of 16 KB apart fight for the same cache entries on every access. The bench then times the placing, not the routine. Put copy and transform buffers half a cache apart, or at an offset that shares no entry.
2. **Starting the clock after a DMA starts.** Start the clock before the start call, or you time nothing. Done right, it shows that a burst holds the SH-4 for the whole copy.
3. **Polling a status register in a tight loop.** It shares the bus with what you are timing and slows it. End the wait by its interrupt where you can.
4. **A timer round a whole PVR pass reads the PVR's queue, not the pass.** A sleeping wait in KallistiOS can return some time after the render has finished (AGENTS.md, "Waiting for the PVR"). Report the render time from `pvr_get_stats` and your two waits apart (`AGENTS.md`, pl4nar cost table).
5. **Work inside the timed region that is not the thing timed.** A sine, a cosine or a divide per vertex is not a send cost. Build the data outside the timing.
6. **Two clocks round the same work that disagree.** KallistiOS's nanosecond clock jumps ahead by a fixed step each time its timer reloads, so any interval that spans a reload reads too long. Time with the cycle counter. When two clocks disagree, trust the cycle counter; an ns interval is safe only with the reload step taken out (see the ray bench notes in `demo/psm/bench/NOTES.md`).

## Rules from the porting starter

`third_party/dc-forerunner` (`DREAMCAST_MAGIC.md`, `docs/PERFORMANCE.md`) gives these rules for measuring:

- Measure before you fix. The first guess about a slow frame is often wrong.
- State every change's cost in numbers first: RAM, video memory and sound RAM, and frame time.
- Only a log from a real boot is proof. The emulator reads the disc instantly and does not model fill rate.
- Never print to serial every frame. Print once per load, scene or event, with a cap.
- Free memory after load is a gate. Log the largest contiguous free block, not just the total.

## Related

- [The SH4ZAM rule](sh4zam-rule.md), [host test first](host-test-first.md), [fault catcher](fault-catcher.md), [the benchmark disc](bench-disc.md)
- [SH-4 ledger](../hardware/ledger-sh4.md), [Bus and DMA ledger](../hardware/ledger-bus-dma.md), [PVR ledger](../hardware/ledger-pvr.md)
