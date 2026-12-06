---
title: The hardware ledger
tags: [hardware, ledger]
updated: 2026-12-06
sources: [AGENTS.md "Wiki and the hardware ledger", wiki/STRUCTURE.md]
---
# The hardware ledger

**What you will learn:** where each hardware fact is kept, how to read a ledger row, and how to add one after a console run.
**For:** anyone who needs a number about the Dreamcast, and any agent that has just run something on a console.

The ledger is the project's record of what the Dreamcast actually does. **A console result that is not written in the ledger is not kept** (`AGENTS.md`, "Wiki and the hardware ledger").

## The pages

The ledger is split into five pages, one for each part of the console. Every row's ID starts with the prefix of the page it lives on.

| Page | Prefix | What it holds |
|---|---|---|
| [PVR](ledger-pvr.md) | PVR- (and OBS- for owner-observed runs with no figures) | Fill and render time, render to texture, tricks for comparing values per pixel, punch-through, textures, coverage; the owner's observed runs |
| [SH-4](ledger-sh4.md) | SH4- | Clock, cache, maths units, transforms, copies, reading video memory |
| [Buses and DMA](ledger-bus-dma.md) | BUS- | Sending polygons to the TA, uploads, PVR-DMA, the DMAC (the DMA controller), the G2 bus |
| [AICA](ledger-aica.md) | AICA- | The sound chip's ARM7DI processor, sound RAM, and G2 DMA to and from it |
| [Video memory and the frame](ledger-video.md) | VID- | Frame and target sizes, reading the frame back, faults that show up only on real hardware |

## Reading a row

Each ledger row has these columns:

| Column | Meaning |
|---|---|
| ID | A fixed name for the row. A number is never reused, even when a row is withdrawn. |
| Claim | One fact, written in one or two plain sentences. |
| Status | MEASURED, FACT, REPORTED, OBSERVED, ESTIMATE, DISPUTED or OPEN (the legend is in [STRUCTURE.md](../STRUCTURE.md)). |
| Evidence | The run, its date and the number of consoles; or the section of the document it comes from. |
| Source | The file and line where the number is written up. |
| Test | The program that proves the claim, or the test that would prove it. |
| Used by | The pages and code that depend on the row. |

Four rules matter most:

- **Measured and estimated numbers are never mixed in one row.** A figure calculated from a measured number gets its own ESTIMATE row.
- **An emulator's number is never MEASURED.** It is REPORTED, with the note "emulator, not evidence".
- **An OBSERVED row has no figures.** The owner saw the run on a console, but no number was recorded. So no limit may rest on the row, and no label may be raised on the strength of it.
- **A withdrawn reading stays in the ledger,** marked as withdrawn, together with what replaced it. For example, SH4-021 keeps the transform figure from the chip bench [h1] and says why it was wrong: it measured how the buffers were placed in memory, not the routine.

## How much we have

Each MEASURED row names the run it came from in its Evidence column. The date of that run and the number of consoles it was measured on are written either in the row itself or in the list of runs at the top of the row's ledger page, so read those before you rely on a number. A number measured only once has no spread (a range between repeated readings) yet, and a row says so when its run was repeated.

## Adding a row after a console run

Do these steps in order:

1. Photograph every result page, and note the photo file names. The photos go in `logs/` (see [benchmarking](../methods/benchmarking.md)).
2. Write the run up in the spike's own notes file. Keep "what the console printed" apart from "what I read into it".
3. Add one ledger row for each finding. A row gives the claim, its status with the date and the number of consoles, the photo or log it came from, and the test that proves it.
4. If the number changes a limit, update the [recommended limits](../limits/recommended-limits.md).
5. If the number disagrees with a document or with an earlier row, add an entry to the [errata](../errata/README.md), and mark the old row.
6. If the run raises a question, add it to the [open questions](../open-questions.md).
