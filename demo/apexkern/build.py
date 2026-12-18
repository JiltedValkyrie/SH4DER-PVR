#!/usr/bin/env python3
"""SH4DER-PVR: build the mesh vertex loop bench's ELF.
Copyright (c) 2026 Jilted Valkyrie. See ../../LICENSE.

    python demo/apexkern/build.py --tag <new tag> [--out <dir>] [--sh4zam <dir>]
        [--kosmaths <dir>] [--ahead <blocks>]

Source KallistiOS's environ.sh first, in an MSYS2 MINGW64 shell (/mingw64/bin on the PATH before
it). Checks apexkern.c for calls the Dreamcast code standard forbids, then compiles it with
src/sh4der_pvrx.c and the network kit's screenshot code into <out>/sh4der-apexkern-<tag>.elf.
--ahead sets how many 32-byte blocks ahead the ksma_mesh_ram loop prefetches. Screenshots go to
/pc/j/dev/kosmos-scratch/pvr-shots/<tag>-*. It refuses an ELF that is already there. Send it with
dc-tool-ip.
"""
import argparse
import hashlib
import os
import re
import shutil
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.normpath(os.path.join(HERE, "..", ".."))
SOURCE = os.path.join(HERE, "apexkern.c")

FORBIDDEN = re.compile(r"\b(memcpy|memmove|memset|sinf|cosf|tanf|sqrtf|atan2f|powf|floorf|ceilf"
                       r"|fabsf|expf|logf|pvr_prim)\s*\(")


def strip_c(text):
    """The C text with comments, strings and character constants blanked, lines kept."""
    pat = re.compile(r'//[^\n]*|/\*.*?\*/|"(?:\\.|[^"\\])*"|\'(?:\\.|[^\'\\])*\'', re.S)
    return pat.sub(lambda m: re.sub(r"[^\n]", " ", m.group(0)), text)


def scan_source():
    """Fails on a call the Dreamcast code standard forbids, comments and strings left out."""
    with open(SOURCE, encoding="utf-8") as f:
        lines = strip_c(f.read()).split("\n")
    bad = ["%d: %s" % (i + 1, m.group(1))
           for i, line in enumerate(lines) for m in [FORBIDDEN.search(line)] if m]
    if bad:
        raise SystemExit("apexkern.c: forbidden calls:\n  " + "\n  ".join(bad))
    print("apexkern.c: no forbidden calls")


def find_kos_cc():
    for d in os.environ.get("PATH", "").split(os.pathsep):
        p = os.path.join(d, "kos-cc")
        if os.path.isfile(p):
            return [shutil.which("sh") or "sh", p] if os.name == "nt" else [p]
    return None


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--tag", required=True)
    ap.add_argument("--out", default=os.path.join(ROOT, "build", "apexkern"))
    ap.add_argument("--sh4zam", default=os.path.join(ROOT, "third_party", "sh4zam"))
    ap.add_argument("--kosmaths", default=os.path.join(ROOT, "third_party", "kosmaths"))
    ap.add_argument("--ahead", type=int, default=0,
                    help="prefetch distance in blocks (0: the header's default)")
    a = ap.parse_args()
    scan_source()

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
    if not os.path.isfile(os.path.join(a.kosmaths, "include", "ksma_mesh_ram.h")):
        raise SystemExit("no ksma_mesh_ram.h in KOSMOS Maths at %s" % a.kosmaths)
    if not re.fullmatch(r"[A-Za-z0-9_.-]+", a.tag):
        raise SystemExit("--tag: letters, digits and _.- only")
    elf = os.path.join(out, "sh4der-apexkern-%s.elf" % a.tag)
    if os.path.exists(elf):
        raise SystemExit("refuse existing ELF: %s (pick a new --tag)" % elf)

    lib = os.path.join(a.sh4zam, "build", "libsh4zam.a")
    flags = ["-O2", "-Wall", "-Wextra", "-Werror", "-std=gnu11", "-DNDEBUG",
             "-DKERN_TAG=%s" % a.tag,
             "-I" + os.path.join(ROOT, "include"), "-I" + os.path.join(a.sh4zam, "include"),
             "-I" + os.path.join(ROOT, "tools", "netload"),
             "-I" + os.path.join(a.kosmaths, "include")]
    if a.ahead > 0:
        flags.append("-DKSMA_MESHR_PREF_AHEAD=%du" % a.ahead)
    srcs = [SOURCE, os.path.join(ROOT, "src", "sh4der_pvrx.c"),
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
