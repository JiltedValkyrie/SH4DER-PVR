#!/usr/bin/env python3
"""SH4DER-PVR: build the PVR DMA queue spike's ELF.
Copyright (c) 2026 Jilted Valkyrie. See ../../LICENSE.

    python demo/dmaq/build.py --tag <new tag> [--sh4zam <dir>] [--kosmaths <dir>] [--out <dir>]
        [--art-python <python with Pillow and numpy>] [--host-only]

Source KallistiOS's environ.sh first (PATH with /mingw64/bin and the toolchain before it).
Runs the host check (test/dmaq_test.c), writes the textures from the repository's pictures
(tools/dq_assets.py, which needs Pillow and numpy) into <out>/assets-<tag>/, and compiles
dmaq_spike.c with src/sh4der_dmaq.c, src/sh4der_pvrx.c and the textures into
<out>/sh4der-dmaq-<tag>.elf. It refuses an ELF that is already there. --host-only stops after
the host check. It builds no disc.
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


def host_check(cc, out, sh4zam):
    exe = os.path.join(out, "dmaq_test" + (".exe" if os.name == "nt" else ""))
    argv = [cc, "-O2", "-std=gnu11", "-Wall", "-Wextra", "-Werror",
            "-I" + os.path.join(sh4zam, "include"),
            os.path.join(ROOT, "test", "dmaq_test.c"), "-o", exe]
    if subprocess.run(argv, cwd=ROOT).returncode or subprocess.run([exe], cwd=ROOT).returncode:
        raise SystemExit("host check failed: dmaq_test")


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--tag", required=True)
    ap.add_argument("--out", default=os.path.join(ROOT, "build", "dmaq"))
    ap.add_argument("--host-cc", default=os.environ.get("HOST_CC", "gcc"))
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
    elf = os.path.join(out, "sh4der-dmaq-%s.elf" % a.tag)
    if os.path.exists(elf):
        raise SystemExit("refuse existing ELF: %s (pick a new --tag)" % elf)

    assets = os.path.join(out, "assets-%s" % a.tag)
    print("== textures", flush=True)
    tool = os.path.join(HERE, "tools", "dq_assets.py")
    if subprocess.run([a.art_python, tool, "--out", assets], cwd=ROOT).returncode:
        raise SystemExit("textures failed (dq_assets.py needs Pillow and numpy; give --art-python)")

    lib = os.path.join(a.sh4zam, "build", "libsh4zam.a")
    flags = ["-O2", "-Wall", "-Wextra", "-Werror", "-std=gnu11", "-DDQ_TAG=" + a.tag,
             "-DNETRUN=%d" % int(a.netrun),
             "-I" + os.path.join(ROOT, "include"), "-I" + os.path.join(a.sh4zam, "include"),
             "-I" + os.path.join(ROOT, "tools", "netload"),
             "-I" + os.path.join(a.kosmaths, "include")]
    srcs = [os.path.join(HERE, "dmaq_spike.c"), os.path.join(ROOT, "src", "sh4der_dmaq.c"),
            os.path.join(ROOT, "src", "sh4der_pvrx.c")]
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
