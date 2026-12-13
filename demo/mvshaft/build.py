#!/usr/bin/env python3
"""SH4DER-PVR: build the light shaft demo's ELF.
Copyright (c) 2026 Jilted Valkyrie. See ../../LICENSE.

    python demo/mvshaft/build.py --tag <new tag> [--sh4zam <dir>] [--kosmaths <dir>] [--out <dir>]
        [--art-python <python with Pillow and numpy>]

Source KallistiOS's environ.sh first (PATH with /mingw64/bin and the toolchain before it).
Turns demo/models/crate.obj into a C header (demo/tools/obj2c.py), the floor and wall pictures
into textures (tools/mvs_assets.py), and compiles mvshaft.c with src/sh4der_pvrx.c into
<out>/sh4der-mvshaft-<tag>.elf. It refuses an ELF or an assets folder that is already there.
Before compiling it scans mvshaft.c, comments and strings left out, for calls the Dreamcast code
standard forbids: libc copies and fills, libm, and printf outside the functions that run once at
load. It builds no disc.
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
SOURCE = os.path.join(HERE, "mvshaft.c")

FORBIDDEN = re.compile(r"\b(memcpy|memmove|memset|sinf|cosf|tanf|sqrtf|atan2f|powf|floorf|ceilf"
                       r"|fabsf|expf|logf|sin|cos|sqrt|pow|floor|ceil)\s*\(")
PRINTF = re.compile(r"\b(s?n?printf)\s*\(")
# The functions that run once at load: a printf-family call (an error message) is allowed there.
LOAD_FUNCS = ("shaft_build", "upload", "main")


def strip_c(text):
    """The C text with comments, strings and character constants blanked, lines kept."""
    pat = re.compile(r'//[^\n]*|/\*.*?\*/|"(?:\\.|[^"\\])*"|\'(?:\\.|[^\'\\])*\'', re.S)
    return pat.sub(lambda m: re.sub(r"[^\n]", " ", m.group(0)), text)


def function_at(lines, i):
    """The name of the function whose body holds line i, from the last definition above it."""
    for j in range(i, -1, -1):
        m = re.match(r"^(?:static )?[^;=]*?\b(\w+)\(", lines[j])
        if m and not lines[j].startswith(" "):
            return m.group(1)
    return ""


def scan_source():
    with open(SOURCE, encoding="utf-8") as f:
        lines = strip_c(f.read()).split("\n")
    bad = []
    for i, line in enumerate(lines):
        m = FORBIDDEN.search(line)
        if m:
            bad.append("%d: %s" % (i + 1, m.group(1)))
        m = PRINTF.search(line)
        if m and function_at(lines, i) not in LOAD_FUNCS:
            bad.append("%d: %s outside the load functions" % (i + 1, m.group(1)))
    if bad:
        raise SystemExit("mvshaft.c: forbidden calls:\n  " + "\n  ".join(bad))
    print("mvshaft.c: no forbidden calls")


def find_kos_cc():
    for d in os.environ.get("PATH", "").split(os.pathsep):
        p = os.path.join(d, "kos-cc")
        if os.path.isfile(p):
            return [shutil.which("sh") or "sh", p] if os.name == "nt" else [p]
    return None


def run(argv, what):
    if subprocess.run(argv, cwd=ROOT).returncode:
        raise SystemExit("%s failed" % what)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--tag", required=True)
    ap.add_argument("--out", default=os.path.join(ROOT, "build", "mvshaft"))
    ap.add_argument("--sh4zam", default=os.path.join(ROOT, "third_party", "sh4zam"))
    ap.add_argument("--kosmaths", default=os.path.join(ROOT, "third_party", "kosmaths"))
    ap.add_argument("--art-python", default=sys.executable, help="the Python with Pillow and numpy")
    a = ap.parse_args()
    scan_source()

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

    out = os.path.abspath(a.out)
    elf = os.path.join(out, "sh4der-mvshaft-%s.elf" % a.tag)
    assets = os.path.join(out, "assets-%s" % a.tag)
    if os.path.exists(elf) or os.path.exists(assets):
        raise SystemExit("refuse existing build for tag %s (pick a new --tag)" % a.tag)
    os.makedirs(assets)

    print("== model and textures", flush=True)
    run([a.art_python, os.path.join(ROOT, "demo", "tools", "obj2c.py"),
         os.path.join(assets, "mvs_model.h"), os.path.join(ROOT, "demo", "models", "crate.obj")],
        "model (obj2c.py)")
    run([a.art_python, os.path.join(HERE, "tools", "mvs_assets.py"),
         os.path.join(assets, "mvs_assets.h")], "textures (mvs_assets.py needs Pillow and numpy)")

    lib = os.path.join(a.sh4zam, "build", "libsh4zam.a")
    flags = ["-O2", "-Wall", "-Wextra", "-Werror", "-std=gnu11",
             "-I" + assets,
             "-I" + os.path.join(ROOT, "include"), "-I" + os.path.join(a.sh4zam, "include"),
             "-I" + os.path.join(a.kosmaths, "include"),
             "-I" + os.path.join(ROOT, "demo", "pvrhacks")]
    srcs = [os.path.join(HERE, "mvshaft.c"), os.path.join(ROOT, "src", "sh4der_pvrx.c")]
    argv = kos_cc + flags + srcs + ([lib] if os.path.isfile(lib) else []) + ["-o", elf]
    print("== build %s" % os.path.basename(elf), flush=True)
    run(argv, "build")
    with open(elf, "rb") as f:
        sha = hashlib.sha256(f.read()).hexdigest()
    print("ELF:    %s (%d B)" % (elf, os.path.getsize(elf)))
    print("SHA256: %s" % sha)
    return 0


if __name__ == "__main__":
    sys.exit(main())
