#!/usr/bin/env python3
"""SH4DER-PVR: build the DMA channel spike's ELF.
Copyright (c) 2026 Jilted Valkyrie. See ../../LICENSE.

    python demo/dmach/build.py --tag <new tag> [--sh4zam <dir>] [--kosmaths <dir>] [--out <dir>]
        [--art-python <python with Pillow and numpy>] [--host-only]

Source KallistiOS's environ.sh first (PATH with /mingw64/bin and the toolchain before it).
The host checks: tools/check_waits.py and tools/check_clears.py over the tree, and a scan of
dmach_spike.c (comments and strings left out) that fails on memcpy, memmove, memset, a <math.h>
call or a printf-family call outside the result page. Then it writes the textures from the
repository's pictures (demo/dmaq/tools/dq_assets.py, which needs Pillow and numpy) into
<out>/assets-<tag>/, and compiles dmach_spike.c with src/sh4der_pvrx.c and the textures into
<out>/sh4der-dmach-<tag>.elf. It refuses an ELF that is already there. --host-only stops after
the host checks. It builds no disc.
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
SPIKE = os.path.join(HERE, "dmach_spike.c")

FORBIDDEN = re.compile(r"\b(memcpy|memmove|memset|sinf|cosf|tanf|sqrtf|atan2f|powf|floorf|ceilf"
                       r"|fabsf|expf|logf|sin|cos|sqrt|pow|floor|ceil)\s*\(")
PRINTF = re.compile(r"\b(s?n?printf)\s*\(")
# The functions that build the result page, once per round: a printf-family call is allowed there.
PAGE_FUNCS = ("plot_size", "report", "say_row", "say_ta", "say_channel", "say_both")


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
    with open(SPIKE, encoding="utf-8") as f:
        lines = strip_c(f.read()).split("\n")
    bad = []
    for i, line in enumerate(lines):
        m = FORBIDDEN.search(line)
        if m:
            bad.append("%d: %s" % (i + 1, m.group(1)))
        m = PRINTF.search(line)
        if m and function_at(lines, i) not in PAGE_FUNCS:
            bad.append("%d: %s outside the result page" % (i + 1, m.group(1)))
    if bad:
        raise SystemExit("dmach_spike.c: forbidden calls:\n  " + "\n  ".join(bad))


def host_check():
    for tool in ("check_waits.py", "check_clears.py"):
        if subprocess.run([sys.executable, os.path.join(ROOT, "tools", tool)], cwd=ROOT).returncode:
            raise SystemExit("host check failed: %s" % tool)
    scan_spike()
    print("dmach_spike.c: no forbidden calls")


def find_kos_cc():
    for d in os.environ.get("PATH", "").split(os.pathsep):
        p = os.path.join(d, "kos-cc")
        if os.path.isfile(p):
            return [shutil.which("sh") or "sh", p] if os.name == "nt" else [p]
    return None


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--tag", required=True)
    ap.add_argument("--out", default=os.path.join(ROOT, "build", "dmach"))
    ap.add_argument("--sh4zam", default=os.path.join(ROOT, "third_party", "sh4zam"))
    ap.add_argument("--kosmaths", default=os.path.join(ROOT, "third_party", "kosmaths"))
    ap.add_argument("--art-python", default=sys.executable, help="the Python with Pillow and numpy")
    ap.add_argument("--host-only", action="store_true")
    ap.add_argument("--netrun", action="store_true",
                    help="carry the network loader (tools/netload.py sends the next program);"
                         " not for a disc")
    a = ap.parse_args()

    out = os.path.abspath(a.out)
    os.makedirs(out, exist_ok=True)
    print("== host checks", flush=True)
    host_check()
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
    elf = os.path.join(out, "sh4der-dmach-%s.elf" % a.tag)
    if os.path.exists(elf):
        raise SystemExit("refuse existing ELF: %s (pick a new --tag)" % elf)

    assets = os.path.join(out, "assets-%s" % a.tag)
    print("== textures", flush=True)
    tool = os.path.join(ROOT, "demo", "dmaq", "tools", "dq_assets.py")
    if subprocess.run([a.art_python, tool, "--out", assets], cwd=ROOT).returncode:
        raise SystemExit("textures failed (dq_assets.py needs Pillow and numpy; give --art-python)")

    lib = os.path.join(a.sh4zam, "build", "libsh4zam.a")
    flags = ["-O2", "-Wall", "-Wextra", "-Werror", "-std=gnu11", "-DDQ_TAG=" + a.tag,
             "-DNETRUN=%d" % int(a.netrun),
             "-I" + os.path.join(ROOT, "include"), "-I" + os.path.join(a.sh4zam, "include"),
             "-I" + os.path.join(ROOT, "tools", "netload"),
             "-I" + os.path.join(a.kosmaths, "include")]
    srcs = [SPIKE, os.path.join(ROOT, "src", "sh4der_pvrx.c")]
    if a.netrun:
        srcs.append(os.path.join(ROOT, "tools", "netload", "sh4der_netload.c"))
    data = [os.path.join(assets, n) for n in ("dq_title_ph.c", "dq_title_pd.c", "dq_assets.c")]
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
