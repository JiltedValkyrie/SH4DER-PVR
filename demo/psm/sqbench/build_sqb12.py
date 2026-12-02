#!/usr/bin/env python3
"""SH4DER-PVR: build the sqb12 ELF (16-bit angles against the float angle path).
Copyright (c) 2026 Jilted Valkyrie. See ../../../LICENSE.

    python demo/psm/sqbench/build_sqb12.py --tag <new tag> [--lib <label>] [--sh4zam <dir>] [--out <dir>]

Source KallistiOS's environ.sh first. Runs the host check (test/sqb12_test.c on SH4ZAM's software back end), then
compiles sqb12_spike.c into <out>/psm-sqb12-<tag>.elf with the sqbench flags, and refuses an ELF that is already
there. No git: --lib is the label the first page prints (default "local"). No PVR is used. The disc is the lead's.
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
    ap.add_argument("--lib", default="local")
    ap.add_argument("--out", default=os.path.join(ROOT, "build", "psm_sqbench"))
    ap.add_argument("--host-cc", default=os.environ.get("HOST_CC", "gcc"))
    ap.add_argument("--sh4zam", default=os.path.join(ROOT, "third_party", "sh4zam"))
    a = ap.parse_args()

    kos_cc = find_kos_cc()
    sys.path.insert(0, os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), "../../../tools")))
    __import__("check_kos_abi").require()   # refuses a shell where environ.sh fell back to -m4-single-only
    if not os.environ.get("KOS_BASE") or not kos_cc:
        raise SystemExit("source KallistiOS environ.sh first")
    if not os.path.isfile(os.path.join(a.sh4zam, "include", "sh4zam", "shz_sh4zam.h")):
        raise SystemExit("no SH4ZAM at %s (see AGENTS.md, or give --sh4zam)" % a.sh4zam)
    out = os.path.abspath(a.out)
    os.makedirs(out, exist_ok=True)
    elf = os.path.join(out, "psm-sqb12-%s.elf" % a.tag)
    if os.path.exists(elf):
        raise SystemExit("refuse existing ELF: %s (pick a new --tag)" % elf)

    exe = ".exe" if os.name == "nt" else ""
    host = os.path.join(out, "sqb12_test" + exe)
    print("== host check", flush=True)
    r = subprocess.run([a.host_cc, "-O2", "-std=gnu11", "-Wall", "-Wextra", "-Werror",
                        "-I" + os.path.join(a.sh4zam, "include"),
                        os.path.join(HERE, "test", "sqb12_test.c"),
                        os.path.join(a.sh4zam, "source", "sw", "shz_xmtrx_sw.c"), "-lm", "-o", host], cwd=ROOT)
    if r.returncode or subprocess.run([host], cwd=ROOT).returncode:
        raise SystemExit("host check failed")

    lib = os.path.join(a.sh4zam, "build", "libsh4zam.a")
    inc = ["-I" + os.path.join(ROOT, "include"), "-I" + os.path.join(a.sh4zam, "include")]
    flags = ["-O3", "-Wall", "-Wextra", "-Werror", "-ffast-math", "-ffp-contract=fast", "-mfsrra", "-mfsca",
             "-fno-math-errno", "-std=gnu11"] + inc
    argv = kos_cc + flags + ["-DSQ12_TAG=" + a.tag, "-DSQ12_LIB=" + a.lib,
                             os.path.join(HERE, "sqb12_spike.c")] + \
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
