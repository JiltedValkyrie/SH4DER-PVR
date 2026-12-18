#!/usr/bin/env python3
"""SH4DER-PVR: build the overlap bench's ELF.
Copyright (c) 2026 Jilted Valkyrie. See ../../LICENSE.

    python demo/apexframe/build.py --tag <new tag> --map-dir <folder on the PC> [--sh4zam <dir>]
        [--kosmaths <dir>] [--out <dir>] [--strip-len 2|6] [--bands N] [--sets N]
        [--vblanks 1|2] [--copies-max N] [--lit none|send|pass|kernel] [--sweep first,step,count]
        [--instances 1-16] [--reuse 0|2|3|4] [--uv16] [--kos-bin 8|16|32] [--band-bin 8|16|32]
        [--kos-only] [--debug]

Source KallistiOS's environ.sh first (PATH with /mingw64/bin and the toolchain before it).
Compiles apexframe.c with src/sh4der_pvrx.c, src/sh4der_band.c, src/sh4der_apexfeed.c and the
network kit into <out>/sh4der-apexframe-<tag>.elf. The test map is not built in: --map-dir is
the folder the program reads geometry.dcb and textures.pak from at start, through dcload's /pc
(for example /pc/j/some/folder). It refuses an ELF that is already there. Send the ELF with
dc-tool-ip; the program prints its lines through dcload and returns, so dcload takes the console
back.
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
    ap.add_argument("--out", default=os.path.join(ROOT, "build", "apexframe"))
    ap.add_argument("--sh4zam", default=os.path.join(ROOT, "third_party", "sh4zam"))
    ap.add_argument("--kosmaths", default=os.path.join(ROOT, "third_party", "kosmaths"))
    ap.add_argument("--map-dir", required=True, help="the test map's folder as the console sees it")
    ap.add_argument("--strip-len", type=int, choices=(2, 6), default=2)
    ap.add_argument("--bands", type=int, default=3)
    ap.add_argument("--sets", type=int, default=2)
    ap.add_argument("--vblanks", type=int, choices=(1, 2), default=1,
                    help="1 shows each frame at the first vertical blank, 2 holds 30 fps")
    ap.add_argument("--copies-max", type=int, default=6,
                    help="the band runs draw the map 1 .. this many times in one frame")
    ap.add_argument("--batch-max", type=int, default=256,
                    help="the most vertices in one batch: smaller batches cross fewer bands")
    ap.add_argument("--lit", choices=("none", "send", "pass", "kernel"), default="none",
                    help="light every vertex every frame: send = ksma_mesh_send_lit, "
                         "pass = ksma_light2_pass then ksma_mesh_draw, "
                         "kernel = ksma_meshr_lit_send_ta")
    ap.add_argument("--sweep", default="",
                    help="first,step,count: sweep the vertex count instead of the copies runs")
    ap.add_argument("--instances", type=int, choices=range(1, 17), default=1,
                    help="copies of the map side by side, built on the console")
    ap.add_argument("--reuse", type=int, choices=(0, 2, 3, 4), default=0,
                    help="replay the far batches by DMA, refreshing one of this many groups "
                         "a frame (needs --lit kernel)")
    ap.add_argument("--reuse-near-pct", type=int, default=35,
                    help="the nearest share of the scene's vertices sent fresh every frame")
    ap.add_argument("--reuse-arena-kb", type=int, default=1536,
                    help="RAM for the records of one replay group, in KB")
    ap.add_argument("--uv16", action="store_true",
                    help="16-bit U and V in the lit kernel's vertices (needs --lit kernel)")
    ap.add_argument("--kos-bin", type=int, choices=(8, 16, 32), default=16,
                    help="words in a tile bin of KallistiOS's opaque list")
    ap.add_argument("--band-bin", type=int, choices=(8, 16, 32), default=32,
                    help="words in a tile bin of the band sets' opaque list")
    ap.add_argument("--bands-only", action="store_true",
                    help="skip the KallistiOS runs (serial, overlap and its sweep)")
    ap.add_argument("--kos-only", action="store_true",
                    help="skip the band runs (bands and their sweep)")
    ap.add_argument("--kos-vertex-kb", type=int, default=2560,
                    help="KallistiOS's vertex buffer for each of its two sets, in KB")
    ap.add_argument("--debug", action="store_true", help="keep the asserts (no NDEBUG)")
    a = ap.parse_args()
    sweep = [int(x) for x in a.sweep.split(",")] if a.sweep else [0, 1, 1]
    if len(sweep) != 3:
        raise SystemExit("--sweep takes first,step,count")

    out = os.path.abspath(a.out)
    os.makedirs(out, exist_ok=True)
    sys.path.insert(0, os.path.join(ROOT, "tools"))
    __import__("check_kos_abi").require()
    kos_cc = find_kos_cc()
    if not os.environ.get("KOS_BASE") or not kos_cc:
        raise SystemExit("source KallistiOS environ.sh first")
    if not os.path.isfile(os.path.join(a.sh4zam, "include", "sh4zam", "shz_sh4zam.h")):
        raise SystemExit("no SH4ZAM at %s (see AGENTS.md, or give --sh4zam)" % a.sh4zam)
    if not os.path.isfile(os.path.join(a.kosmaths, "include", "ksma_mesh.h")):
        raise SystemExit("no KOSMOS Maths at %s (git submodule update --init)" % a.kosmaths)
    elf = os.path.join(out, "sh4der-apexframe-%s.elf" % a.tag)
    if os.path.exists(elf):
        raise SystemExit("refuse existing ELF: %s (pick a new --tag)" % elf)

    lib = os.path.join(a.sh4zam, "build", "libsh4zam.a")
    flags = ["-O2", "-Wall", "-Wextra", "-Werror", "-std=gnu11",
             "-DTEST_MAP_DIR=%s" % a.map_dir, "-DAPEX_TAG=%s" % a.tag,
             "-DAPEX_STRIP_LEN=%d" % a.strip_len, "-DAPEX_BANDS=%du" % a.bands,
             "-DAPEX_SETS=%du" % a.sets, "-DAPEX_VBLANKS=%du" % a.vblanks,
             "-DAPEX_COPIES_MAX=%du" % a.copies_max, "-DBATCH_MAX=%du" % a.batch_max,
             "-DAPEX_LIT=%d" % ("none", "send", "pass", "kernel").index(a.lit),
             "-DAPEX_SWEEP_FIRST=%du" % sweep[0],
             "-DAPEX_SWEEP_STEP=%du" % sweep[1], "-DAPEX_SWEEP_COUNT=%du" % sweep[2],
             "-DKOS_VERTEX_KB=%du" % a.kos_vertex_kb, "-DAPEX_INSTANCES=%du" % a.instances,
             "-DAPEX_BANDS_ONLY=%d" % (1 if a.bands_only else 0),
             "-DAPEX_KOS_ONLY=%d" % (1 if a.kos_only else 0),
             "-DAPEX_REUSE=%du" % a.reuse, "-DAPEX_REUSE_NEAR_PCT=%du" % a.reuse_near_pct,
             "-DREUSE_ARENA_KB=%du" % a.reuse_arena_kb, "-DAPEX_UV16=%d" % (1 if a.uv16 else 0),
             "-DAPEX_KOS_BIN=%du" % a.kos_bin, "-DAPEX_BAND_BIN=%du" % a.band_bin,
             "-I" + os.path.join(ROOT, "include"), "-I" + os.path.join(a.sh4zam, "include"),
             "-I" + os.path.join(ROOT, "tools", "netload"),
             "-I" + os.path.join(a.kosmaths, "include")]
    flags.append("-UNDEBUG" if a.debug else "-DNDEBUG")
    srcs = [os.path.join(HERE, "apexframe.c"), os.path.join(ROOT, "src", "sh4der_pvrx.c"),
            os.path.join(ROOT, "src", "sh4der_band.c"),
            os.path.join(ROOT, "src", "sh4der_apexfeed.c"),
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
