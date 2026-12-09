---
title: The SH4ZAM rule
tags: [method, sh4]
updated: 2026-12-06
sources: [AGENTS.md, third_party/kosmaths/README.md, third_party/kosmaths/KERNEL_GUIDE.md, third_party/kosmaths/include/ksma_pvr.h, tools/check_sh4zam.py]
---
# The SH4ZAM rule

**What you will learn:** why all maths goes through SH4ZAM, what to do when SH4ZAM has no call for it, and what counts as slow code.
**For:** anyone writing or changing code in this library, person or agent.

The rule is in [`AGENTS.md`](../../AGENTS.md), "Maths and speed". In plain words: every square root, sine, cosine, reciprocal, dot, cross, matrix and vector step goes through SH4ZAM's `shz_*` calls, never libm or hand-written C.

## Whose code is whose

- **SH4ZAM** is upstream: Falco Girgis's library, MIT licence, at [github.com/gyrovorbis/sh4zam](https://github.com/gyrovorbis/sh4zam). `third_party/sh4zam` is a git submodule, pinned to one commit of its master branch. We never edit its files and never push to it. To take a newer commit, run `git -C third_party/sh4zam pull`, then commit the moved pin in this repository.
- **kosmaths** (`third_party/kosmaths`, names `ksma_*`) is its own repository, a git submodule pinned to one commit, under its own MIT licence (Copyright (c) 2026 Jilted Valkyrie). It is a bridge to SH4ZAM: it follows SH4ZAM's style and calls SH4ZAM. It is not owned by, maintained by, endorsed by or affiliated with Falco Girgis or the SH4ZAM project in any way. Its optional override header puts SH4ZAM's names on our routines at compile time without touching SH4ZAM's files.
- A fix we think SH4ZAM could use is offered to its author, never applied to the checkout.

## How to use it

1. **Use SH4ZAM for every maths step.** On the Dreamcast it uses the SH-4's own instructions:
   - FSRRA: a fast reciprocal square root.
   - FSCA: sine and cosine.
   - FIPR: a four-term dot product.
   - FTRV: a 4 x 4 matrix times a vector.

   On a host the same calls run on SH4ZAM's software back end. There is no plain-C path.
2. **Check SH4ZAM first** before adding anything to `kosmaths`. If SH4ZAM has the call, do not write a replacement.
3. **If SH4ZAM has no call, write a hook.**
   - A thin SH-4 assembly (or inline assembly) kernel in our own file, in SH4ZAM's style and naming (`ksma_`), in `third_party/kosmaths`, never in SH4ZAM's checkout. Call it from C.
   - Beside it, keep a simple version of the same routine written in plain code, and a host test that checks the two agree ([host test first](host-test-first.md)).
   - Do not copy SH4ZAM's files here. Keep Falco Girgis's MIT notice with SH4ZAM.
   - Offer a hook that proves useful to SH4ZAM's author; whether it goes upstream is their call.

Our hooks are listed in `third_party/kosmaths/README.md`. One example is `ksma_pvr_project`, which transforms and projects vertices for the PVR.

## What counts as slow code

- A float divide in a loop where a reciprocal (FSRRA, FIPR, FTRV) does it.
- A libm call per vertex.
- An uncached read in a hot loop.
- A copy that the store queue or DMA can do.

Badly placed buffers are a common cause of slow code. The SH-4's operand cache is 16 KB and direct-mapped, so two arrays a multiple of 16 KB apart fight for the same cache lines and every access misses. Put the second array off by a few KB, or allocate both from one pool.

## Proof is a console number

An assembly kernel is kept only with a gain shown on a real console. An emulator number is not evidence. The console results are in the [SH-4 ledger](../hardware/ledger-sh4.md). A kernel that gives the right bytes but is no faster than the routine it replaces is not kept. How far each part has been proven is on the [maturity page](../features.md).

## Pitfalls

- A `shz_*` call that differs between SH4ZAM versions: read the call-order notes in `AGENTS.md` and [setup](../start-here/setup.md) before relying on a result at an edge, such as an argument past plus or minus 1 for an inverse sine: the 0.11 header says `shz_asinf` clamps it to plus or minus pi/2 rather than returning NaN.
- `shz_powf` is an approximation whose error grows with the power, and `shz_powf(1, p)` is exactly 1 only when `p` is 1. For a whole-number power, use `shz_powif`, which multiplies the power out and is not an approximation.

## Related

- [Host test first](host-test-first.md)
- [Benchmarking](benchmarking.md)
- [SH-4 ledger](../hardware/ledger-sh4.md)
