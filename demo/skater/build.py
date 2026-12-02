#!/usr/bin/env python3
"""SH4DER-PVR demo: build the skater demo ELF (a cartoon skater with a fur mohawk, route B self-shadow on a clay floor).
Copyright (c) 2026 Jilted Valkyrie. See ../../LICENSE.

    python demo/skater/build.py --tag <new tag> [--sh4zam <dir>] [--sh4zam-dce <dir>] [--out <dir>]

Source KallistiOS's environ.sh first, in an MSYS2 MINGW64 shell with LC_ALL=C (on Windows, /mingw64/bin on the PATH: the
toolchain's compiler needs libwinpthread from it). Runs the host checks (test/boxfig_test.c, skate_test.c, fur_test.c and demo/skater/test/skater_scene_test.c,
on SH4ZAM's software back end), then compiles demo/skater/skater.c with src/sh4der_pvrx.c into <out>/sh4der-skater-<tag>.elf and refuses an ELF
that is already there. The disc is the lead's. NOT RUN on a console.
"""
import argparse
import hashlib
import os
import shutil
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.normpath(os.path.join(HERE, "..", ".."))


def find_kos_cc():
    for d in os.environ.get("PATH", "").split(os.pathsep):
        p = os.path.join(d, "kos-cc")
        if os.path.isfile(p):
            return [shutil.which("sh") or "sh", p] if os.name == "nt" else [p]
    return None


def host_check(cc, sh4zam, dce, out, name, extra=(), src=None):
    exe = ".exe" if os.name == "nt" else ""
    path = os.path.join(out, name + exe)
    argv = [cc, "-O2", "-std=gnu11", "-Wall", "-Wextra", "-Werror",
            "-I" + os.path.join(ROOT, "include"), "-I" + os.path.join(sh4zam, "include"), "-I" + os.path.join(dce, "include"),
            src or os.path.join(ROOT, "test", name + ".c"),
            os.path.join(sh4zam, "source", "sw", "shz_xmtrx_sw.c")] + list(extra) + ["-lm", "-o", path]
    if subprocess.run(argv, cwd=ROOT).returncode or subprocess.run([path], cwd=ROOT).returncode:
        raise SystemExit("host check failed: " + name)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--tag", required=True)
    ap.add_argument("--out", default=os.path.join(ROOT, "build", "skater"))
    ap.add_argument("--host-cc", default=os.environ.get("HOST_CC", "gcc"))
    ap.add_argument("--sh4zam", default=os.path.join(ROOT, "third_party", "sh4zam"))
    ap.add_argument("--sh4zam-dce", default=os.path.join(ROOT, "third_party", "sh4zam-dce"))
    a = ap.parse_args()

    kos_cc = find_kos_cc()
    sys.path.insert(0, os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), "../../tools")))
    __import__("check_kos_abi").require()   # refuses a shell where environ.sh fell back to -m4-single-only
    if not os.environ.get("KOS_BASE") or not kos_cc:
        raise SystemExit("source KallistiOS environ.sh first")
    if not os.path.isfile(os.path.join(a.sh4zam, "include", "sh4zam", "shz_sh4zam.h")):
        raise SystemExit("no SH4ZAM at %s (see AGENTS.md, or give --sh4zam)" % a.sh4zam)
    if not os.path.isdir(os.path.join(a.sh4zam_dce, "include", "sh4zam_dce")):
        raise SystemExit("no SH4ZAM-DCE at %s (git submodule update --init)" % a.sh4zam_dce)
    if os.name == "nt" and os.path.isdir("C:/msys64/mingw64/bin"):
        os.environ["PATH"] = "C:/msys64/mingw64/bin" + os.pathsep + os.environ["PATH"]
    out = os.path.abspath(a.out)
    os.makedirs(out, exist_ok=True)
    elf = os.path.join(out, "sh4der-skater-%s.elf" % a.tag)
    if os.path.exists(elf):
        raise SystemExit("refuse existing ELF: %s (pick a new --tag)" % elf)

    print("== host checks", flush=True)
    for name in ("boxfig_test", "skate_test", "fur_test"):
        host_check(a.host_cc, a.sh4zam, a.sh4zam_dce, out, name)
    host_check(a.host_cc, a.sh4zam, a.sh4zam_dce, out, "skater_scene_test", ["-I" + HERE], os.path.join(HERE, "test", "skater_scene_test.c"))

    lib = os.path.join(a.sh4zam, "build", "libsh4zam.a")
    inc = ["-I" + os.path.join(ROOT, "include"), "-I" + os.path.join(a.sh4zam, "include"), "-I" + os.path.join(a.sh4zam_dce, "include")]
    flags = ["-O3", "-Wall", "-Wextra", "-Werror", "-Wno-unused-function", "-ffast-math", "-mfsrra", "-mfsca", "-std=gnu11"] + inc   # the page kit and the suite are header-only: what a program does not call is left unused
    argv = kos_cc + flags + [os.path.join(HERE, "skater.c"), os.path.join(ROOT, "src", "sh4der_pvrx.c")] + \
        ([lib] if os.path.isfile(lib) else []) + ["-o", elf]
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
