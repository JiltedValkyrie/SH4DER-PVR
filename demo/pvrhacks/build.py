#!/usr/bin/env python3
"""SH4DER-PVR demo: build the PVR hacks disc's ELF (scenes that make the PowerVR2 do what it was not designed to do).
Copyright (c) 2026 Jilted Valkyrie. See ../../LICENSE.

    python demo/pvrhacks/build.py --tag <new tag> [--sh4zam <dir>] [--kosmaths <dir>] [--out <dir>] [--host-only] [--no-art]
        [--art-python <python with Pillow and numpy>]
    python demo/pvrhacks/build.py --stage [<folder>]

Source KallistiOS's environ.sh first, in an MSYS2 MINGW64 shell with LC_ALL=C (on Windows, /mingw64/bin on the PATH: the
toolchain's compiler needs libwinpthread from it). Runs the host checks (test/xray_test.c, test/boxfig_test.c,
test/bakeview_test.c, test/bumplit_test.c, test/cells_test.c, test/blobs_test.c, test/ripple_test.c, test/negative_test.c,
test/fogcurve_test.c, test/clampblend_test.c, test/mipmask_test.c, test/modbox_test.c, test/quaddiv_test.c, test/vhs_test.c,
demo/pvrhacks/test/ph_scene_test.c, demo/pvrhacks/test/ph_craft_test.c, demo/pvrhacks/test/ph_blocks_test.c,
demo/pvrhacks/test/ph_cells_test.c, demo/pvrhacks/test/ph_lava_test.c, demo/pvrhacks/test/ph_rain_test.c,
demo/pvrhacks/test/ph_neg_test.c, demo/pvrhacks/test/ph_fog_test.c, demo/pvrhacks/test/ph_clamp_test.c,
demo/pvrhacks/test/ph_mip_test.c, demo/pvrhacks/test/ph_box_test.c, demo/pvrhacks/test/ph_div_test.c and
demo/pvrhacks/test/ph_bio_test.c on SH4ZAM's software back end; demo/pvrhacks/test/ph_credit_test.c and
demo/pvrhacks/test/ph_menu_test.c in plain C), then
writes the title picture from art/ (tools/title_art.py, which needs Pillow and numpy) into <out>/ph_title_art-<tag>.c,
and compiles it, the frame (pvrhacks.c) and the scenes (ph_s1.c to ph_s13.c) with src/sh4der_pvrx.c and src/sh4der_ca.c
into <out>/sh4der-pvrhacks-<tag>.elf, and refuses an ELF that is already there. --no-art leaves the picture out: the
menu then draws its poster. --host-only stops after the host checks and needs no KallistiOS.

--disc-only builds the ELF for a disc: its files are read from the disc only (SH4DER_ASSET_DISC_ONLY). Without it, a file
that is not on the disc is read from build/pvrhacks/disc on the PC through dcload, so the ELF runs over dcload-ip with
no disc (tools/netload/sh4der_assetopen.h, wiki/methods/network-test-kit.md).

--stage [<folder>] builds nothing: it copies every song of ph_songs.h into the folder under its disc name, and the menu's
sounds (sfx/*.wav, not the ones whose name starts with _) into <folder>/PHSFX in capitals. A file already there with
the same bytes is kept; one with other bytes is refused. The folder is build/pvrhacks/disc when none is given: the one
the ELF reads from over dcload. It prints the folder's size against a CD's. The disc is made
from the ELF and that folder with mkdcdisc; the other files beside it (MENU.BIN and each game's binary and files) are listed
in README.md, "Building".
"""
import argparse
import filecmp
import hashlib
import os
import re
import shutil
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.normpath(os.path.join(HERE, "..", ".."))
CD_BYTES = 650 * 1024 * 1024                # a 74-minute CD-R's data, the smallest disc the folder must fit
WRAP = ["-Wl,--wrap=pvr_scene_begin,--wrap=pvr_scene_begin_txr,--wrap=pvr_scene_begin_rtt,--wrap=pvr_scene_finish"]   # the wait guard sees every scene


def find_kos_cc():
    for d in os.environ.get("PATH", "").split(os.pathsep):
        p = os.path.join(d, "kos-cc")
        if os.path.isfile(p):
            return [shutil.which("sh") or "sh", p] if os.name == "nt" else [p]
    return None


