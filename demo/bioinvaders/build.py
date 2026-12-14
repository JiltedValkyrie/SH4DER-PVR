#!/usr/bin/env python3
"""Bio Invaders: build the game's ELF, or stage the files its disc needs.
Copyright (c) 2026 Jilted Valkyrie. See ../../LICENSE.

    python demo/bioinvaders/build.py --tag <new tag> [--out <dir>] [--sh4zam <dir>] [--kosmaths <dir>] [--host-only]
    python demo/bioinvaders/build.py --tag <built tag> --stage <new folder> [--out <dir>]

A file the game does not find on the disc is read from build/bioinvaders/disc on the PC through dcload, so the ELF runs over
dcload-ip with no disc; --stage with no folder fills that folder. --disc-only builds the ELF for a disc: its files are
read from the disc only (SH4DER_ASSET_DISC_ONLY).

Source KallistiOS's environ.sh first, in an MSYS2 MINGW64 shell with LC_ALL=C (on Windows, /mingw64/bin on the PATH: the
toolchain's compiler needs libwinpthread from it).

BUILD. Runs the game's own host tests (test/bi_sim_test.c, the rules; test/bi_view_test.c, what a frame draws) and the
host tests of the library pieces the game calls, all on SH4ZAM's software back end, then makes the library archive
(build/libsh4der_core.a, through the top Makefile) and compiles the game against it into <out>/bio-invaders-<tag>.elf. It refuses an ELF that is already there: pick a new tag.
--host-only stops after the host tests and needs no KallistiOS.

STAGE. Copies the disc's files into a new folder, and builds no program:
  BIOINVAD.BIN       the ELF as a plain binary (sh-elf-objcopy), the way a disc's menu loads a program; staging stops
                     unless it holds the menu's mail exactly once
  BISFX/<name>.WAV   every sound effect, under the 8.3 names in bi_sfx.h, from sfx/
  BITITLE.ADP        the title song and BILOOP.ADP the game's song, from music/
  BITITLE.TEX        the title picture, made from art/ by tools/bi_art.py (needs Pillow)
For a disc of the game's own, give mkdcdisc the ELF as the boot program and the staged folder's files. This script never
runs mkdcdisc and never makes a disc image.
"""
import argparse
import glob
import hashlib
import os
import re
import shutil
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.normpath(os.path.join(HERE, "..", ".."))
NAME = "bio-invaders"
DISC_BIN = "BIOINVAD.BIN"
SONGS = ["BITITLE.ADP", "BILOOP.ADP"]                               # the names bi_main.c opens
PICTURES = [("BITITLE.TEX", "bio-invaders-title.png")]
SCRATCH = "J:/dev/kosmos-scratch"
# the folder --stage fills when given no folder: the one the ELF reads its files from over dcload when they are not on
# a disc (tools/netload/sh4der_assetopen.h). Staging into it again replaces its files.
STAGE_DIR = os.path.join(ROOT, "build", "bioinvaders", "disc")

# the library archive the game links (Dreamcast), made by the top Makefile, so a new library file needs no change here
CORE = os.path.join(ROOT, "build", "libsh4der_core.a")

# the host tests of the library pieces the game calls
TESTS = ["cells_test", "blobs_test", "hiscore_test", "guard_test", "pvrx_test", "music_test", "suite_test", "fogcurve_test",
         "ripple_test", "xray_test", "core_test", "sqsend_test", "vhs_test"]
GAME_TESTS = ["bi_sim_test", "bi_view_test"]


def find_tool(name):
    for d in os.environ.get("PATH", "").split(os.pathsep):
        for p in (os.path.join(d, name), os.path.join(d, name + ".exe")):
            if os.path.isfile(p):
                return p
    return None


def find_kos_cc():
    p = find_tool("kos-cc")
    if not p:
        return None
    return [shutil.which("sh") or "sh", p] if os.name == "nt" else [p]


def host_check(cc, sh4zam, kosmaths, out, name, game):
    exe = ".exe" if os.name == "nt" else ""
    path = os.path.join(out, "host", name + exe)
    sw = sorted(glob.glob(os.path.join(sh4zam, "source", "sw", "*.c")))
    argv = [cc, "-O2", "-std=gnu11", "-Wall", "-Wextra", "-DSH4DER_TEST_TOL=0.0005f", "-DSH4DOW_TEST_TOL=0.0005f",
            "-I" + os.path.join(ROOT, "include"), "-I" + os.path.join(sh4zam, "include"), "-I" + os.path.join(kosmaths, "include")]
    if game:
        argv += [os.path.join(HERE, "test", name + ".c")]
    else:   # a library test links all of src/, as the Makefile does
        argv += [os.path.join(ROOT, "test", name + ".c")]
        argv += sorted(f for f in glob.glob(os.path.join(ROOT, "src", "*.c")) if not f.endswith("sh4der_pvrx_wrap.c"))
    argv += sw + ["-lm", "-o", path]
    if subprocess.run(argv, cwd=ROOT).returncode:
        raise SystemExit("host test did not build: " + name)
    r = subprocess.run([path], cwd=ROOT, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, universal_newlines=True)
    last = (r.stdout.strip().splitlines() or ["(no output)"])[-1]
    print("   %-14s %s" % (name, last), flush=True)
    if r.returncode:
        print(r.stdout)
        raise SystemExit("host test failed: " + name)


