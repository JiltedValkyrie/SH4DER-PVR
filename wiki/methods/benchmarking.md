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

- Only a real Dreamcast counts. A number from an emulator is not evidence (`AGENTS.md`).
- Every number must come from the run that printed it. Write down which console, which run, and which photo or log it came from.
- Keep what the console printed apart from what you worked out from it. Never put a printed number and a calculated one in the same table row.
- A finding goes into the [hardware ledger](../hardware/README.md), or it is not kept (`AGENTS.md`, "Wiki and the hardware ledger"). The labels the ledger uses are in [STRUCTURE.md](../STRUCTURE.md).
- How far each part of the library has been proven is on the [maturity page](../status/maturity.md).

## How to build and run a bench image

1. Open a shell with the KallistiOS environment loaded.
2. Run `python demo/psm/bench/build.py --src <bench source> --tag <new tag>`. The script first builds the program file (ELF) with `kos-cc`, then the disc image with `mkdcdisc`. It downloads nothing.
3. The image is written to `demo/psm/out/cdi/` as `psm-bench-<tag>.cdi`. The script refuses to overwrite an image, so give each build a new tag.
4. Boot the image on the console. Each test runs in its own stage. The [fault catcher](fault-catcher.md) is built to show the current stage on screen if the console hangs, so you can see which test it was in. How far the fault catcher has been shown to work is on the [maturity page](../status/maturity.md).
5. Results go to the serial port and to result pages on screen. The pages come in groups, and you press START to go on. That way you can photograph the finished results before the riskier tests run.
6. Read the numbers from photos of the pages, and note the photo file names.

A bench only writes to RAM, video memory and registers. Nothing survives a power cycle, and every wait has a time limit. Times come from `timer_ns_gettime64` and from the SH-4's cycle counter (see trap 6). The first line of the timer test prints the shortest gap between two timer reads. That gap is how long one call takes, not the timer's step size, so do not read the timer's resolution from it.

## Result pages

A result page is text on the console's screen. The page kit (`include/sh4der_page.h`) draws 64 x 22 characters of small text by default. Setting `PG_BIG 1` switches to KallistiOS's 12 x 24 BIOS font, which fits 42 x 14 characters. The bench that times each part of the console (`demo/psm/bench/bench_h1.c`, which times the processor, memory copies and the graphics chip) draws its own 12 x 24 pages. Three things make a page easier to use:

- A graph shows the shape of the data, so steps and outliers stand out at a glance. A few exact numbers beside it give the values that go into the ledger.
- A CRC-32 checksum sits on the header line at the top of each page, computed over the page's content. If you type a number in from a photo, the checksum tells you whether you typed it correctly. `tools/page_crc.py` checks a typed page.
- QR codes are being tried as an extra on a text page (`include/sh4der_qrpage.h`, a set of 16 codes whose text is known). It is not yet known whether a phone can read one off a television. The text remains the record. `tools/qr_check.py` checks each string a phone reads from the codes against the text that code should hold.

Keep text inside the title-safe area: 64 pixels in from each side and 48 pixels from the top and bottom (`include/sh4der_page.h`).

## Traps that give wrong numbers

1. **Two buffers a multiple of 16 KB apart.** The SH-4's data cache is 16 KB and direct-mapped. That means each address can live in only one cache slot, so two arrays a multiple of 16 KB apart keep evicting each other on every access. The bench then times the cache clash, not your routine. Place copy and transform buffers half a cache apart, or at an offset where they share no slot.
2. **Starting the clock after a DMA has started.** Start the clock before the call that starts the DMA, or you time nothing. Done correctly, it shows that a burst holds the SH-4 for the whole copy.
3. **Polling a status register in a tight loop.** The polling shares the bus with the work you are timing and slows it down. End the wait with an interrupt where you can.
4. **A timer around a whole PVR pass measures the PVR's queue, not the pass.** A sleeping wait (the program is put to sleep until the graphics chip signals that its drawing has finished, and the system wakes it up again) can return some time after the drawing has finished. Report the render time from `pvr_get_stats` and your two waits separately, as the cost table on the [pl4nar](../effects/pl4nar.md) page does (pl4nar is the street demo's reflection effect).
5. **Work inside the timed region that is not the thing you are timing.** A sine, a cosine or a divide per vertex is not part of the cost of sending vertices. Build the data before the timing starts.
6. **Two clocks around the same work that disagree.** KallistiOS's nanosecond clock jumps ahead by a fixed step each time its timer reloads, so any interval that spans a reload reads too long. Time with the cycle counter. When the two clocks disagree, trust the cycle counter. A nanosecond interval is safe only after the reload step has been taken out (`demo/psm/bench/NOTES.md` shows how).

## Rules from the porting starter

The porting starter, `third_party/dc-forerunner`, is a starting project for porting a game to the Dreamcast. Its notes (`DREAMCAST_MAGIC.md` and `docs/PERFORMANCE.md`) give these rules for measuring:

- Measure before you fix. Your first guess about a slow frame is often wrong.
- Before you make a change, state what it will cost in numbers: RAM, video memory, sound RAM and frame time.
- Only a log from a real boot is proof. The emulator reads the disc instantly and does not model fill rate.
- Never print to serial every frame. Print once per load, scene or event, and cap the number of prints.
- Free memory after loading is a check that must pass. Log the largest block of free memory that is in one piece, not just the total free memory.

## Related

- [The SH4ZAM rule](sh4zam-rule.md), [host test first](host-test-first.md), [fault catcher](fault-catcher.md), [the benchmark disc](bench-disc.md)
- [SH-4 ledger](../hardware/ledger-sh4.md), [Bus and DMA ledger](../hardware/ledger-bus-dma.md), [PVR ledger](../hardware/ledger-pvr.md)