def host_check(cc, sh4zam, kosmaths, out, name, src=None):
    exe = ".exe" if os.name == "nt" else ""
    path = os.path.join(out, name + exe)
    argv = [cc, "-O2", "-std=gnu11", "-Wall", "-Wextra", "-Werror",
            "-I" + os.path.join(ROOT, "include"), "-I" + HERE, "-I" + os.path.join(sh4zam, "include"), "-I" + os.path.join(kosmaths, "include"),
            src or os.path.join(ROOT, "test", name + ".c"),
            os.path.join(sh4zam, "source", "sw", "shz_xmtrx_sw.c")] + ["-lm", "-o", path]
    if subprocess.run(argv, cwd=ROOT).returncode or subprocess.run([path], cwd=ROOT).returncode:
        raise SystemExit("host check failed: " + name)


def songs():
    """ph_songs.h's rows, in order: (name, disc name, file from the repository's top)"""
    with open(os.path.join(HERE, "ph_songs.h"), encoding="utf-8") as f:
        text = f.read()
    table = text[text.index("phs_song[] = {"):]
    table = table[:table.index("};")]
    rows = re.findall(r'\{\s*"([^"]*)",\s*"([^"]*)",\s*"([^"]*)"\s*\}', table)
    if not rows:
        raise SystemExit("no songs in ph_songs.h")
    return rows


def stage_copy(src, dst):
    """src to dst; kept when dst has the same bytes, refused when it has others"""
    if not os.path.isfile(src):
        raise SystemExit("missing: %s" % os.path.relpath(src, ROOT))
    if os.path.exists(dst):
        if not filecmp.cmp(src, dst, shallow=False):
            raise SystemExit("refuse: %s is there with other bytes than %s" % (dst, os.path.relpath(src, ROOT)))
        print("kept    %s" % dst)
        return
    shutil.copyfile(src, dst)
    print("copied  %s -> %s" % (os.path.relpath(src, ROOT), dst))


