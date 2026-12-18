#!/usr/bin/env python3
"""SH4DER-PVR: build the Apex geometry check's ELF.
Copyright (c) 2026 Jilted Valkyrie. See ../../LICENSE.

    python demo/apexgeo/build.py --tag <new tag> --map-root <folder on the PC> [--out <dir>]
        [--sh4zam <dir>] [--kosmaths <dir>]

Source KallistiOS's environ.sh first (PATH with /mingw64/bin and the toolchain before it).
--map-root is the folder, as the console sees it through dcload's /pc, that holds the map
folders the program reads (bench-map, apex/maps/...), for example /pc/j/dev/kosmos-scratch.
It refuses an ELF that is already there. Send the ELF with dc-tool-ip.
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
    ap.add_argument("--out", default=os.path.join(ROOT, "build", "apexgeo"))
    ap.add_argument("--sh4zam", default=os.path.join(ROOT, "third_party", "sh4zam"))
    ap.add_argument("--kosmaths", default=os.path.join(ROOT, "third_party", "kosmaths"))
    ap.add_argument("--map-root", required=True)
    ap.add_argument("--debug", action="store_true", help="keep the asserts on")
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
    if not os.path.isfile(os.path.join(a.kosmaths, "include", "ksma_mesh.h")):
        raise SystemExit("no KOSMOS Maths at %s (git submodule update --init)" % a.kosmaths)
    elf = os.path.join(out, "sh4der-apexgeo-%s.elf" % a.tag)
    if os.path.exists(elf):
        raise SystemExit("refuse existing ELF: %s (pick a new --tag)" % elf)

    # MSYS2 would rewrite a /pc/... path in a define into a Windows path.
    os.environ["MSYS2_ARG_CONV_EXCL"] = "-DMAP_ROOT"
    lib = os.path.join(a.sh4zam, "build", "libsh4zam.a")
    flags = ["-O2", "-Wall", "-Wextra", "-Werror", "-std=gnu11",
             "-DMAP_ROOT=%s" % a.map_root,
             "-I" + os.path.join(ROOT, "include"), "-I" + os.path.join(a.sh4zam, "include"),
             "-I" + os.path.join(ROOT, "tools", "netload"),
             "-I" + os.path.join(a.kosmaths, "include")]
    if not a.debug:
        flags.append("-DNDEBUG")
    srcs = [os.path.join(HERE, "apexgeo.c"), os.path.join(ROOT, "src", "sh4der_pvrx.c"),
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
