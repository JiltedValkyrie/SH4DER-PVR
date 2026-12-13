#!/usr/bin/env python3
"""SH4DER-PVR: build the mesh spike's ELF.
Copyright (c) 2026 Jilted Valkyrie. See ../../LICENSE.

    python demo/meshbench/build.py --tag <new tag> [--sh4zam <dir>] [--kosmaths <dir>] [--out <dir>]
        [--art-python <python with Pillow and numpy>] [--host-only]

Source KallistiOS's environ.sh first (PATH with /mingw64/bin and the toolchain before it).
Runs the host check (test/tri_split_test.c), turns demo/models/wagon.obj into a C header
(demo/tools/obj2c.py) and compiles meshbench_spike.c with src/sh4der_pvrx.c into
<out>/sh4der-meshbench-<tag>.elf. It refuses an ELF that is already there. --host-only stops
after the host check. It builds no disc.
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
SPIKE = os.path.join(HERE, "meshbench_spike.c")

FORBIDDEN = re.compile(r"\b(memcpy|memmove|memset|sinf|cosf|tanf|sqrtf|atan2f|powf|floorf|ceilf"
                       r"|fabsf|expf|logf|sin|cos|sqrt|pow|floor|ceil)\s*\(")
PRINTF = re.compile(r"\b(s?n?printf)\s*\(")
# The functions that print once per pass or per result: a printf-family call is allowed there.
PRINT_FUNCS = ("echo_pass",)


def strip_c(text):
    """The C text with comments, strings and character constants blanked, lines kept."""
    pat = re.compile(r'//[^\n]*|/\*.*?\*/|"(?:\\.|[^"\\])*"|\'(?:\\.|[^\'\\])*\'', re.S)
    return pat.sub(lambda m: re.sub(r"[^\n]", " ", m.group(0)), text)


def function_at(lines, i):
    """The name of the function whose body holds line i, from the last definition above it."""
    for j in range(i, -1, -1):
        m = re.match(r"^static [^;=]*?\b(\w+)\(", lines[j])
        if m:
            return m.group(1)
    return ""


def scan_spike():
    """Fails on a call the Dreamcast code standard forbids, comments and strings left out."""
    with open(SPIKE, encoding="utf-8") as f:
        lines = strip_c(f.read()).split("\n")
    bad = []
    for i, line in enumerate(lines):
        m = FORBIDDEN.search(line)
        if m:
            bad.append("%d: %s" % (i + 1, m.group(1)))
        m = PRINTF.search(line)
        if m and function_at(lines, i) not in PRINT_FUNCS:
            bad.append("%d: %s outside the print functions" % (i + 1, m.group(1)))
    if bad:
        raise SystemExit("meshbench_spike.c: forbidden calls:\n  " + "\n  ".join(bad))
    print("meshbench_spike.c: no forbidden calls")


def find_kos_cc():
    for d in os.environ.get("PATH", "").split(os.pathsep):
        p = os.path.join(d, "kos-cc")
        if os.path.isfile(p):
            return [shutil.which("sh") or "sh", p] if os.name == "nt" else [p]
    return None


def host_check(cc, out, sh4zam):
    exe = os.path.join(out, "tri_split_test" + (".exe" if os.name == "nt" else ""))
    argv = [cc, "-O2", "-std=gnu11", "-Wall", "-Wextra", "-Werror",
            "-I" + os.path.join(sh4zam, "include"), "-I" + os.path.join(ROOT, "include"),
            os.path.join(ROOT, "test", "tri_split_test.c"), "-o", exe]
    if subprocess.run(argv, cwd=ROOT).returncode or subprocess.run([exe], cwd=ROOT).returncode:
        raise SystemExit("host check failed: tri_split_test")


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--tag", required=True)
    ap.add_argument("--out", default=os.path.join(ROOT, "build", "meshbench"))
    ap.add_argument("--host-cc", default=os.environ.get("HOST_CC", "gcc"))
    ap.add_argument("--sh4zam", default=os.path.join(ROOT, "third_party", "sh4zam"))
    ap.add_argument("--kosmaths", default=os.path.join(ROOT, "third_party", "kosmaths"))
    ap.add_argument("--art-python", default=sys.executable, help="the Python with Pillow and numpy")
    ap.add_argument("--host-only", action="store_true")
    ap.add_argument("--netrun", action="store_true",
                    help="carry the network loader (tools/netload.py sends the next program);"
                         " not for a disc")
    ap.add_argument("--shot-dir", default="",
                    help="with --netrun: the PC folder screenshots are written to through dcload,"
                         " as <tag>-<name>.raw (tools/shot565.py makes PNGs); without it they go"
                         " by UDP to tools/netload.py --shots")
    a = ap.parse_args()
    scan_spike()

    out = os.path.abspath(a.out)
    os.makedirs(out, exist_ok=True)
    print("== host check", flush=True)
    host_check(a.host_cc, out, a.sh4zam)
    if a.host_only:
        return 0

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
    elf = os.path.join(out, "sh4der-meshbench-%s.elf" % a.tag)
    if os.path.exists(elf):
        raise SystemExit("refuse existing ELF: %s (pick a new --tag)" % elf)

    assets = os.path.join(out, "assets-%s" % a.tag)
    print("== model", flush=True)
    os.makedirs(assets, exist_ok=True)
    model_h = os.path.join(assets, "meshbench_model.h")
    tool = os.path.join(ROOT, "demo", "tools", "obj2c.py")
    obj = os.path.join(ROOT, "demo", "models", "wagon.obj")
    if subprocess.run([a.art_python, tool, model_h, obj], cwd=ROOT).returncode:
        raise SystemExit("model failed (obj2c.py)")

    lib = os.path.join(a.sh4zam, "build", "libsh4zam.a")
    flags = ["-O2", "-Wall", "-Wextra", "-Werror", "-std=gnu11", "-DNETRUN=%d" % int(a.netrun),
             "-I" + assets,
             "-I" + os.path.join(ROOT, "include"), "-I" + os.path.join(a.sh4zam, "include"),
             "-I" + os.path.join(ROOT, "tools", "netload"),
             "-I" + os.path.join(a.kosmaths, "include")]
    srcs = [os.path.join(HERE, "meshbench_spike.c"), os.path.join(ROOT, "src", "sh4der_pvrx.c")]
    if a.netrun and a.shot_dir:
        if not re.fullmatch(r"[A-Za-z0-9:/_.-]+", a.shot_dir + a.tag):
            raise SystemExit("--shot-dir and --tag: letters, digits and :/_.- only")
        flags.append("-DSHOT_PREFIX=%s/%s-" % (a.shot_dir.rstrip("/"), a.tag))
    if a.netrun:
        srcs.append(os.path.join(ROOT, "tools", "netload", "sh4der_netload.c"))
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
