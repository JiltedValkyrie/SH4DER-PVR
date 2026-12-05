#!/usr/bin/env python3
"""SH4DER-PVR: build the normbench ELF (packed normals against float normals, in ms a frame, warm and cold).
Copyright (c) 2026 Jilted Valkyrie. See ../../../LICENSE.

    python demo/psm/normbench/build.py --tag <new tag> [--sh4zam <dir>] [--kosmaths <dir>] [--out <dir>]

Source KallistiOS's environ.sh first (MSYS2 MINGW64, LC_ALL=C, /usr/bin on the PATH). Runs the host check (test/normbench_test.c on SH4ZAM's
software back end, strict and fast-math), then compiles normbench_spike.c into <out>/psm-normbench-<tag>.elf and refuses an ELF that is
already there. No PVR is used. The disc is built separately.
"""
import argparse
import hashlib
import os
import shutil
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.normpath(os.path.join(HERE, "..", "..", ".."))


def find_kos_cc():
    for d in os.environ.get("PATH", "").split(os.pathsep):
        p = os.path.join(d, "kos-cc")
        if os.path.isfile(p):
            return [shutil.which("sh") or "sh", p] if os.name == "nt" else [p]
    return None


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--tag", required=True)
    ap.add_argument("--out", default=os.path.join(ROOT, "build", "psm_normbench"))
    ap.add_argument("--host-cc", default=os.environ.get("HOST_CC", "gcc"))
    ap.add_argument("--sh4zam", default=os.path.join(ROOT, "third_party", "sh4zam"))
    ap.add_argument("--kosmaths", default=os.path.join(ROOT, "third_party", "kosmaths"))
    a = ap.parse_args()

    kos_cc = find_kos_cc()
    sys.path.insert(0, os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), "../../../tools")))
    __import__("check_kos_abi").require()   # refuses a shell where environ.sh fell back to -m4-single-only
    if not os.environ.get("KOS_BASE") or not kos_cc:
        raise SystemExit("source KallistiOS environ.sh first")
    if not os.path.isfile(os.path.join(a.sh4zam, "include", "sh4zam", "shz_sh4zam.h")):
        raise SystemExit("no SH4ZAM at %s (see AGENTS.md, or give --sh4zam)" % a.sh4zam)
    if not os.path.isfile(os.path.join(a.kosmaths, "include", "kosmaths", "ksma_normal.h")):
        raise SystemExit("no KOSMOS Maths normal header at %s" % a.kosmaths)
    if os.name == "nt" and os.path.isdir("C:/msys64/mingw64/bin"):
        os.environ["PATH"] = "C:/msys64/mingw64/bin" + os.pathsep + os.environ["PATH"]
    out = os.path.abspath(a.out)
    os.makedirs(out, exist_ok=True)
    elf = os.path.join(out, "psm-normbench-%s.elf" % a.tag)
    if os.path.exists(elf):
        raise SystemExit("refuse existing ELF: %s (pick a new --tag)" % elf)

    exe = ".exe" if os.name == "nt" else ""
    inc = ["-I" + os.path.join(ROOT, "include"), "-I" + os.path.join(a.sh4zam, "include"), "-I" + os.path.join(a.kosmaths, "include")]
    print("== host check", flush=True)
    for name, extra in (("strict", ["-fno-fast-math", "-ffp-contract=off"]), ("fast", ["-ffast-math", "-ffp-contract=fast"])):
        host = os.path.join(out, "normbench_test_%s%s" % (name, exe))
        r = subprocess.run([a.host_cc, "-O2", "-std=gnu11", "-Wall", "-Wextra", "-Werror", "-fno-math-errno"] + extra + inc +
                           [os.path.join(HERE, "test", "normbench_test.c"),
                            os.path.join(a.sh4zam, "source", "sw", "shz_xmtrx_sw.c"), "-lm", "-o", host], cwd=ROOT)
        if r.returncode or subprocess.run([host], cwd=ROOT).returncode:
            raise SystemExit("host check failed (%s)" % name)

    lib = os.path.join(a.sh4zam, "build", "libsh4zam.a")
    flags = ["-O3", "-Wall", "-Wextra", "-Werror", "-ffast-math", "-ffp-contract=fast", "-mfsrra", "-mfsca",
             "-fno-math-errno", "-std=gnu11"] + inc
    argv = kos_cc + flags + ["-DNB_TAG=" + a.tag, os.path.join(HERE, "normbench_spike.c")] + \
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
