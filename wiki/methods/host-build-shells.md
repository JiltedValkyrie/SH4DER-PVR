---
title: "Host build shells: building for the Dreamcast on Windows"
tags: [method, build, windows, kallistios]
updated: 2026-12-06
sources: [tools/check_kos_abi.py, tools/check_elf_abi.py, test/dc_inline_check.c, Makefile (DC_CC), demo/pl4nar/Makefile, third_party/dc-forerunner/Makefile, third_party/dc-forerunner/tools/build.ps1, third_party/dc-forerunner/docs/TOOLS.md, third_party/dc-forerunner/docs/PERFORMANCE.md]
---
# Host build shells: building for the Dreamcast on Windows

**What you will learn:** which shell to build in, the one setting that quietly breaks a Dreamcast program, and how to check it.
**For:** anyone who builds this library or a demo for the Dreamcast on a Windows PC.

Build in an MSYS2 MINGW64 shell, and put `/mingw64/bin` on the PATH *before* you load KallistiOS's settings (`source environ.sh`). Load them in the wrong shell and the program still builds and still runs, but some numbers it hands to KallistiOS arrive in the wrong place: colours come out with two channels swapped, sizes go wrong. Every build here stops and tells you when this has happened.

## How to use it

```sh
export KOS_CC_BASE=<the sh-elf toolchain root>
export PATH=/mingw64/bin:$KOS_CC_BASE/bin:$PATH   # first
source <KallistiOS>/environ.sh                    # then
echo $KOS_SH4_PRECISION                           # must say -m4-single
```

If it says `-m4-single-only`, open an MSYS2 MINGW64 shell (not Git Bash, not plain MSYS), put `/mingw64/bin` on the PATH, and source `environ.sh` again.

## What goes wrong

When `environ.sh` loads, it asks the Dreamcast compiler (`sh-elf-gcc`) whether it supports the float mode KallistiOS is built with, `-m4-single`. On Windows that compiler needs a file from `/mingw64/bin` (`libwinpthread-1.dll`) just to start. In Git Bash, or in MSYS2 with `MSYSTEM=MSYS`, that folder is not on the PATH, so the compiler cannot start, the question fails, and `environ.sh` quietly switches to the older mode, `-m4-single-only`. No error is shown, and the build carries on.

KallistiOS's own library is still built `-m4-single`. The two modes pass `float` arguments in different FPU registers. So a program built in the wrong shell calls KallistiOS with its floats in the wrong registers. Nothing fails to build.

## The check

`tools/check_kos_abi.py` looks at the shell after `environ.sh` is loaded. It stops the build with one line naming the fix when `KOS_CFLAGS` holds `-m4-single-only`, or when `KOS_SH4_PRECISION` is not `-m4-single`. When KallistiOS is not loaded at all it says nothing.

It runs in every Dreamcast build in this repository: each compile of the top Makefile (`DC_CC`), the street demo's Makefile, `demo/psm/corr/build.sh`, and every Python build script that calls `kos-cc`. Run it by hand with `python3 tools/check_kos_abi.py`; `--self-test` checks the script itself.

## Checking a program that is already built

If a program's colours or sizes look wrong on a console, rebuild it in a MINGW64 shell before looking for a bug in the code. To find out how it was built, run `python3 tools/check_elf_abi.py --kos <KallistiOS tree> <elf or folder>` in a shell that has `sh-elf-objdump`. It reads the program's own calls to KallistiOS functions that take an odd number of floats (such as `pvr_set_bg_color` and `pvr_fog_far_depth`) and says:

- GOOD: built the right way.
- BAD: built in the wrong shell; rebuild it.
- MIXED: look by hand.
- UNKNOWN: no call in the program could be read (it never calls such a function, the arguments were set too far from the call, or both registers were written). This is not a verdict.
- UNREADABLE: objdump failed or took over two minutes on that file.

## Other shell rules

- Run `make` from an MSYS2 MINGW64 shell, not from Git Bash: MSYS2 make started from Git Bash loses its arguments and environment (`third_party/dc-forerunner/docs/TOOLS.md`).
- If you must use Git Bash for something, add only `/c/msys64/mingw64/bin` to its PATH (for gcc), never `/c/msys64/usr/bin`. The two MSYS runtimes clash, and commands such as grep, cut and make then drop their arguments without an error (the owner's rule).
- Set `LC_ALL=C` so compiler errors come out in English.

## Inline routines no Dreamcast demo calls

`make dc` also runs `make dc-check`. It compiles `test/dc_inline_check.c` with kos-cc at -O1, -O2, -O3 and -Os, each with and without `-ffast-math`, and links nothing. A header-only routine is compiled only where something calls it, so one that no Dreamcast program calls can fail in the console compiler unseen. When you add an inline routine no demo calls, add a call to it in that file.

## Related

- [Setup](../start-here/setup.md)
- [Host test first](host-test-first.md)
