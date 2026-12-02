---
title: "Host build shells: building for the Dreamcast on Windows"
tags: [method, build, windows, kallistios]
updated: 2026-12-01
sources: [tools/check_kos_abi.py, Makefile (DC_CC), demo/pl4nar/Makefile, KallistiOS environ_dreamcast.sh]
---
# Host build shells: building for the Dreamcast on Windows

**What you will learn:** which shell to build in, the one setting that quietly breaks a Dreamcast program, and how to check it.
**For:** anyone who builds this library or a demo for the Dreamcast on a Windows PC.

> **In plain words.** Build in an MSYS2 MINGW64 shell, and make sure `/mingw64/bin` is on the PATH *before* you load KallistiOS's settings (`source environ.sh`). If you load them in the wrong shell, the program still builds and still runs, but some numbers it hands to KallistiOS arrive in the wrong place: colours come out with two channels swapped, sizes go wrong. Every build here now stops and tells you when this has happened.

## Try this first

```sh
export PATH=/mingw64/bin:/opt/toolchains/dc/sh-elf/bin:$PATH   # first
source <KallistiOS>/environ.sh                                  # then
echo $KOS_SH4_PRECISION                                         # must say -m4-single
```

If it says `-m4-single-only`, open an MSYS2 MINGW64 shell (not Git Bash, not plain MSYS), put `/mingw64/bin` on the PATH, and source `environ.sh` again.

## What goes wrong

When `environ.sh` is loaded, it asks the Dreamcast compiler (`sh-elf-gcc`) whether it supports the float mode KallistiOS is built with, `-m4-single`. On Windows that compiler needs a file from `/mingw64/bin` (`libwinpthread-1.dll`) just to start. In Git Bash, or in MSYS2 with `MSYSTEM=MSYS`, that folder is not on the PATH, so the compiler cannot start, the question fails, and `environ.sh` quietly switches to the older mode, `-m4-single-only`. It prints one warning line and carries on.

KallistiOS's own library (`libkallisti.a`) is still built `-m4-single`. The two modes pass `float` arguments to a function in different FPU registers. So a program built in the wrong shell calls KallistiOS with its float arguments in the wrong registers. Nothing fails to build. On a console it was seen as `pvr_set_bg_color` getting red and green swapped (OBSERVED on a console by the owner, no figures; the cause proven by reading the program's machine code).

## The check

`tools/check_kos_abi.py` looks at the shell after `environ.sh` is loaded. It stops the build with one line naming the fix when `KOS_CFLAGS` holds `-m4-single-only`, or when `KOS_SH4_PRECISION` is not `-m4-single`. When KallistiOS is not loaded at all it says nothing (the build script says that itself).

It runs in every Dreamcast build in this repository: each compile of the top Makefile (`DC_CC`), the street demo's Makefile, `demo/psm/corr/build.sh`, and every Python build script that calls `kos-cc`. Run it by hand with `python3 tools/check_kos_abi.py`; `--self-test` checks the script itself (part of `make test`).

## A program built before the check

A Dreamcast program (an `.elf` or a disc) built before this check may have been built in the wrong shell. Its file does not say which. If its colours or sizes look wrong on a console, rebuild it in a MINGW64 shell before looking for a bug in the code.

To find out, run `python3 tools/check_elf_abi.py --kos <KallistiOS tree> <elf or folder>` in a shell that has `sh-elf-objdump`. It reads the program's own calls to KallistiOS functions that take an odd number of floats (such as `pvr_set_bg_color` and `pvr_fog_far_depth`) and says GOOD (built the right way), BAD (built in the wrong shell: rebuild it), MIXED (look by hand) or UNKNOWN. UNKNOWN is not a verdict: the program never passes a float to such a function, so the wrong shell could not have hurt it there. UNREADABLE means objdump failed or took over two minutes on that file.

## Other shell rules on this machine

- Run `make` through MSYS2's bash. In Git Bash add only `/c/msys64/mingw64/bin` to the PATH, never `/c/msys64/usr/bin`: the two MSYS runtimes clash and commands silently lose their arguments.
- Set `LC_ALL=C` so compiler errors come out in English.

## Inline routines no Dreamcast demo calls

`make dc` also runs `make dc-check`: `test/dc_inline_check.c` is compiled with kos-cc at -O1, -O2, -O3 and -Os, each with and without `-ffast-math`, and nothing is linked. A header-only routine is compiled only where something calls it, so one that no Dreamcast program calls can fail in the console compiler unseen (sh-elf-gcc 15.2 fails with an internal compiler error in the reload pass where several `-ffast-math` sines are live in one function). Add a call to that file for each new inline routine no demo calls.