def sfx_table():
    """(8.3 name, source file) for every effect, read from bi_sfx.h's BI_SFX_LIST"""
    with open(os.path.join(HERE, "bi_sfx.h"), encoding="utf-8") as f:
        text = f.read()
    rows = re.findall(r'X\((BI_SFX_\w+),\s*"([A-Z0-9_]{1,8})",\s*"([a-z0-9_/]+\.wav)",\s*\d+,\s*\d+\)', text)
    if not rows:
        raise SystemExit("bi_sfx.h: no BI_SFX_LIST rows found")
    names = [r[1] for r in rows]
    if len(set(names)) != len(names):
        raise SystemExit("bi_sfx.h: an 8.3 name is used twice in BI_SFX_LIST")
    return [(r[1], r[2]) for r in rows]


def disc_names_check():
    """bi_main.c opens the songs and the pictures by name: the staging must write the same names"""
    with open(os.path.join(HERE, "bi_main.c"), encoding="utf-8") as f:
        text = f.read()
    for name in SONGS + [p[0] for p in PICTURES]:
        if '"/cd/%s"' % name not in text:
            raise SystemExit("bi_main.c does not open /cd/%s, which the staging writes" % name)
    with open(os.path.join(HERE, "bi_sfx.h"), encoding="utf-8") as f:
        if '#define BI_SFX_DIR "/cd/BISFX/"' not in f.read():
            raise SystemExit("bi_sfx.h does not read the effects from /cd/BISFX/, where the staging writes them")


def mail_check(path):
    """the staged binary is a plain binary, not an ELF, and holds the menu's mail mark exactly once, on a 4-byte
    boundary (include/sh4der_suite.h: the menu writes into the one it finds, and finds none when there are two)"""
    with open(path, "rb") as f:
        data = f.read()
    if data[:4] == b"\x7fELF":
        raise SystemExit("%s is an ELF, not a plain binary" % path)
    at = [m.start() for m in re.finditer(re.escape(b"PSM-SUITE-MAIL-1"), data)]
    if len(at) != 1 or at[0] % 4:
        raise SystemExit("the menu's mail must be in %s exactly once: include sh4der_suite.h in one file only" % path)
    print("   the menu's mail: once, at 0x%x" % at[0])


def pillow_python():
    """a Python that has Pillow, as a command: this one, or another on the machine (the shell's own may not have it)"""
    for cmd in ([sys.executable], ["py", "-3.12"], ["py", "-3"], ["python3"], ["python"]):
        try:
            if subprocess.run(cmd + ["-c", "import PIL"], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL).returncode == 0:
                return cmd
        except OSError:
            pass
    return None


