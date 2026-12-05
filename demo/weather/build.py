#!/usr/bin/env python3
"""SH4DER-PVR demo: build the weather cost run ELF (a night street in rain, splashes and puddles, timed by the cost sweep).
Copyright (c) 2026 Jilted Valkyrie. See ../../LICENSE.

    python demo/weather/build.py --tag <new tag> [--sh4zam <dir>] [--kosmaths <dir>] [--out <dir>]

Source KallistiOS's environ.sh first, in an MSYS2 MINGW64 shell with LC_ALL=C (on Windows, /mingw64/bin on the PATH: the
toolchain's compiler needs libwinpthread from it). Runs the host checks (test/fxbase_test.c, emit_test.c, splash_test.c,
puddle_test.c, fxcam_test.c, costsweep_test.c, campath_test.c and demo/weather/test/weather_scene_test.c, on SH4ZAM's software back end),
then compiles demo/weather/weather.c with the library's weather and pvrx sources into <out>/sh4der-weather-<tag>.elf and
refuses an ELF that is already there. The disc is the lead's.
"""
import argparse
import hashlib
import os
import shutil
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.normpath(os.path.join(HERE, "..", ".."))
LIB = ["sh4der_emit.c", "sh4der_splash.c", "sh4der_puddle.c"]   # the weather's sources, built on the host and the console


def find_kos_cc():
    for d in os.environ.get("PATH", "").split(os.pathsep):
        p = os.path.join(d, "kos-cc")
        if os.path.isfile(p):
            return [shutil.which("sh") or "sh", p] if os.name == "nt" else [p]
    return None


def host_check(cc, sh4zam, kosmaths, out, name, src=None):
    exe = ".exe" if os.name == "nt" else ""
    path = os.path.join(out, name + exe)
    sw = [os.path.join(sh4zam, "source", "sw", f) for f in ("shz_complex_sw.c", "shz_matrix_sw.c", "shz_xmtrx_sw.c")]
    argv = [cc, "-O2", "-std=gnu11", "-Wall", "-Wextra", "-Werror",
            "-I" + os.path.join(ROOT, "include"), "-I" + HERE, "-I" + os.path.join(sh4zam, "include"), "-I" + os.path.join(kosmaths, "include"),
            src or os.path.join(ROOT, "test", name + ".c")] + [os.path.join(ROOT, "src", f) for f in LIB] + sw + ["-lm", "-o", path]
    if subprocess.run(argv, cwd=ROOT).returncode or subprocess.run([path], cwd=ROOT).returncode:
        raise SystemExit("host check failed: " + name)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--tag", required=True)
    ap.add_argument("--out", default=os.path.join(ROOT, "build", "weather"))
    ap.add_argument("--host-cc", default=os.environ.get("HOST_CC", "gcc"))
    ap.add_argument("--sh4zam", default=os.path.join(ROOT, "third_party", "sh4zam"))
    ap.add_argument("--kosmaths", default=os.path.join(ROOT, "third_party", "kosmaths"))
    a = ap.parse_args()

    kos_cc = find_kos_cc()
    sys.path.insert(0, os.path.join(ROOT, "tools"))
    __import__("check_kos_abi").require()   # refuses a shell where environ.sh fell back to -m4-single-only
    if not os.environ.get("KOS_BASE") or not kos_cc:
        raise SystemExit("source KallistiOS environ.sh first")
    if not os.path.isfile(os.path.join(a.sh4zam, "include", "sh4zam", "shz_sh4zam.h")):
        raise SystemExit("no SH4ZAM at %s (see AGENTS.md, or give --sh4zam)" % a.sh4zam)
    if not os.path.isdir(os.path.join(a.kosmaths, "include", "kosmaths")):
        raise SystemExit("no KOSMOS Maths at %s (git submodule update --init)" % a.kosmaths)
    if os.name == "nt" and os.path.isdir("C:/msys64/mingw64/bin"):
        os.environ["PATH"] = "C:/msys64/mingw64/bin" + os.pathsep + os.environ["PATH"]
    out = os.path.abspath(a.out)
    os.makedirs(out, exist_ok=True)
    elf = os.path.join(out, "sh4der-weather-%s.elf" % a.tag)
    if os.path.exists(elf):
        raise SystemExit("refuse existing ELF: %s (pick a new --tag)" % elf)

    print("== host checks", flush=True)
    for name in ("fxbase_test", "emit_test", "splash_test", "puddle_test", "fxcam_test", "costsweep_test", "campath_test"):
        host_check(a.host_cc, a.sh4zam, a.kosmaths, out, name)
    host_check(a.host_cc, a.sh4zam, a.kosmaths, out, "weather_scene_test", os.path.join(HERE, "test", "weather_scene_test.c"))

    lib = os.path.join(a.sh4zam, "build", "libsh4zam.a")
    inc = ["-I" + os.path.join(ROOT, "include"), "-I" + HERE, "-I" + os.path.join(a.sh4zam, "include"), "-I" + os.path.join(a.kosmaths, "include")]
    flags = ["-O3", "-Wall", "-Wextra", "-Werror", "-Wno-unused-function", "-ffast-math", "-mfsrra", "-mfsca", "-std=gnu11"] + inc   # the page kit and the suite are header-only: what a program does not call is left unused
    argv = kos_cc + flags + [os.path.join(HERE, "weather.c"), os.path.join(ROOT, "src", "sh4der_pvrx.c")] + \
        [os.path.join(ROOT, "src", f) for f in LIB] + ([lib] if os.path.isfile(lib) else []) + ["-o", elf]
    print("== build %s" % os.path.basename(elf), flush=True)
    r = subprocess.run(argv, cwd=ROOT)
    if r.returncode:
        raise SystemExit("build failed (rc %d)" % r.returncode)
    with open(elf, "rb") as f:
        sha = hashlib.sha256(f.read()).hexdigest()
    print("ELF:    %s (%d B)" % (elf, os.path.getsize(elf)))
    print("SHA256: %s" % sha)
    return 0


if __name__ == "__main__":
    sys.exit(main())
