---
title: Outside sources (skmp's repositories)
tags: [research, license, pvr]
updated: 2026-12-06
sources: [third_party/skmp, demo/psm/POLLY2_NOTES.md]
---
# Outside sources: skmp's repositories

**What you will learn:** what the three outside repositories in `third_party/skmp` are, what we may do with them, and how their results are tagged here.
**For:** anyone citing PowerVR2 behaviour from these sources, and any agent working near that folder.

`third_party/skmp` holds read-only local copies of three repositories by skmp, a Dreamcast emulator developer. Git ignores the folder (`.gitignore:11`). Nothing in it is part of SH4DER-PVR.

| Repository | Commit read | What it is | Licence |
|---|---|---|---|
| `polly2-rtl` | `53a62f5` | A model of the PowerVR2's CORE (its drawing core) written in SystemVerilog, a hardware description language. It is said to match a console bit for bit. Its spec (`docs/spec/isp.md`, `tsp.md`, `numerics.md`) writes each rule in words and names the console test that pins it. | **No licence file, on purpose:** open source and free to use (the owner). Credit skmp anyway, by the owner's choice. |
| `dreamcast-tests` | `a932980` | Console test programs, and what they found (`README.md`, `TODO.md`, `pvr-tests/`). Their results come from their console(s). | **No licence file, on purpose:** open source and free to use (the owner). Credit skmp anyway, by the owner's choice. |
| `nulldc3` | `4e773df` | A Dreamcast emulator made to aid development, with reference software renderers (`libswirl/rend/refsw2`, `refsw-offline`). | **Mixed:** `LICENSE` is Reicast's BSD 3-clause; `LICENSE-GPL` (GPL v2) and `LICENSE-LGPL` (LGPL 2.1) cover parts of it. |

## The rules

- **Cite, never copy.** Name the file and line. No code, tables or constants from these repositories go into this repository or this wiki. That includes the tables measured for the bump unit.
- **How we cite them.**
  - A rule that polly2-rtl or dreamcast-tests states, with their console test behind it, is cited as their report, from their console and not ours.
  - An emulator's or reference renderer's output is cited as emulator output, and is not console evidence.
  - Only our own console runs count as our results; the outside repositories never do.
- **The refsw3 source was not read.** polly2-rtl transcribes it from nulldc3's `skmp/refsw3` branch. The local nulldc3 copy has `refsw2` only. Every refsw3 rule we cite comes through polly2-rtl's text.

## What they gave us

What they settled for our work, with each rule cited, is in [`demo/psm/POLLY2_NOTES.md`](../../demo/psm/POLLY2_NOTES.md). They cover:

- the exact form of the bump unit (the PVR's per-pixel unit that gives a level from a texel and a light);
- the punch-through test (the per-pixel alpha cut-off);
- the fog index (how a pixel's depth picks an entry in the fog table);
- how depth is stored and compared;
- how the chip packs pixels when it writes them out (the write-out pack);
- the hang that affects non-twiddled bump maps (maps not stored in the chip's interleaved texture order) and happens with bilinear filtering only.

The ledger entries that rest on them say so: [PVR ledger](../hardware/ledger-pvr.md), [Errata](../errata/README.md).

## What we gave them, or could give them

Their docs list render to texture (drawing into video memory and then using what was drawn as a texture) in the 1555 and 4444 pixel formats as untested (`dreamcast-tests/TODO.md:93`). Both are 16 bits a pixel: 1555 has one bit of alpha (the see-through value) and five bits for each colour channel, and 4444 has four bits for each of alpha, red, green and blue. Our own result that the bump unit works as a subtract is recorded in the [PVR ledger](../hardware/ledger-pvr.md).
