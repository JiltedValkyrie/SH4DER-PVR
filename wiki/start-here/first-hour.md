---
title: "Your first hour: build, run one effect, see it"
tags: [start, learning]
updated: 2026-12-06
sources: [Makefile, README.md, AGENTS.md, wiki/start-here/setup.md, wiki/methods/host-test-first.md, wiki/methods/benchmarking.md, demo/cloudvolume.c, demo/ocean.c]
---
# Your first hour: build, run one effect, see it

**What you will learn:** how to run the library's tests on your computer, make one picture, and find the console build for when you are ready for it.
**For:** a developer who has never built SH4DER-PVR.

Do the steps in order. Run the commands in a shell in the repository folder. On Windows, use an MSYS2 MINGW64 shell, as [Host build shells](../methods/host-build-shells.md) says. The order matches [Setup](setup.md), which gives the reasons.

## a. What you need

- **A C compiler.** The Makefile calls `cc` by default. If yours has another name, add `CC=<name>` to a make command.
- **GNU make.** The Makefile is written for it.
- **Python 3.** The Makefile runs `python3` by default. If yours has another name, add `PYTHON=<name>`. The checks use only its standard library.
- **SH4ZAM.** Get it as [Setup](setup.md) says, section 1.
- **For the console build:** a current KallistiOS with its environment loaded, and `mkdcdisc` for the disc image.

## b. Run the tests

Preview the commands first. This prints them and runs none:

```
make -n test
```

Then run the tests:

```
make test
```

This builds and runs every program in `test/`, the demos' own tests, and the tool self-tests. A test whose input files are missing says it did not run, and the target still passes. When everything is fine, the prompt comes back with no error line. A failed check prints `FAIL` and make stops.

## c. See one effect on your computer

Build the cloud preview. It marches a cloud deck on the processor and writes a picture file:

```
make cloudvolume-preview
build/cloudvolume-preview build/first-cloud.ppm
```

The Makefile builds into `build/`. The file name after the program is yours. The picture is 640 by 480 in PPM, an image format many picture programs open. `make clean` removes `build/`.

For a sea instead:

```
make ocean-preview
build/ocean-preview build/first-ocean.ppm
```

The preview line says it is a host raster with no PVR bloom. The picture is the maths run on your computer, not the console.

## d. Learn from what you saw

- **The cloud picture:** read the top comment of `include/sh4der_cloudvolume.h`, then [Cloud deck [cloudvolume]](../effects/cloudvolume.md).
- **The sea picture:** read [Water waves [water]](../effects/water.md), then `demo/OCEAN.md` for the sunset demo's rows.
- **The next effect to learn:** [Light pools [pool]](../effects/pool.md). The header [sh4der_pool.h](../../include/sh4der_pool.h) has a "Start with" note at the top with start values. Its call order is in [`AGENTS.md`](../../AGENTS.md), "Call order: pool".
- **A whole recipe:** the [racing game guide](../guides/racing-game.md) builds one scene from several effects.
- **Three effects in one scene:** [Your first game scene](first-game-scene.md).

## e. The console build, last

Read sections 3 and 4 of [Setup](setup.md) first. Both builds need KallistiOS (`kos-cc` and `kos-ar`) with its environment loaded. On Windows, load it in an MSYS2 MINGW64 shell, not Git Bash ([Host build shells](../methods/host-build-shells.md)).

Build the library:

```
make dc SH4ZAM=<your SH4ZAM checkout>
```

Build the demo disc. It is one program that shows six effects as live rows:

```
make demo SH4ZAM=<your SH4ZAM checkout>
```

The disc image is `out/cdi/sh4der-demo.cdi` (the program's ELF is in `build/demo/`). The demo target also needs `mkdcdisc` and Python. To build the library and the disc together: `make dc DEMO=1 SH4ZAM=...`.

The result is a `.cdi` file that a Dreamcast, a GDEMU or an emulator can boot. An emulator shows the picture, not the speed.

## Pitfalls

- **A picture from your computer is not the console.** It shows the maths and the layout. It does not show the console's speed, the PVR's behaviour or how the picture looks on a television. See [Host test first](../methods/host-test-first.md) and [Benchmarking](../methods/benchmarking.md).
- **`make dc` stops at the first step.** The SH4ZAM check failed. Fix the checkout, then run it again.

## Related

- [Setup](setup.md): the same order, with the reasons.
- [What do you want to make?](what-do-you-want.md): find an effect by the picture you have in mind.
- [Effect names](../effects/names.md): the reader names and the module names.
- [Glossary](../glossary.md): PVR, TA, SH-4 and the other words used here.
- [Maturity page](../status/maturity.md): how far each part has been proven.
