---
title: Setup
tags: [start, build, test]
updated: 2026-12-06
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

## Pitfalls

- **The build says SH4ZAM is missing.** The submodule folder is empty. Run `git submodule update --init`.
- **Nothing builds for the Dreamcast.** KallistiOS's environment must be loaded first.

## Related

- [What it is](what-it-is.md)
- [The SH4ZAM rule](../methods/sh4zam-rule.md)
- [Call orders](call-orders.md)
- [Maturity page](../status/maturity.md): how far each part has been proven.
