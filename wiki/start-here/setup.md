---
title: Setup
tags: [start, build, test]
updated: 2026-12-14
sources: [AGENTS.md, Makefile, tools/check_sh4zam.py]
---
# Setup

**What you will learn:** how to get SH4ZAM, run the tests on your computer and build for the Dreamcast.
**For:** a programmer building the library for the first time.

Work in this order:

1. Get SH4ZAM.
2. Run the tests on your computer. They use SH4ZAM's software back end.
3. Build the Dreamcast library.
4. Try it on a real console.

The reasons for this order are in [Host test first](../methods/host-test-first.md).

On Windows, run these steps in an MSYS2 MINGW64 shell. [Host build shells](../methods/host-build-shells.md) says why and how to set it up.

## 1. Get SH4ZAM

SH4ZAM is a separate library by Falco Girgis (MIT). This repository holds it as a git submodule at `third_party/sh4zam`, pinned to one commit. Clone with the submodules, or fill the folder after a plain clone:

```
git clone --recurse-submodules <this repository>
# or, after a plain clone:
git submodule update --init
```

- To use another checkout, point the build at it with `SH4ZAM=<folder>`.
- If your KallistiOS has the SH4ZAM port installed (kos-ports), use that copy for a Dreamcast build and do not fetch a second one.
- Never edit the files of `third_party/sh4zam`, and never push to it. To take a newer commit, run `git -C third_party/sh4zam pull`, then commit the moved pin in this repository.
- `make check-sh4zam` runs `tools/check_sh4zam.py`. It fails, and says why, when the checkout is missing, incomplete or too old.

## 2. Run the tests on your computer

```
make test
```

This builds every test and runs it against SH4ZAM's software back end. `make check-sh4zam` runs first and says what is missing. `make test-shz` is another name for the same run.

## 3. Build the Dreamcast library

```
make dc SH4ZAM=third_party/sh4zam
```

On Windows, put `/mingw64/bin` on the PATH before KallistiOS's `environ.sh` is loaded, in the same MINGW64 shell ([Host build shells](../methods/host-build-shells.md) has the check).

The soft character shadows build from this folder's `src` and `include`; there is no separate variable for them.

The demos have their own targets:

- `make demo`
- `make ocean`
- `make torchwalk-ab`
- `make pl4nar-demo`

They are listed in [`AGENTS.md`](../../AGENTS.md), "Files". [Your first hour](first-hour.md) walks through the first builds.

## 4. Try it on a real console

- Test on a real console. An emulator shows the picture but not the speed of the console (see [Benchmarking](../methods/benchmarking.md)).
- Put each disc image you build in `out/cdi` at the top of the repository (the Makefile's `CDI_DIR`), and never overwrite one.
- For the toolchain, the KOS flags and the lessons of building for a Dreamcast at all, read `third_party/dc-forerunner/DREAMCAST_MAGIC.md`.
- To leave a program on the console without a power cycle, hold A, B, X, Y and Start together. A program gets this by including `sh4der_reset.h` and calling `sh4der_reset_install()` once at the top of `main`; every program in this repository does. The console goes back to dcload-ip. See [reset buttons](../effects/reset.md).

## Rules for every code change

These apply to the library and to every game or demo that uses it. The KallistiOS calls they replace are general-purpose and slow on the SH-4. SH4ZAM, SH4DER-PVR and KOSMOS Maths exist to do the same jobs fast.

### Five checks on every change

Every code change gets all five checks before it is reviewed or committed:

| Check | What it looks for |
| --- | --- |
| SH4ZAM | Every maths step and RAM copy goes through `shz_` calls, never `<math.h>` |
| SH4DER-PVR | Video memory transfers, scene waits and clears go through the library's calls |
| KOSMOS Maths | Anything SH4ZAM lacks comes from a `ksma_` routine, such as `ksma_sqsend` |
| Speed | No float divide, libm call, `printf` or `snprintf` in a frame; anything fixed is worked out at load time |
| Readability | Lines up to 100 characters, one statement and one struct field per line, named constants, small functions with clear names |

When a game first takes up the library, sweep the whole game with these checks straight away, not file by file as they are touched.

### Never memcpy or memset

`memcpy`, `memmove` and `memset` are never used. Use the SH4DER-PVR routine for the job. Where none fits, use the SH4ZAM one:

| Job | Use |
| --- | --- |
| Copy between RAM and video memory, either way | SH4DER-PVR's PVR DMA (`sh4der_pvrx_txr_upload`, `sh4der_pvrx_vram_download_start`) or the DMA queue |
| Fill a texture in video memory | `sh4der_pvrx_txr_clear`, which fills through the store queues at setup or between scenes. A fill moves no data, so it is the one write into video memory that does not go by PVR DMA. It refuses while a PVR DMA transfer runs; with the DMA queue on, call `sh4der_dmaq_wait` first |
| Copy in RAM | `shz_memcpy`, or `shz_memcpy2`, `4`, `8` or `32` when the alignment is known |
| Fill RAM | `shz_memset8` or `shz_memset2_16` |

### Never pvr_prim

`pvr_prim` sends one vertex or header at a time through KallistiOS and is far too slow, so the library never calls it. Send everything this way:

1. Build the geometry as triangle strips, not separate triangles.
2. Pack the vertices once per update, not per frame.
3. Inside the list, call `ksma_sqsend_begin`, send each polygon header with `ksma_sqsend_hdr` and its strips with the `ksma_sqsend` strip senders, then call `ksma_sqsend_end` (KOSMOS Maths, `ksma_sqsend.h`, gives the full call order).
4. Check a compiled header once, when it is compiled, not every time it is sent.

### Moving textures with the DMA queue

Textures that move while the game runs go through the DMA queue (`sh4der_dmaq.h`):

- On the PVR's channel, pause the queue with `sh4der_dmaq_pause` before every disc read, and resume it with `sh4der_dmaq_resume` once the read has finished. A copy beside a disc read can hang the read.
- Where the queue can't be paused around a disc read, run it on channel 3. Its default budget (`SH4DER_DMAQ_CH3_BUDGET`, 32 KB in each gap between scenes) keeps each frame's copying inside 16.67 ms.

## Pitfalls

- **The build says SH4ZAM is missing.** The submodule folder is empty. Run `git submodule update --init`.
- **Nothing builds for the Dreamcast.** KallistiOS's environment must be loaded first.

## Related

- [What it is](what-it-is.md)
- [The SH4ZAM rule](../methods/sh4zam-rule.md)
- [Call orders](call-orders.md)
- [Maturity page](../features.md): how far each part has been proven.