def stage(a, out):
    elf = os.path.join(out, "%s-%s.elf" % (NAME, a.tag))
    if not os.path.isfile(elf):
        raise SystemExit("no ELF for tag %s: %s (build it first)" % (a.tag, elf))
    dst = os.path.abspath(a.stage)
    if os.path.exists(dst) and os.listdir(dst) and os.path.normcase(dst) != os.path.normcase(STAGE_DIR):
        raise SystemExit("refuse a folder that is not empty: %s (pick a new --stage)" % dst)
    disc_names_check()
    objcopy = find_tool("sh-elf-objcopy")
    if not objcopy:
        raise SystemExit("sh-elf-objcopy is not on the PATH: source the KallistiOS environment first")
    os.makedirs(os.path.join(dst, "BISFX"), exist_ok=True)
    if subprocess.run([objcopy, "-R", ".stack", "-O", "binary", elf, os.path.join(dst, DISC_BIN)]).returncode:
        raise SystemExit("objcopy failed")
    mail_check(os.path.join(dst, DISC_BIN))
    print("   %-16s %9d B  from %s" % (DISC_BIN, os.path.getsize(os.path.join(dst, DISC_BIN)), os.path.basename(elf)))
    missing = 0
    for short, source in sfx_table():
        src = os.path.join(HERE, "sfx", source)
        if not os.path.isfile(src):
            print("   BISFX/%-10s missing: %s" % (short + ".WAV", src))
            missing += 1
            continue
        shutil.copyfile(src, os.path.join(dst, "BISFX", short + ".WAV"))
        print("   BISFX/%-10s %9d B  %s" % (short + ".WAV", os.path.getsize(src), source))
    for name in SONGS:
        src = os.path.join(HERE, "music", name)
        if os.path.isfile(src):
            shutil.copyfile(src, os.path.join(dst, name))
            print("   %-16s %9d B" % (name, os.path.getsize(src)))
        else:
            print("   %-16s missing: %s (the game runs without it)" % (name, src))
            missing += 1
    python = pillow_python()
    if not python:
        raise SystemExit("no Python with Pillow found: the pictures were not made (pip install pillow)")
    for name, source in PICTURES:
        r = subprocess.run(python + [os.path.join(HERE, "tools", "bi_art.py"), os.path.join(HERE, "art", source), os.path.join(dst, name)])
        if r.returncode:
            raise SystemExit("the picture %s was not made" % name)
    print("staged: %s" % dst)
    print("boot program for a disc of the game's own: %s" % elf)
    if missing:
        print("%d sound files missing: they stay silent" % missing)
    return 0


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--tag", required=True)
    ap.add_argument("--out", default=os.path.join(SCRATCH, "bioinvaders", "elf"))
    ap.add_argument("--host-cc", default=os.environ.get("HOST_CC", "gcc"))
    ap.add_argument("--sh4zam", default=os.path.join(ROOT, "third_party", "sh4zam"))
    ap.add_argument("--kosmaths", default=os.path.join(ROOT, "third_party", "kosmaths"))
    ap.add_argument("--host-only", action="store_true")
    ap.add_argument("--disc-only", action="store_true", help="read the files from the disc only (a release disc)")
    ap.add_argument("--stage", nargs="?", const=STAGE_DIR, help="a new folder: copy the disc's files into it and build no program")
    a = ap.parse_args()

    if not re.match(r"^[A-Za-z0-9_-]+$", a.tag):
        raise SystemExit("--tag: letters, digits, - and _ only")
    if os.name == "nt" and os.path.isdir("C:/msys64/mingw64/bin"):
        os.environ["PATH"] = "C:/msys64/mingw64/bin" + os.pathsep + os.environ["PATH"]
    out = os.path.abspath(a.out)
    if a.stage:
        return stage(a, out)

    if not os.path.isfile(os.path.join(a.sh4zam, "include", "sh4zam", "shz_sh4zam.h")):
        raise SystemExit("no SH4ZAM at %s (see AGENTS.md, or give --sh4zam)" % a.sh4zam)
    if not os.path.isfile(os.path.join(a.kosmaths, "include", "ksma_sqsend.h")):
        raise SystemExit("no KOSMOS Maths at %s (git submodule update --init)" % a.kosmaths)
    os.makedirs(os.path.join(out, "host"), exist_ok=True)
    elf = os.path.join(out, "%s-%s.elf" % (NAME, a.tag))
    if not a.host_only and os.path.exists(elf):
        raise SystemExit("refuse existing ELF: %s (pick a new --tag)" % elf)

    print("== the game's host tests", flush=True)
    for name in GAME_TESTS:
        host_check(a.host_cc, a.sh4zam, a.kosmaths, out, name, True)
    print("== host tests of the library pieces the game calls", flush=True)
    for name in TESTS:
        host_check(a.host_cc, a.sh4zam, a.kosmaths, out, name, False)
    if a.host_only:
        return 0

    kos_cc = find_kos_cc()
    sys.path.insert(0, os.path.join(ROOT, "tools"))
    __import__("check_kos_abi").require()   # refuses a shell where environ.sh fell back to -m4-single-only
    if not os.environ.get("KOS_BASE") or not kos_cc:
        raise SystemExit("source KallistiOS environ.sh first")
    lib = os.path.join(a.sh4zam, "build", "libsh4zam.a")
    inc = (["-DSH4DER_ASSET_DISC_ONLY"] if a.disc_only else []) + \
          ["-I" + os.path.join(ROOT, "tools", "netload"), "-I" + os.path.join(ROOT, "include"), "-I" + HERE, "-I" + os.path.join(ROOT, "demo", "pvrhacks"),
           "-I" + os.path.join(a.sh4zam, "include"), "-I" + os.path.join(a.kosmaths, "include")]
    flags = ["-O3", "-Wall", "-Wextra", "-Werror", "-Wno-unused-function", "-ffast-math", "-mfsrra", "-mfsca", "-std=gnu11"] + inc   # the library's headers are inline: what the game does not call is left unused
    print("== the library archive", flush=True)
    shz = os.path.relpath(a.sh4zam, ROOT).replace("\\", "/")   # make wants forward slashes
    if subprocess.run(["make", "build/libsh4der_core.a", "SH4ZAM=" + shz],
                      cwd=ROOT).returncode:
        raise SystemExit("the library archive did not build")
    game = sorted(glob.glob(os.path.join(HERE, "*.c")))
    argv = kos_cc + flags + game + [os.path.join(ROOT, "tools", "netload", "sh4der_assetopen.c"), CORE] + \
        ([lib] if os.path.isfile(lib) else []) + ["-o", elf]
    print("== build %s (%d game files, the library archive)" % (os.path.basename(elf), len(game)), flush=True)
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
