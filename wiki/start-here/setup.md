---
title: Setup
tags: [start, build, test]
updated: 2026-11-29
sources: [AGENTS.md "Files", Makefile, tools/check_sh4zam.py]
---
# Setup

**What you will learn:** how to get SH4ZAM, run the host tests and build for the Dreamcast.
**For:** a programmer building the library for the first time.

Work in this order:

1. SH4ZAM.
2. Host tests, which run on SH4ZAM's software back end.
3. The Dreamcast build.
4. A real console.

The reasons are in [Host test first](../methods/host-test-first.md).

## 1. SH4ZAM

**Where SH4ZAM comes from for a Dreamcast build.** Where KallistiOS has the SH4ZAM port installed (kos-ports), use that copy and do not fetch a second one. This tree has no kos-ports installed: `KOS_PORTS` points at a folder that does not exist, so there is no SH4ZAM from KallistiOS here. Until Kang's check of the port lands, use a checkout (below) and point `SH4ZAM=` at it. A checkout is also what the host tests use.

SH4ZAM is not ours: it is Falco Girgis's library (MIT). This repository holds it as a git submodule at `third_party/sh4zam`, pinned to one commit of its master (the library follows SH4ZAM's latest, not a tag; `AGENTS.md`). Clone with `--recurse-submodules`, or fill it after a plain clone. `SH4ZAM=` points the build at another checkout instead:

```
git clone --recurse-submodules <this repository>
# or, after a plain clone:
git submodule update --init
```

- A pinned submodule: never edit its files or its version. Pull to update and commit the moved pin; nothing else.
- `make check-sh4zam` (which runs `tools/check_sh4zam.py`) fails, and prints that line, when the checkout is missing, incomplete or older than 0.10, or has no `shz_opaquef` (which the 0.10.0 tag lacks and 0.11.0 has). The checkout here is v0.11.0-1; the checker's floor is Kang's and Scholar's call and is still 0.10.

## 2. Host tests

```
make test
```

This builds every `test/*_test.c` and `example/blade.c` on the host against SH4ZAM's software back end and runs them. It needs the SH4ZAM from step 1 (`third_party/sh4zam`, or `SH4ZAM=<checkout>`): `make check-sh4zam` runs first and says what is missing. `make test-shz` is another name for the same run.

## What SH4ZAM 0.11.0 changes

**What you will learn here:** what is different for you after SH4ZAM went from 0.10.0 to 0.11.0. This comes from reading SH4ZAM's commit notes and headers and comparing every `shz_*` name this library calls. It is not a console result. The same list, for agents, is in [`AGENTS.md`](../../AGENTS.md), "Call order: SH4ZAM 0.11.0".

- **The version number moves again.** Before, master kept saying 0.10.0 for weeks. 0.11.0 is tagged now, and the checkout here is v0.11.0-1 (commit 60eda9e, 2026-11-29). `make check-sh4zam` reads it as 0.11 and passes.
- **Nothing this library calls was removed or deprecated.** The names that went away are inside SH4ZAM. A few old names for matrix calls now forward to new names, and this library uses none of them.
- **Angles come out closer to the truth.** `shz_asinf` and `shz_acosf` are off by at most 8 millionths of a radian (0.10.0: about 5 thousandths), and an input just past 1 or -1 is clamped, where it used to give "not a number". `shz_atan2f` is off by about 14 millionths (0.10.0: about 10 thousandths). This is the better formula this library offered SH4ZAM; they took it.
- **`shz_fminf` and `shz_fmaxf` no longer call the C library**, and when one input is "not a number" they return the second input.
- **New calls you could use (this library does not call them yet):**
  - rotations by a 16-bit angle, 65536 to a turn (`_u16`), on vectors, matrices and the SH-4's matrix register;
  - billboard matrices, for a sprite that faces the camera;
  - rotating by a direction instead of an angle;
  - `shz_backend_linked()`, which says which back end your linked copy was built with.
- **Before you write your own maths, look it up.** SH4ZAM's documentation site (`sh4zam.com`, start at `llms.txt`, then `cheatsheet.md`) lists every public call. If a call exists, use it.
- **Two places SH4ZAM's own rules and this repository's differ** (the owner's call): SH4ZAM asks for no wrapper layer around its calls, and this library keeps `sh4zam-dce` beside it (it is part of SH4DER-PVR, under this repository's LICENSE); and SH4ZAM asks a KallistiOS build to use the installed port (`-lsh4zam`, no extra include path), where `make dc` passes `-I` for the checkout.
- **The host test on 0.11.0:** on 2026-11-29 `make test` built and ran 72 test programs against 0.11.0's software back end. 71 pass. The timebase test (`test/timebase_test.c`) fails: its normal-random-number step takes the square root of a number that comes out a little below zero, because SH4ZAM's fast logarithm reads ln(1) as +0.04. 0.10.0's software square root hid it by returning the input; 0.11.0's returns "not a number", which then spreads into the field. The header is not changed yet (OPEN), and what the console does with it is NOT RUN.

## 3. The Dreamcast library

```
make dc SH4ZAM=third_party/sh4zam
```

There is no `SH4DOW=` variable: the soft character shadows build from this folder's `src` and `include`.

The demos have their own targets, all listed in [`AGENTS.md`](../../AGENTS.md), "Files":

- `make demo`
- `make ocean`
- `make torchwalk-ab`
- `make pl4nar-demo`

## 4. A real console

- An emulator result is not evidence (see [Benchmarking](../methods/benchmarking.md)).
- Disc images for the shadow research go in `demo/psm/out/cdi`. Never overwrite one: each build gets a new tag.
- How to build for a Dreamcast at all: the toolchain, KOS flags and lessons are in `third_party/dc-forerunner/DREAMCAST_MAGIC.md` (summarised in [Benchmarking](../methods/benchmarking.md)).

## Related

- [What it is](what-it-is.md)
- [The SH4ZAM rule](../methods/sh4zam-rule.md)