def stage(folder):
    folder = os.path.abspath(folder)
    os.makedirs(os.path.join(folder, "PHSFX"), exist_ok=True)
    names = set()
    for name, disc, src in songs():
        if disc in names:
            raise SystemExit("two songs share the disc name %s" % disc)
        names.add(disc)
        stage_copy(os.path.join(ROOT, *src.split("/")), os.path.join(folder, disc))
    sfx = os.path.join(HERE, "sfx")
    for f in sorted(os.listdir(sfx)):
        if f.lower().endswith(".wav") and not f.startswith("_"):
            stage_copy(os.path.join(sfx, f), os.path.join(folder, "PHSFX", f.upper()))
    total = sum(os.path.getsize(os.path.join(d, f)) for d, _, fs in os.walk(folder) for f in fs)
    print("folder: %s, %.1f MB of a CD's %.0f MB" % (folder, total / 1048576.0, CD_BYTES / 1048576.0))
    if total > CD_BYTES:
        raise SystemExit("the folder does not fit on a CD")
    return 0


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--tag")
    ap.add_argument("--stage", nargs="?", const=os.path.join(ROOT, "build", "pvrhacks", "disc"), help="copy the songs and the menu's sounds into this folder for the disc, and build nothing")
    ap.add_argument("--out", default=os.path.join(ROOT, "build", "pvrhacks"))
    ap.add_argument("--host-cc", default=os.environ.get("HOST_CC", "gcc"))
    ap.add_argument("--sh4zam", default=os.path.join(ROOT, "third_party", "sh4zam"))
    ap.add_argument("--kosmaths", default=os.path.join(ROOT, "third_party", "kosmaths"))
    ap.add_argument("--host-only", action="store_true")
    ap.add_argument("--disc-only", action="store_true", help="read the files from the disc only (a release disc)")
    ap.add_argument("--no-art", action="store_true", help="leave the title picture out: the menu draws its poster")
    ap.add_argument("--art-python", default=sys.executable, help="the Python with Pillow and numpy that runs tools/title_art.py")
    a = ap.parse_args()
    if a.stage:
        return stage(a.stage)
    if not a.tag:
        ap.error("--tag is needed to build")

    if not os.path.isfile(os.path.join(a.sh4zam, "include", "sh4zam", "shz_sh4zam.h")):
        raise SystemExit("no SH4ZAM at %s (see AGENTS.md, or give --sh4zam)" % a.sh4zam)
    if not os.path.isfile(os.path.join(a.kosmaths, "include", "ksma_sqsend.h")):
        raise SystemExit("no KOSMOS Maths at %s (git submodule update --init)" % a.kosmaths)
    out = os.path.abspath(a.out)
    os.makedirs(out, exist_ok=True)
    elf = os.path.join(out, "sh4der-pvrhacks-%s.elf" % a.tag)
    if not a.host_only and os.path.exists(elf):
        raise SystemExit("refuse existing ELF: %s (pick a new --tag)" % elf)

    print("== host checks", flush=True)
    for name in ("xray_test", "boxfig_test", "bakeview_test", "bumplit_test", "cells_test", "blobs_test", "ripple_test", "negative_test",
                 "fogcurve_test", "clampblend_test", "mipmask_test", "modbox_test", "quaddiv_test", "vhs_test"):
        host_check(a.host_cc, a.sh4zam, a.kosmaths, out, name)
    for name in ("ph_scene_test", "ph_craft_test", "ph_blocks_test", "ph_cells_test", "ph_lava_test", "ph_rain_test", "ph_neg_test",
                 "ph_fog_test", "ph_clamp_test", "ph_mip_test", "ph_box_test", "ph_div_test", "ph_bio_test", "ph_credit_test",
                 "ph_menu_test"):
        host_check(a.host_cc, a.sh4zam, a.kosmaths, out, name, os.path.join(HERE, "test", name + ".c"))
    if a.host_only:
        return 0

    kos_cc = find_kos_cc()
    sys.path.insert(0, os.path.join(ROOT, "tools"))
    __import__("check_kos_abi").require()   # refuses a shell where environ.sh fell back to -m4-single-only
    if not os.environ.get("KOS_BASE") or not kos_cc:
        raise SystemExit("source KallistiOS environ.sh first")
    art = []
    if not a.no_art:
        art_c = os.path.join(out, "ph_title_art-%s.c" % a.tag)
        if os.path.exists(art_c):
            raise SystemExit("refuse existing title picture: %s (pick a new --tag)" % art_c)
        print("== title picture", flush=True)
        if subprocess.run([a.art_python, os.path.join(HERE, "tools", "title_art.py"), "--out", art_c], cwd=ROOT).returncode:
            raise SystemExit("title picture failed (tools/title_art.py needs Pillow and numpy; --no-art builds without it)")
        art = ["-DPH_TITLE_ART", art_c, os.path.join(ROOT, "src", "sh4der_ca.c")]
    lib = os.path.join(a.sh4zam, "build", "libsh4zam.a")
    inc = ["-I" + os.path.join(ROOT, "include"), "-I" + os.path.join(ROOT, "tools", "netload"), "-I" + HERE, "-I" + os.path.join(a.sh4zam, "include"), "-I" + os.path.join(a.kosmaths, "include")]
    flags = ["-O3", "-Wall", "-Wextra", "-Werror", "-Wno-unused-function", "-ffast-math", "-mfsrra", "-mfsca", "-std=gnu11",
             "-DSH4DER_PVRX_HAVE_RTT"] + (["-DSH4DER_ASSET_DISC_ONLY"] if a.disc_only else []) + inc   # the page kit is header-only: what a program does not call is left unused
    argv = kos_cc + flags + [os.path.join(HERE, f) for f in ("pvrhacks.c", "ph_s1.c", "ph_s2.c", "ph_s3.c", "ph_s4.c", "ph_s5.c", "ph_s6.c", "ph_s7.c",
                                                          "ph_s8.c", "ph_s9.c", "ph_s10.c", "ph_s11.c", "ph_s12.c", "ph_s13.c")] + \
        [os.path.join(ROOT, "src", f) for f in ("sh4der_pvrx.c", "sh4der_pvrx_wrap.c", "sh4der_pvrx_wrap_begin.c")] + art + \
        [os.path.join(ROOT, "tools", "netload", "sh4der_assetopen.c")] + \
        ([lib] if os.path.isfile(lib) else []) + WRAP + ["-o", elf]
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
