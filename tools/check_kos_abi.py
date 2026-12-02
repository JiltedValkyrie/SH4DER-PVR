#!/usr/bin/env python3
"""SH4DER-PVR: the KallistiOS float mode check before a Dreamcast build

   check_kos_abi.py
   Copyright (c) 2026 Jilted Valkyrie
   See ../LICENSE.

KallistiOS's environ.sh asks sh-elf-gcc at source time whether it takes -m4-single. When the compiler cannot start then
(on Windows: /mingw64/bin is not on the PATH, so sh-elf-gcc cannot load libwinpthread-1.dll; Git Bash and MSYS2 with
MSYSTEM=MSYS both do this), environ.sh quietly sets -m4-single-only instead. libkallisti.a is built -m4-single, so a
program built -m4-single-only passes its float arguments to KallistiOS in the wrong FPU registers: it builds and runs,
and the numbers are wrong (two colour channels swapped, a size in the wrong place).

This refuses such a shell. Run it after sourcing environ.sh, before kos-cc:
    python3 tools/check_kos_abi.py          exit 0 when the shell is right, or when KallistiOS is not sourced at all
                                            (the caller says that itself); exit 1 with one line naming the fix otherwise
    python3 tools/check_kos_abi.py --self-test
From Python: `check_kos_abi.problem(os.environ)` gives the line, or None.
Standard library only; no maths.

Wiki: wiki/methods/host-build-shells.md
"""

import os
import sys

FIX = "put /mingw64/bin on the PATH before sourcing environ.sh (an MSYS2 MINGW64 shell), then source it again"


def problem(env):
    """The refusal line for this environment, or None. Nothing to say when KallistiOS is not sourced (no KOS_BASE)."""
    if not env.get("KOS_BASE"):
        return None
    flags = env.get("KOS_CFLAGS", "").split()
    prec = env.get("KOS_SH4_PRECISION")
    if "-m4-single-only" in flags:
        return "KOS_CFLAGS has -m4-single-only, but KallistiOS is built -m4-single: " + FIX
    if prec is not None and prec.strip() != "-m4-single":
        return "KOS_SH4_PRECISION is %r, not -m4-single: %s" % (prec.strip(), FIX)
    if prec is None and "-m4-single" not in flags:
        return "neither KOS_SH4_PRECISION nor KOS_CFLAGS says -m4-single: " + FIX
    return None


def require(env=None):
    """Exits with the refusal line when the shell is wrong."""
    p = problem(os.environ if env is None else env)
    if p:
        raise SystemExit("check_kos_abi: " + p)


def self_test():
    good = {"KOS_BASE": "/k", "KOS_CFLAGS": "-O2 -m4-single -ml", "KOS_SH4_PRECISION": "-m4-single"}
    cases = [
        ({}, False),
        ({"KOS_CFLAGS": "-m4-single-only"}, False),
        (good, False),
        (dict(good, KOS_SH4_PRECISION="-m4-single "), False),
        (dict(good, KOS_CFLAGS="-O2 -m4-single-only -ml"), True),
        (dict(good, KOS_SH4_PRECISION="-m4-single-only"), True),
        (dict(good, KOS_SH4_PRECISION=""), True),
        ({"KOS_BASE": "/k", "KOS_CFLAGS": "-O2 -m4-single"}, False),
        ({"KOS_BASE": "/k", "KOS_CFLAGS": "-O2 -m4-single-only"}, True),
        ({"KOS_BASE": "/k", "KOS_CFLAGS": "-O2"}, True),
    ]
    bad = 0
    for env, refuse in cases:
        p = problem(env)
        if (p is not None) != refuse or (p is not None and "/mingw64/bin" not in p):
            print("check_kos_abi self-test: wrong answer for %r: %r" % (env, p))
            bad += 1
    try:
        require(dict(good, KOS_SH4_PRECISION="-m4-single-only"))
        print("check_kos_abi self-test: require did not refuse")
        bad += 1
    except SystemExit as e:
        if "check_kos_abi:" not in str(e.code):
            bad += 1
    print("check_kos_abi self-test: %s" % ("ok" if not bad else "%d failed" % bad))
    return 1 if bad else 0


if __name__ == "__main__":
    if sys.argv[1:] == ["--self-test"]:
        sys.exit(self_test())
    if sys.argv[1:]:
        sys.exit("usage: check_kos_abi.py [--self-test]")
    p = problem(os.environ)
    if p:
        sys.exit("check_kos_abi: " + p)
