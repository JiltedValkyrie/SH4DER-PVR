#!/usr/bin/env python3
"""SH4DER-PVR: build the TA feed bench or the feeder's console test.
Copyright (c) 2026 Jilted Valkyrie. See ../../LICENSE.

    python demo/apexfeed/build.py --tag <new tag> [--prog bench|test] [--out <dir>] [--sh4zam <dir>]

Source KallistiOS's environ.sh first, in an MSYS2 MINGW64 shell (/mingw64/bin on the PATH before
it). bench (the default) compiles apexfeed.c into <out>/sh4der-apexfeed-<tag>.elf; test compiles
feedtest.c with src/sh4der_apexfeed.c into <out>/sh4der-feedtest-<tag>.elf. Both link
src/sh4der_pvrx.c and the network kit's screenshot code. Screenshots go to
/pc/j/dev/kosmos-scratch/pvr-shots/<tag>-*.
It refuses an ELF that is already there. Send it with dc-tool-ip.
"""
import argparse
import hashlib
import os
import shutil
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.normpath(os.path.join(HERE, "..", ".."))

# Program name in the ELF, and its own sources.
PROGS = {
    "bench": ("apexfeed", [os.path.join(HERE, "apexfeed.c")]),
    "test": ("feedtest", [os.path.join(HERE, "feedtest.c"),
                          os.path.join(ROOT, "src", "sh4der_apexfeed.c")]),
}


def find_kos_cc():
    for d in os.environ.get("PATH", "").split(os.pathsep):
        p = os.path.join(d, "kos-cc")
        if os.path.isfile(p):
            return [shutil.which("sh") or "sh", p] if os.name == "nt" else [p]
    return None


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--tag", required=True)
    ap.add_argument("--prog", choices=PROGS.keys(), default="bench")
    ap.add_argument("--out", default=os.path.join(ROOT, "build", "apexfeed"))
    ap.add_argument("--sh4zam", default=os.path.join(ROOT, "third_party", "sh4zam"))
    a = ap.parse_args()

    out = os.path.abspath(a.out)
    os.makedirs(out, exist_ok=True)

    sys.path.insert(0, os.path.join(ROOT, "tools"))
    # refuses a shell where environ.sh fell back to -m4-single-only
    __import__("check_kos_abi").require()
    kos_cc = find_kos_cc()
    if not os.environ.get("KOS_BASE") or not kos_cc:
        raise SystemExit("source KallistiOS environ.sh first")
    if not os.path.isfile(os.path.join(a.sh4zam, "include", "sh4zam", "shz_sh4zam.h")):
        raise SystemExit("no SH4ZAM at %s (see AGENTS.md, or give --sh4zam)" % a.sh4zam)
    name, own_srcs = PROGS[a.prog]
    elf = os.path.join(out, "sh4der-%s-%s.elf" % (name, a.tag))
    if os.path.exists(elf):
        raise SystemExit("refuse existing ELF: %s (pick a new --tag)" % elf)

    lib = os.path.join(a.sh4zam, "build", "libsh4zam.a")
    flags = ["-O2", "-Wall", "-Wextra", "-Werror", "-std=gnu11", "-DFEED_TAG=%s" % a.tag,
             "-I" + os.path.join(ROOT, "include"), "-I" + os.path.join(a.sh4zam, "include"),
             "-I" + os.path.join(ROOT, "tools", "netload"),
             "-I" + os.path.join(ROOT, "third_party", "kosmaths", "include")]
    srcs = own_srcs + [os.path.join(ROOT, "src", "sh4der_pvrx.c"),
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
