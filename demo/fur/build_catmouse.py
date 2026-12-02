#!/usr/bin/env python3
"""SH4DER-PVR demo: build the cat-and-mouse ELF (a block cat chases a block mouse round the clay living room, both in shell fur).
Copyright (c) 2026 Jilted Valkyrie. See ../../LICENSE.

    python demo/fur/build_catmouse.py --tag <new tag> [--sh4zam <dir>] [--sh4zam-dce <dir>] [--out <dir>]

Source KallistiOS's environ.sh first, in an MSYS2 MINGW64 shell with LC_ALL=C (on Windows, /mingw64/bin on the PATH: the
toolchain's compiler needs libwinpthread from it). Steps: the room's data (demo/psm/ao/build.py --room-only, into
<out>/room_<tag>), the host checks on SH4ZAM's software back end (test/fur_test.c, test/boxfur_test.c, test/chase_test.c and
demo/fur/test/catmouse_scene_test.c, each run and its exit code read), then demo/fur/catmouse.c with src/sh4der_pvrx.c into
<out>/sh4der-catmouse-<tag>.elf; an ELF that is already there is refused. The disc is the lead's. NOT RUN on a console.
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


def host_check(cc, sh4zam, dce, out, src, name, extra_inc=()):
    exe = ".exe" if os.name == "nt" else ""
    path = os.path.join(out, name + exe)
    argv = [cc, "-O2", "-std=gnu11", "-Wall", "-Wextra", "-Werror", "-Wno-unused-function",
            "-I" + os.path.join(ROOT, "include"), "-I" + os.path.join(sh4zam, "include"), "-I" + os.path.join(dce, "include")] + \
           ["-I" + d for d in extra_inc] + [src, os.path.join(sh4zam, "source", "sw", "shz_xmtrx_sw.c"), "-lm", "-o", path]
    if subprocess.run(argv, cwd=ROOT).returncode:
        raise SystemExit("host check did not compile: " + name)
    if subprocess.run([path], cwd=ROOT).returncode:
        raise SystemExit("host check failed: " + name)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--tag", required=True)
    ap.add_argument("--out", default=os.path.join(ROOT, "build", "fur"))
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
    elf = os.path.join(out, "sh4der-catmouse-%s.elf" % a.tag)
    if os.path.exists(elf):
        raise SystemExit("refuse existing ELF: %s (pick a new --tag)" % elf)
    room = os.path.join(out, "room_%s" % a.tag)
    if os.path.exists(room):
        raise SystemExit("refuse existing folder: %s (pick a new --tag)" % room)

    print("== the room's data", flush=True)
    if subprocess.run([sys.executable, "-I", os.path.join(ROOT, "demo", "psm", "ao", "build.py"), "--room-only", "--out", room], cwd=ROOT).returncode:
        raise SystemExit("the room's data did not build")
    ao = os.path.join(ROOT, "demo", "psm", "ao")

    print("== host checks", flush=True)
    for name in ("fur_test", "boxfur_test", "chase_test"):
        host_check(a.host_cc, a.sh4zam, a.sh4zam_dce, out, os.path.join(ROOT, "test", name + ".c"), name)
    host_check(a.host_cc, a.sh4zam, a.sh4zam_dce, out, os.path.join(HERE, "test", "catmouse_scene_test.c"), "catmouse_scene_test", (ao, HERE, room))

    lib = os.path.join(a.sh4zam, "build", "libsh4zam.a")
    inc = ["-I" + os.path.join(ROOT, "include"), "-I" + os.path.join(a.sh4zam, "include"), "-I" + os.path.join(a.sh4zam_dce, "include"),
           "-I" + ao, "-I" + HERE, "-I" + room]
    flags = ["-O3", "-Wall", "-Wextra", "-Werror", "-Wno-unused-function", "-ffast-math", "-mfsrra", "-mfsca", "-std=gnu11"] + inc   # the page kit and the suite are header-only: what a program does not call is left unused
    argv = kos_cc + flags + [os.path.join(HERE, "catmouse.c"), os.path.join(ROOT, "src", "sh4der_pvrx.c")] + \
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
