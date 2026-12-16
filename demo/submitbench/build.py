#!/usr/bin/env python3
"""SH4DER-PVR: build the submit-path bench's ELF.
Copyright (c) 2026 Jilted Valkyrie. See ../../LICENSE.

    python demo/submitbench/build.py --tag <new tag> --map-dir <folder on the PC> [--sh4zam <dir>]
        [--kosmaths <dir>] [--out <dir>]

Source KallistiOS's environ.sh first (PATH with /mingw64/bin and the toolchain before it).
Compiles submitbench.c with src/sh4der_pvrx.c
and the network loader into <out>/sh4der-submitbench-<tag>.elf. The test map is not built in:
--map-dir is the folder the program reads geometry.dcb and textures.pak from at start, through
dcload's /pc (for example /pc/j/some/folder). It refuses an ELF that is already there. It builds
no disc: the program is sent by tools/netload.py.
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
    ap.add_argument("--out", default=os.path.join(ROOT, "build", "submitbench"))
    ap.add_argument("--sh4zam", default=os.path.join(ROOT, "third_party", "sh4zam"))
    ap.add_argument("--kosmaths", default=os.path.join(ROOT, "third_party", "kosmaths"))
    ap.add_argument("--map-dir", required=True, help="the test map's folder as the console sees it")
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
    if not os.path.isfile(os.path.join(a.kosmaths, "include", "ksma_sqsend.h")):
        raise SystemExit("no KOSMOS Maths at %s (git submodule update --init)" % a.kosmaths)
    elf = os.path.join(out, "sh4der-submitbench-%s.elf" % a.tag)
    if os.path.exists(elf):
        raise SystemExit("refuse existing ELF: %s (pick a new --tag)" % elf)


    lib = os.path.join(a.sh4zam, "build", "libsh4zam.a")
    flags = ["-O2", "-Wall", "-Wextra", "-Werror", "-std=gnu11", "-DNETRUN=1",
             "-DTEST_MAP_DIR=%s" % a.map_dir,
             "-I" + os.path.join(ROOT, "include"), "-I" + os.path.join(a.sh4zam, "include"),
             "-I" + os.path.join(ROOT, "tools", "netload"),
             "-I" + os.path.join(a.kosmaths, "include")]
    srcs = [os.path.join(HERE, "submitbench.c"), os.path.join(ROOT, "src", "sh4der_pvrx.c"),
            os.path.join(ROOT, "tools", "netload", "sh4der_netload.c")]
    data = []
    argv = kos_cc + flags + srcs + data + ([lib] if os.path.isfile(lib) else []) + ["-o", elf]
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
