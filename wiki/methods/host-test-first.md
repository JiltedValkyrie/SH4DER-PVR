---
title: Host test first
tags: [method, test]
updated: 2026-12-06
sources: [README.md, AGENTS.md, third_party/kosmaths/KERNEL_GUIDE.md, third_party/kosmaths/README.md, tools/check_sh4zam.py]
---
# Host test first

**What you will learn:** how code is checked on a PC before it reaches a console, and what a host test can and cannot prove.
**For:** anyone changing the library's maths or writing an assembly hook (a small piece of SH-4 assembly that the C code calls for one job).

SH4ZAM is the maths library that this project calls for every square root, sine, cosine, dot product and matrix step (see the [glossary](../glossary.md)). A host test builds the code for your PC and runs it there, using SH4ZAM's software back end (a plain-software version of its maths). It catches wrong answers quickly. It cannot tell you how fast the code is, or what the real chip does.

## The builds

| Command | What it runs | Needs |
|---|---|---|
| `make test` | every `test/*_test.c` and `example/blade.c` on the host (`make test-shz` is another name for it) | SH4ZAM in `third_party/sh4zam`, or `SH4ZAM=<checkout>` |
| `make dc SH4ZAM=<checkout>` | builds the Dreamcast library, `build/libsh4der_core.a` | the KallistiOS environment |

`tools/check_sh4zam.py` runs first for both. If SH4ZAM is missing, it fails and prints the clone command. See [setup](../start-here/setup.md).

## Adding an effect

1. Write a header and a source file.
2. Write `test/<name>_test.c`. It checks the default settings, bad parameters, and the results the file promises. `make test` builds each test with `HOST_CC` (Makefile line 32).
3. Add your files to the Makefile's source, header and test lists.
4. Add a row to the README's effect table, and a tuning table. A test checks that every tuning macro appears in a table with the same value.

## Assembly hooks (the kosmaths layer)

`kosmaths` is its own repository (MIT, see its licence file). It is a bridge that sits beside SH4ZAM and is not part of it. SH4ZAM itself is never edited ([the SH4ZAM rule](sh4zam-rule.md)). The method is in `third_party/kosmaths/KERNEL_GUIDE.md`:

- Each batch routine (a routine that works on many values in one call) comes in three forms: `_c` is plain C built on SH4ZAM's public calls, and is the reference. `_sh4` is the assembly. The plain name checks alignment, then picks one of the other two.
- A host test compares the routine against an exact reference computed in double precision or in integers. If the routine gives bit-identical results, it is compared byte for byte over a large sweep. If it is not bit-identical, the test prints how often it differs and shows that every difference stays inside the stated bound.
- The SH-4 assembly also runs in an interpreter on the host, a program on the PC that carries out SH-4 instructions one at a time. The interpreter stops on an unaligned load or store. It fails a kernel that changes a register it must give back (each test of the kernel is run twice, and the two results are compared). It also fails a kernel that claims a cache line and does not fill it. A claim is a `movca.l` store: an SH-4 store that takes over a 32-byte cache line (a block of memory the processor keeps in its fast cache) without reading the memory first. The other 28 bytes are filled with junk, so the compare fails.
- The report for each routine says what it does, its alignment, its error bound, whether it is bit-identical, where the speed gain comes from, what was tried and did not help, and every claim that could not be checked on the host.

## What a host test cannot prove

- **Speed.** A cycle count from the host is a model for comparing two routines. It is not a console time. An assembly kernel is kept only when a console has shown a gain ([the SH4ZAM rule](sh4zam-rule.md)).
- **FIPR and FTRV rounding.** FIPR (a dot product of two vectors of four numbers) and FTRV (a 4 by 4 matrix times a vector) do not round the way IEEE arithmetic does, so a comparison of host against console needs a tolerance.
- **The matrix load and the render target.** The matrix load copies a transform matrix (a 4 by 4 table of numbers that moves and turns things) into the SH-4's matrix registers (XMTRX) before it is used. Only a console can test these.
- **Hardware faults** that an emulator forgives: triangles with zero area, polygon headers that were never compiled, and unaligned access. See [Send checks](../effects/guard.md).

How far each part has been proven is on the [maturity page](../status/maturity.md).

## Related

- [Benchmarking](benchmarking.md), [the SH4ZAM rule](sh4zam-rule.md), [setup](../start-here/setup.md), [the SH-4 ledger](../hardware/ledger-sh4.md)
