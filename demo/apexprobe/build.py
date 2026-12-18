#!/usr/bin/env python3
"""SH4DER-PVR: build the tile accelerator probe's ELF.
Copyright (c) 2026 Jilted Valkyrie. See ../../LICENSE.

    python demo/apexprobe/build.py --tag <new tag> [--out <dir>] [--sh4zam <dir>] [--kosmaths <dir>]

Source KallistiOS's environ.sh first, in an MSYS2 MINGW64 shell with /mingw64/bin on PATH before
it (wiki/methods/host-build-shells.md). Compiles apexprobe.c with src/sh4der_pvrx.c and the
screenshot code into <out>/apexprobe-<tag>.elf, and refuses an ELF that is already there. Run the
host test first: cc -O2 -Wall -Wextra -o apexprobe_test demo/apexprobe/apexprobe_test.c.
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


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--tag", required=True)
    ap.add_argument("--out", default=os.path.join(ROOT, "build", "apexprobe"))
    ap.add_argument("--sh4zam", default=os.path.join(ROOT, "third_party", "sh4zam"))
    ap.add_argument("--kosmaths", default=os.path.join(ROOT, "third_party", "kosmaths"))
    ap.add_argument("--define", action="append", default=[], help="extra -D for the compile")
    a = ap.parse_args()

    out = os.path.abspath(a.out)
    os.makedirs(out, exist_ok=True)
    sys.path.insert(0, os.path.join(ROOT, "tools"))
    # refuses a shell where environ.sh fell back to -m4-single-only
    __import__("check_kos_abi").require()
    kos_cc = find_kos_cc()
    if not os.environ.get("KOS_BASE") or not kos_cc:
        raise SystemExit("source KallistiOS environ.sh first")
    elf = os.path.join(out, "apexprobe-%s.elf" % a.tag)
    if os.path.exists(elf):
        raise SystemExit("refuse existing ELF: %s (pick a new --tag)" % elf)

    lib = os.path.join(a.sh4zam, "build", "libsh4zam.a")
    flags = ["-O2", "-Wall", "-Wextra", "-Werror", "-std=gnu11", "-ffast-math",
             "-ffp-contract=fast", "-mfsrra", "-mfsca", "-fno-math-errno",
             "-I" + os.path.join(ROOT, "include"), "-I" + os.path.join(a.sh4zam, "include"),
             "-I" + os.path.join(ROOT, "tools", "netload"),
             "-I" + os.path.join(a.kosmaths, "include")]
    flags += ["-D" + d for d in a.define]
    srcs = [os.path.join(HERE, "apexprobe.c"), os.path.join(ROOT, "src", "sh4der_pvrx.c"),
            os.path.join(ROOT, "tools", "netload", "sh4der_netload.c")]
    argv = kos_cc + flags + srcs + ([lib] if os.path.isfile(lib) else []) + ["-o", elf]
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
