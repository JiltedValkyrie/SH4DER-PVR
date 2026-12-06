---
title: Host test first
tags: [method, test]
updated: 2026-12-06
sources: [README.md, AGENTS.md, third_party/kosmaths/KERNEL_GUIDE.md, third_party/kosmaths/README.md, tools/check_sh4zam.py]
---
# Host test first

**What you will learn:** how code is checked on a PC before it reaches a console, and what a host test can and cannot prove.
**For:** anyone changing the library's maths or writing an assembly hook.

A host test builds the code for your PC and runs it there, on SH4ZAM's software back end. It catches wrong answers fast. It cannot tell you how fast the code is, or what the real chip does.

## The builds

| Command | What it runs | Needs |
|---|---|---|
| `make test` | every `test/*_test.c` and `example/blade.c` on the host (`make test-shz` is another name for it) | SH4ZAM in `third_party/sh4zam`, or `SH4ZAM=<checkout>` |
| `make dc SH4ZAM=<checkout>` | builds the Dreamcast library, `build/libsh4der_core.a` | the KallistiOS environment |

`tools/check_sh4zam.py` runs first for both, and fails with the clone line when SH4ZAM is missing. See [setup](../start-here/setup.md).

## Adding an effect

1. A header and a source file.
2. `test/<name>_test.c`: the defaults, bad parameters, and the results the file asserts (`make test` builds each one with `HOST_CC`, Makefile line 32).
3. The Makefile's source, header and test lists.
4. A row in the README's effect table, and a tuning table. A test checks that every tuning macro is in a table with the same value.

## Assembly hooks (the kosmaths layer)

`kosmaths` is its own repository (MIT, see its licence file), a bridge beside SH4ZAM and not part of it. SH4ZAM itself is never edited ([the SH4ZAM rule](sh4zam-rule.md)). The method is in `third_party/kosmaths/KERNEL_GUIDE.md`:

- Each batch routine has three forms: `_c` (plain C on SH4ZAM's public calls, the reference), `_sh4` (the assembly) and the plain name (checks alignment, then dispatches).
- A host test compares against an exact reference in double or integers. A bit-identical routine is compared byte for byte over a large sweep. A routine that is not bit-identical prints how often it differs and shows that every difference is inside the bound.
- The SH-4 assembly also runs instruction by instruction in an interpreter on the host. It stops on an unaligned load or store. It fails a kernel that changes a register it must give back (each job runs twice and the results are compared), and a kernel that allocates a cache line and does not fill it (the other 28 bytes are poisoned, so its compare fails).
- The report per routine says what it does, its alignment, its error bound, whether it is bit-identical, where the gain comes from, what was tried and did not pay, and every claim that could not be checked on the host.

## What a host test cannot prove

- **Speed.** A host cycle number is a model for comparing two routines, not a console time. An assembly kernel is kept only with a gain shown on a console ([the SH4ZAM rule](sh4zam-rule.md)).
- **FIPR and FTRV rounding.** They do not round like IEEE, so a host-against-console check needs a tolerance.
- **The matrix load and the render target.** A console is the only test of these.
- **Hardware faults** an emulator forgives: zero-area triangles, uncompiled headers, unaligned access. See [Send checks](../effects/guard.md).

How far each part has been proven is on the [maturity page](../status/maturity.md).

## Related

- [Benchmarking](benchmarking.md), [the SH4ZAM rule](sh4zam-rule.md), [setup](../start-here/setup.md), [the SH-4 ledger](../hardware/ledger-sh4.md)
